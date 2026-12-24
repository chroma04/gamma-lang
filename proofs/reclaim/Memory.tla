------------------------------- MODULE Memory -------------------------------
(* The part of C11's memory model that the runtime uses, as a machine: each place keeps
   every value ever written to it, and each thread a view, the oldest value of each place that
   it may still read. A relaxed load may read any value from the view on, so it can miss what
   another thread wrote long ago; what makes a thread catch up is reading a release store with
   an acquire load, and the sequentially consistent (SC) fences. This is the "view machine" of
   Kang et al., A promising semantics for relaxed-memory concurrency (POPL 2017), without
   promises: a store is never seen before an earlier load of its thread has happened.

   No place here has two threads that store to it at a time (they use an atomic exchange), so
   a store always becomes the last value of its place. *)
EXTENDS Naturals, Sequences, TLC

CONSTANTS Threads, Places

Max(a, b) == IF a >= b THEN a ELSE b
Join(v, w) == TLCEval([p \in Places |-> Max(v[p], w[p])])
View0 == [p \in Places |-> 1]

(* `cur`: a thread's view. `acq`: what an acquire fence would add to it. `rel`: the view that a
   relaxed store hands on, that of the last release fence. `sc`: the view of the SC order. *)
Mem0(init) == [
    mem |-> [p \in Places |-> <<[val |-> init[p], view |-> View0]>>],
    cur |-> [t \in Threads |-> View0],
    acq |-> [t \in Threads |-> View0],
    rel |-> [t \in Threads |-> View0],
    sc  |-> View0]

Last(m, p) == Len(m.mem[p])
Latest(m, p) == m.mem[p][Last(m, p)].val

(* The values that thread `t` may read at `p`, by their number. *)
Readable(m, t, p) == m.cur[t][p] .. Last(m, p)
ReadableSC(m, t, p) == Max(m.cur[t][p], m.sc[p]) .. Last(m, p)
ValueAt(m, p, i) == m.mem[p][i].val

(* The machine after `t` has read value number `i`. *)
Load(m, t, p, i, acquire) ==
    LET seen == [m.cur[t] EXCEPT ![p] = Max(@, i)]
        w == m.mem[p][i].view
        c == IF acquire THEN Join(seen, w) ELSE seen
    IN [m EXCEPT !.cur[t] = c, !.acq[t] = Join(Join(@, w), c)]

Store(m, t, p, v, release) ==
    LET i == Last(m, p) + 1
        c == [m.cur[t] EXCEPT ![p] = i]
        w == IF release THEN c ELSE [m.rel[t] EXCEPT ![p] = i]
    IN [m EXCEPT !.mem[p] = Append(@, [val |-> v, view |-> w]),
                 !.cur[t] = c, !.acq[t] = Join(@, c)]

(* An SC read-modify-write: it reads the last value, and puts `v` after it. *)
Exchange(m, t, p, v) ==
    LET i == Last(m, p) + 1
        old == m.mem[p][i - 1].view
        c == [Join(m.cur[t], old) EXCEPT ![p] = i]
    IN [m EXCEPT !.mem[p] = Append(@, [val |-> v, view |-> c]),
                 !.cur[t] = c, !.acq[t] = Join(@, c), !.sc[p] = i]

(* The unlocking of a lock, and the locking of it after that. Nobody reads an older value of a
   lock than the last, so the others are not kept. *)
Unlocked(m, t, p) == [m EXCEPT !.mem[p] = <<[val |-> 0, view |-> m.cur[t]]>>]
Locked(m, t, p) == Load(m, t, p, 1, TRUE)

StoreSC(m, t, p, v) ==
    LET n == Store(m, t, p, v, TRUE) IN [n EXCEPT !.sc[p] = Last(n, p)]

FenceAcquire(m, t) == [m EXCEPT !.cur[t] = m.acq[t]]
FenceSC(m, t) ==
    LET c == Join(m.acq[t], m.sc)
    IN [m EXCEPT !.cur[t] = c, !.acq[t] = c, !.rel[t] = c, !.sc = c]

(* The machine without the values that no thread can read any more, and with the others numbered
   from 1: two machines that are the same tidied go on the same. *)
Tidy(m) ==
    LET lo == TLCEval([p \in Places |-> CHOOSE i \in {m.cur[t][p] : t \in Threads} :
                                           \A t \in Threads : i <= m.cur[t][p]])
        V(v) == TLCEval([p \in Places |-> IF v[p] <= lo[p] THEN 1 ELSE v[p] - lo[p] + 1])
    IN [mem |-> [p \in Places |-> [i \in 1..(Last(m, p) - lo[p] + 1) |->
                    [val |-> m.mem[p][i + lo[p] - 1].val, view |-> V(m.mem[p][i + lo[p] - 1].view)]]],
        cur |-> [t \in Threads |-> V(m.cur[t])], acq |-> [t \in Threads |-> V(m.acq[t])],
        rel |-> [t \in Threads |-> V(m.rel[t])], sc |-> V(m.sc)]

(* A new thread `u` starts with what `t` has seen. *)
Start(m, t, u) == [m EXCEPT !.cur[u] = m.cur[t], !.acq[u] = m.cur[t]]
=============================================================================
