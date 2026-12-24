------------------------------ MODULE Reclaim ------------------------------
(* How a Safe build decides that freed memory may be used again: "Reclaiming memory" in
   runtime/rt_safe.c. The threads do any of the things below, in any order and interleaving,
   and each step is one access to shared memory, so that TLC tries every way in which a check,
   the access after it, a free and the reuse of the memory can fall together.

   The names follow the runtime: an object is a record (`gen_flags`, `r_size`, `uses`), named by
   its generation in a handle, and `gm_safe_epoch`, `gm_safe_threaded` and the threads' own
   `epoch` say when nobody can still be using what was freed. README.md lists what the model
   leaves out. *)
EXTENDS Naturals, Sequences, FiniteSets, TLC

CONSTANTS
    Threads,
    Main,           \* runs from the start; the others start later
    CThreads,       \* those among the others that C starts, unknown to gm_thread_spawn
    Heap,           \* the records of heap blocks, which any thread may use and free
    Local,          \* and of addressed locals, which only their thread ends
    Owner,          \* [Local -> Threads]
    Ops,            \* [Threads -> how many things the thread does]
    Can,            \* which things: [Threads -> SUBSET {"access", "call", "free", "end", "poll", "exit"}]
    MaxGen,         \* the generations of a record that the model goes through
    Without         \* parts of the protocol to leave out, which TLC must then find a fault in

Records == Heap \cup Local

(* The places in memory. <<"used", r, t>> is written by each access of `t` to the memory of `r`,
   and never read: whoever has it in view knows that the access is over. *)
Places == {<<"epoch">>, <<"threaded">>, <<"lock">>}
    \cup {<<"seen", t>> : t \in Threads}
    \cup {<<f, r>> : f \in {"flags", "size", "uses"}, r \in Records}
    \cup {<<"used", r, t>> : r \in Records, t \in Threads}

INSTANCE Memory

VARIABLES
    m,          \* the memory
    pc,         \* where each thread is
    x,          \* its registers
    ops,        \* how many things it may still do
    lock,       \* who holds gm_rt_lock ("none": nobody)
    threads,    \* gm_safe_threads
    batches,    \* [Threads -> a sequence of batches: records freed, and their epoch]
    orphans,    \* gm_safe_orphans
    gen,        \* the generation whose object is in the memory of the record now
    gone        \* the records whose memory was given back

vars == <<m, pc, x, ops, lock, threads, batches, orphans, gen, gone>>

Flags(g, freed, shared) == [g |-> g, freed |-> freed, shared |-> shared]
(* `r`, `g`: the handle in use. `f`: flags read. `n`, `min`, `left`: gm_safe_oldest's loop. `mine`,
   `target`: gm_safe_synchronize's. `todo`: batches to free. `then`: where a routine returns to. *)
Regs0 == [r |-> CHOOSE r \in Records : TRUE, g |-> 1, f |-> Flags(1, FALSE, FALSE), call |-> FALSE,
          n |-> 0, min |-> 0, left |-> {}, mine |-> 0, target |-> 0, todo |-> {}, kept |-> FALSE,
          then |-> "idle", after |-> "idle"]

Init ==
    /\ m = Mem0([p \in Places |->
            CASE p[1] = "epoch" -> 1
              [] p[1] = "flags" -> Flags(1, FALSE, FALSE)
              [] p[1] = "size" -> 1
              [] p[1] = "seen" -> IF p[2] = Main THEN 1 ELSE 0
              [] OTHER -> 0])
    /\ pc = [t \in Threads |-> IF t = Main THEN "idle" ELSE IF t \in CThreads THEN "enter" ELSE "unborn"]
    /\ x = [t \in Threads |-> Regs0]
    /\ ops = Ops
    /\ lock = "none"
    /\ threads = {Main}
    /\ batches = [t \in Threads |-> <<>>]
    /\ orphans = {}
    /\ gen = [r \in Records |-> 1]
    /\ gone = {}

Go(t, l) == pc' = [pc EXCEPT ![t] = l]
Set(t, regs) == x' = [x EXCEPT ![t] = regs @@ @]
Seen(t) == <<"seen", t>>
Gen(r) == <<"flags", r>>

Rest == UNCHANGED <<ops, lock, threads, batches, orphans, gen, gone>>

(* ---- what a thread may do next ---- *)

Pick(t, what) == /\ pc[t] = "idle" /\ ops[t] > 0 /\ what \in Can[t]
                 /\ ops' = [ops EXCEPT ![t] = @ - 1]
                 /\ UNCHANGED <<m, lock, threads, batches, orphans, gen, gone>>

(* A thread may hold a handle of any generation there has been, dead ones included. *)
Handles(t) == {<<r, g>> \in Records \X (1..MaxGen) : g <= gen[r]}

StartAccess(t) == \E h \in Handles(t), c \in BOOLEAN :
    /\ Pick(t, IF c THEN "call" ELSE "access")
    /\ Set(t, [r |-> h[1], g |-> h[2], call |-> c])
    /\ Go(t, "check")
StartFree(t) == \E h \in Handles(t) :
    /\ h[1] \in Heap /\ Pick(t, "free")
    /\ Set(t, [r |-> h[1], g |-> h[2]])
    /\ Go(t, "free")
(* The scope of a local ends. (Its thread has the newest handle.) *)
StartEnd(t) == \E r \in Local :
    /\ Owner[r] = t /\ r \notin gone /\ Pick(t, "end")
    /\ Set(t, [r |-> r, g |-> gen[r]])
    /\ Go(t, "kill")
(* gm_safe_quiesce. Whether `gm_safe_waiting` told the thread to look does not matter: it may. *)
StartPoll(t) == Pick(t, "poll") /\ Go(t, "online") /\ Set(t, [then |-> "idle"])
(* A thread has ended its locals before it ends. *)
StartExit(t) == /\ \A r \in Local : Owner[r] = t => r \in gone
                /\ Pick(t, "exit") /\ Go(t, "exit") /\ UNCHANGED x
Spawn(t) == \E u \in Threads :
    /\ pc[t] = "idle" /\ pc[u] = "unborn"
    /\ m' = Start(StoreSC(m, t, <<"threaded">>, 1), t, u)
    /\ Go(u, "enter") /\ UNCHANGED x /\ Rest

(* ---- an access: gm_safe_check_r, then the memory ---- *)

(* The one fact that matters: the memory is still that of the object the handle names. *)
Touch(t, next, regs) ==
    /\ Assert(gen[x[t].r] = x[t].g /\ x[t].r \notin gone,
              <<"an access to memory that is no longer the object's", t, x[t].r>>)
    /\ m' = Store(m, t, <<"used", x[t].r, t>>, 0, FALSE)
    /\ Go(t, next) /\ Set(t, regs) /\ Rest

Dead(f, g) == f.g # g \/ f.freed
Unusable(f, g) == IF "test of freed" \in Without THEN f.g # g ELSE Dead(f, g)

Check(t) ==
    /\ pc[t] = "check"
    /\ \E i \in Readable(m, t, Gen(x[t].r)) :
        LET f == ValueAt(m, Gen(x[t].r), i) IN
        /\ m' = Load(m, t, Gen(x[t].r), i, FALSE)
        /\ Go(t, IF Unusable(f, x[t].g) THEN "trapped"
                 ELSE IF x[t].r \in Local /\ Owner[x[t].r] # t /\ ~f.shared THEN "share" ELSE "bounds")
        /\ UNCHANGED x /\ Rest

(* gm_safe_share *)
Share(t) ==
    /\ pc[t] = "share"
    /\ LET p == Gen(x[t].r) f == Latest(m, p) IN
        /\ m' = IF "shared mark" \in Without THEN m ELSE Exchange(m, t, p, [f EXCEPT !.shared = TRUE])
        /\ Go(t, IF Dead(f, x[t].g) THEN "trapped" ELSE "bounds")
        /\ UNCHANGED x /\ Rest

Bounds(t) ==
    /\ pc[t] = "bounds"
    /\ LET p == <<"size", x[t].r>> IN \E i \in Readable(m, t, p) :
        /\ m' = Load(m, t, p, i, FALSE)
        /\ Go(t, IF ValueAt(m, p, i) = 0 THEN "trapped" ELSE IF x[t].call THEN "pin" ELSE "use")
        /\ UNCHANGED x /\ Rest

Use(t) == pc[t] = "use" /\ Touch(t, "idle", <<>>)

(* A system or foreign call on the object: gm_safe_sys_begin, the call, gm_safe_sys_end. *)
Pin(t) ==
    /\ pc[t] = "pin"
    /\ LET p == <<"uses", x[t].r>> IN
        m' = IF "pins" \in Without THEN m ELSE Exchange(m, t, p, Latest(m, p) + 1)
    /\ Go(t, "leave") /\ UNCHANGED x /\ Rest
Leave(t) ==
    /\ pc[t] = "leave" /\ m' = Store(m, t, Seen(t), 0, TRUE)
    /\ Go(t, "in call") /\ UNCHANGED x /\ Rest
InCall(t) == pc[t] = "in call" /\ Touch(t, "online", [then |-> "unpin"])
Unpin(t) ==
    /\ pc[t] = "unpin"
    /\ LET p == <<"uses", x[t].r>> IN
        m' = IF "pins" \in Without THEN m ELSE Exchange(m, t, p, Latest(m, p) - 1)
    /\ Go(t, "idle") /\ UNCHANGED x /\ Rest

(* ---- gm_safe_online, gm_safe_quiesce ---- *)

Online(t) ==
    /\ pc[t] = "online"
    /\ \E i \in Readable(m, t, <<"epoch">>) :
        /\ m' = Load(m, t, <<"epoch">>, i, FALSE)
        /\ Set(t, [n |-> ValueAt(m, <<"epoch">>, i)])
    /\ Go(t, "online 2") /\ Rest
Online2(t) ==
    /\ pc[t] = "online 2" /\ m' = Store(m, t, Seen(t), x[t].n, "online release" \notin Without)
    /\ Go(t, "online 3") /\ UNCHANGED x /\ Rest
Online3(t) ==
    /\ pc[t] = "online 3" /\ m' = IF "online fence" \in Without THEN m ELSE FenceSC(m, t)
    /\ Go(t, x[t].then) /\ UNCHANGED x /\ Rest

(* ---- threads begin and end: gm_safe_enter, gm_safe_register, gm_safe_unregister ---- *)

LockFor(t, now, next) ==
    /\ pc[t] = now /\ lock = "none" /\ lock' = t
    /\ m' = Locked(m, t, <<"lock">>)
    /\ Go(t, next) /\ UNCHANGED <<x, ops, threads, batches, orphans, gen, gone>>
Unlock(t) == lock' = "none"

Enter(t) == LockFor(t, "enter", "enter 2")
Enter2(t) ==
    /\ pc[t] = "enter 2" /\ threads' = threads \cup {t}
    /\ m' = IF threads # {} THEN StoreSC(m, t, <<"threaded">>, 1) ELSE m
    /\ Go(t, "enter 3") /\ UNCHANGED <<x, ops, lock, batches, orphans, gen, gone>>
Enter3(t) ==
    /\ pc[t] = "enter 3" /\ Unlock(t) /\ m' = Unlocked(m, t, <<"lock">>)
    /\ Go(t, "online") /\ Set(t, [then |-> "idle"])
    /\ UNCHANGED <<ops, threads, batches, orphans, gen, gone>>

Exit(t) ==
    /\ pc[t] = "exit" /\ m' = Store(m, t, Seen(t), 0, TRUE)
    /\ Go(t, "exit 2") /\ UNCHANGED x /\ Rest
Exit2(t) == LockFor(t, "exit 2", "exit 3")
Exit3(t) ==
    /\ pc[t] = "exit 3" /\ threads' = threads \ {t} /\ Unlock(t)
    /\ orphans' = orphans \cup {batches[t][i] : i \in DOMAIN batches[t]}
    /\ batches' = [batches EXCEPT ![t] = <<>>]
    /\ m' = Unlocked(m, t, <<"lock">>)
    /\ Go(t, "ended") /\ UNCHANGED <<x, ops, gen, gone>>

(* ---- gm_safe_oldest: x.min is the oldest epoch that another thread has seen last ---- *)

Oldest(t) ==
    /\ pc[t] = "oldest" /\ m' = FenceSC(m, t)
    /\ Go(t, "oldest 2") /\ UNCHANGED x /\ Rest
Oldest2(t) == LockFor(t, "oldest 2", "oldest 3")
Oldest3(t) ==
    /\ pc[t] = "oldest 3"
    /\ \E i \in Readable(m, t, <<"epoch">>) :
        /\ m' = Load(m, t, <<"epoch">>, i, FALSE)
        /\ Set(t, [min |-> ValueAt(m, <<"epoch">>, i), left |-> threads \ {t}])
    /\ Go(t, "oldest 4") /\ Rest
Oldest4(t) ==
    /\ pc[t] = "oldest 4" /\ x[t].left # {}
    /\ LET u == CHOOSE u \in x[t].left : TRUE IN \E i \in Readable(m, t, Seen(u)) :
        LET e == ValueAt(m, Seen(u), i) IN
        /\ m' = Load(m, t, Seen(u), i, TRUE)
        /\ Set(t, [min |-> IF e # 0 /\ e < x[t].min THEN e ELSE x[t].min, left |-> x[t].left \ {u}])
    /\ Go(t, "oldest 4") /\ Rest
Oldest5(t) ==
    /\ pc[t] = "oldest 4" /\ x[t].left = {} /\ Unlock(t)
    /\ m' = FenceAcquire(Unlocked(m, t, <<"lock">>), t)
    /\ Go(t, x[t].after) /\ UNCHANGED <<x, ops, threads, batches, orphans, gen, gone>>

(* ---- gm_safe_synchronize ---- *)

Sync(t) ==
    /\ pc[t] = "sync"
    /\ LET p == <<"threaded">> IN \E i \in ReadableSC(m, t, p) :
        /\ m' = Load(m, t, p, i, TRUE)
        /\ Go(t, IF ValueAt(m, p, i) = 0 THEN "synced" ELSE "sync 2")
    /\ UNCHANGED x /\ Rest
Sync2(t) ==
    /\ pc[t] = "sync 2" /\ m' = Store(m, t, Seen(t), 0, TRUE)
    /\ Go(t, "sync 3") /\ UNCHANGED x /\ Rest
Sync3(t) ==
    /\ pc[t] = "sync 3"
    /\ LET e == Latest(m, <<"epoch">>) + 1 IN
        /\ m' = Exchange(m, t, <<"epoch">>, e)
        /\ Set(t, [target |-> e, after |-> "sync 4"])
    /\ Go(t, "oldest") /\ Rest
Sync4(t) ==
    /\ pc[t] = "sync 4" /\ UNCHANGED m
    /\ IF x[t].min < x[t].target THEN Go(t, "oldest") /\ UNCHANGED x
       ELSE Go(t, "online") /\ Set(t, [then |-> "synced"])
    /\ Rest

(* The memory of `r` goes to someone else: no access to it may be under way, and all that there
   were must come before whatever happens to it next. *)
Release(t, r) ==
    Assert(\A u \in Threads : m.cur[t][<<"used", r, u>>] = Last(m, <<"used", r, u>>),
           <<"memory is used again before an access to it is over", t, r>>)

(* ---- the end of a local: gm_safe_kill, then its frame goes or its scope begins again ---- *)

Kill(t) ==
    /\ pc[t] = "kill"
    /\ LET p == Gen(x[t].r) f == Latest(m, p) IN
        /\ m' = Exchange(m, t, p, [f EXCEPT !.freed = TRUE])
        /\ Set(t, [f |-> f])
    /\ Go(t, "kill 2") /\ Rest
Kill2(t) ==
    /\ pc[t] = "kill 2" /\ m' = Store(m, t, <<"size", x[t].r>>, 0, TRUE)
    /\ Go(t, IF x[t].f.shared THEN "sync" ELSE "killed") /\ UNCHANGED x /\ Rest
Synced(t) ==
    /\ pc[t] = "synced"
    /\ LET p == <<"uses", x[t].r>> IN \E i \in Readable(m, t, p) :
        /\ ValueAt(m, p, i) = 0
        /\ m' = Load(m, t, p, i, TRUE)
    /\ Go(t, "killed") /\ UNCHANGED x /\ Rest
Killed(t) ==
    /\ pc[t] = "killed"
    /\ \/ /\ Release(t, x[t].r) /\ gone' = gone \cup {x[t].r} /\ Go(t, "idle") /\ UNCHANGED <<m, gen>>
       \/ /\ gen[x[t].r] < MaxGen
          /\ gen' = [gen EXCEPT ![x[t].r] = @ + 1]
          /\ m' = Store(m, t, <<"size", x[t].r>>, 1, FALSE)
          /\ Go(t, "begin") /\ UNCHANGED gone
    /\ UNCHANGED <<x, ops, lock, threads, batches, orphans>>
Begin(t) ==
    /\ pc[t] = "begin"
    /\ m' = Store(m, t, Gen(x[t].r), Flags(gen[x[t].r], FALSE, FALSE), TRUE)
    /\ Go(t, "idle") /\ UNCHANGED x /\ Rest
(* ---- a free: gm_safe_heap_free, gm_safe_retire, gm_safe_seal (batches of one object) ---- *)

Free(t) ==
    /\ pc[t] = "free"
    /\ LET p == Gen(x[t].r) f == Latest(m, p) IN
        IF Dead(f, x[t].g) THEN Go(t, "trapped") /\ UNCHANGED m
        ELSE Go(t, "free 2") /\ m' = Exchange(m, t, p, [f EXCEPT !.freed = TRUE])
    /\ UNCHANGED x /\ Rest
Free2(t) ==
    /\ pc[t] = "free 2" /\ m' = Store(m, t, <<"size", x[t].r>>, 0, TRUE)
    /\ Go(t, "retire") /\ UNCHANGED x /\ Rest
Retire(t) ==
    /\ pc[t] = "retire"
    /\ LET p == <<"threaded">> IN \E i \in ReadableSC(m, t, p) :
        /\ m' = Load(m, t, p, i, TRUE)
        /\ IF ValueAt(m, p, i) = 0 /\ Latest(m, <<"uses", x[t].r>>) = 0
           THEN Go(t, "reuse") /\ Set(t, [todo |-> {}, then |-> "idle"])
           ELSE Go(t, "seal") /\ UNCHANGED x
    /\ Rest
Seal(t) ==
    /\ pc[t] = "seal"
    /\ LET e == Latest(m, <<"epoch">>) + 1 IN
        /\ m' = Exchange(m, t, <<"epoch">>, e)
        /\ batches' = [batches EXCEPT ![t] = Append(@, [r |-> x[t].r, epoch |-> e])]
    /\ Go(t, "oldest") /\ Set(t, [after |-> "reclaim"])
    /\ UNCHANGED <<ops, lock, threads, orphans, gen, gone>>

(* ---- gm_safe_reclaim, gm_safe_adopt_orphans, gm_safe_batch_free ---- *)

Ready(b, t) == "wait" \in Without \/ b.epoch <= x[t].min
Reclaim(t) ==
    /\ pc[t] = "reclaim"
    /\ LET ready == {i \in DOMAIN batches[t] : Ready(batches[t][i], t)} IN
        /\ Set(t, [todo |-> {batches[t][i].r : i \in ready}])
        /\ batches' = [batches EXCEPT ![t] = SubSeq(@, Cardinality(ready) + 1, Len(@))]
    /\ Go(t, "adopt") /\ UNCHANGED <<m, ops, lock, threads, orphans, gen, gone>>
Adopt(t) == LockFor(t, "adopt", "adopt 2")
Adopt2(t) ==
    /\ pc[t] = "adopt 2" /\ Unlock(t)
    /\ LET ready == {b \in orphans : Ready(b, t)} IN
        /\ Set(t, [todo |-> x[t].todo \cup {b.r : b \in ready}])
        /\ orphans' = orphans \ ready
    /\ m' = Unlocked(m, t, <<"lock">>)
    /\ Go(t, "sweep") /\ UNCHANGED <<ops, threads, batches, gen, gone>>
Sweep(t) ==
    /\ pc[t] = "sweep"
    /\ IF x[t].todo = {} THEN Go(t, "idle") /\ UNCHANGED <<m, x>>
       ELSE LET r == CHOOSE r \in x[t].todo : TRUE p == <<"uses", r>> IN \E i \in Readable(m, t, p) :
            /\ m' = Load(m, t, p, i, TRUE)
            /\ Set(t, [r |-> r, todo |-> x[t].todo \ {r}, then |-> "sweep"])
            /\ Go(t, IF ValueAt(m, p, i) = 0 THEN "reuse" ELSE "keep")
    /\ Rest
Keep(t) == LockFor(t, "keep", "keep 2")
Keep2(t) ==
    /\ pc[t] = "keep 2" /\ Unlock(t)
    /\ orphans' = orphans \cup {[r |-> x[t].r, epoch |-> 0]}
    /\ m' = Unlocked(m, t, <<"lock">>)
    /\ Go(t, "sweep") /\ UNCHANGED <<x, ops, threads, batches, gen, gone>>

(* The memory is used again at once: for an object of the same record (gm_safe_cap_new), or
   for something else, when no generation is left. *)
Reuse(t) ==
    /\ pc[t] = "reuse" /\ Release(t, x[t].r)
    /\ IF gen[x[t].r] < MaxGen
       THEN /\ gen' = [gen EXCEPT ![x[t].r] = @ + 1]
            /\ m' = Store(m, t, <<"size", x[t].r>>, 1, FALSE)
            /\ Go(t, "reuse 2") /\ UNCHANGED gone
       ELSE gone' = gone \cup {x[t].r} /\ Go(t, x[t].then) /\ UNCHANGED <<m, gen>>
    /\ UNCHANGED <<x, ops, lock, threads, batches, orphans>>
Reuse2(t) ==
    /\ pc[t] = "reuse 2"
    /\ m' = Store(m, t, Gen(x[t].r), Flags(gen[x[t].r], FALSE, FALSE), TRUE)
    /\ Go(t, x[t].then) /\ UNCHANGED x /\ Rest

(* ---- all of it ---- *)

Step(t) ==
    \/ StartAccess(t) \/ StartFree(t) \/ StartEnd(t) \/ StartPoll(t) \/ StartExit(t) \/ Spawn(t)
    \/ Check(t) \/ Share(t) \/ Bounds(t) \/ Use(t)
    \/ Pin(t) \/ Leave(t) \/ InCall(t) \/ Unpin(t)
    \/ Online(t) \/ Online2(t) \/ Online3(t)
    \/ Enter(t) \/ Enter2(t) \/ Enter3(t) \/ Exit(t) \/ Exit2(t) \/ Exit3(t)
    \/ Oldest(t) \/ Oldest2(t) \/ Oldest3(t) \/ Oldest4(t) \/ Oldest5(t)
    \/ Sync(t) \/ Sync2(t) \/ Sync3(t) \/ Sync4(t)
    \/ Kill(t) \/ Kill2(t) \/ Synced(t) \/ Killed(t) \/ Begin(t)
    \/ Free(t) \/ Free2(t) \/ Retire(t) \/ Seal(t)
    \/ Reclaim(t) \/ Adopt(t) \/ Adopt2(t) \/ Sweep(t) \/ Keep(t) \/ Keep2(t) \/ Reuse(t) \/ Reuse2(t)

(* States that TLC may take for the same: what no thread can read, and the registers of a thread
   between two things, make no difference. *)
Same == <<Tidy(m), pc, [t \in Threads |-> IF pc[t] \in {"idle", "trapped", "ended"} THEN 0 ELSE x[t]],
          ops, lock, threads, batches, orphans, gen, gone>>

Next == \E t \in Threads : Step(t)
Spec == Init /\ [][Next]_vars
=============================================================================
