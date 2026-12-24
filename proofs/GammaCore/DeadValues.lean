/-!
# The dead-value checker rejects no good program

The compiler reports a use of a value whose memory is gone on every path (§15.6, §15.7;
`compiler/check/dead*.gm`). `reported_is_dead`: each use that it reports is of a dead value
in every run that reaches it.

A *name* stands for one evaluation of an expression, or for the storage of a local. The
analysis keeps, for each tracked local, *anchors*: what is certain of its value, in terms of
names. `an` is a transcription of it for a small language of statements over tracked locals.
The values of nested expressions are locals too, which is what the compiler's pending values
are; a delivered value (of a block, `break` or `return`) is a local that is assigned where it is
given and used where it arrives.

What a run does is described by the relation `Run`, with as much freedom as the analysis
allows for: which way a branch goes, how often a loop goes round, where a handler's clause
cuts a body short, and which values come from elsewhere. Its premises for the contracts say
what `#tied` and `#invalidates` promise (§15.7), and the ones for replacing a pointer
assume what the specification does: that it is not done through a pointer from *another* evaluation
that leads to the same place, nor in a callee through something it was not given.
-/

namespace GammaCore.Dead

abbrev Obj := Nat
abbrev Path := List Nat

/-- What a name stands for. -/
inductive Name
  /-- The value that the expression `s` gave, when it came from outside the tracked locals. -/
  | site (s : Nat)
  /-- The value that the expression `s` gave, which may be a copy of any other. -/
  | own (s : Nat)
  /-- The storage of a local. -/
  | stor (l : Nat)
deriving DecidableEq

/-- A pointer: the object it points into, where in it, and the name it is derived from. -/
structure Val where
  obj : Obj
  off : Nat
  src : Name

structure St where
  val : Nat → Val
  dead : Obj → Prop
  /-- The last value of each name; that of a local's storage is its address. -/
  at_ : Name → Val
  /-- What the pointer stored at a path from a name's value points into. -/
  stored : Name → Path → Obj
  /-- Whether a block came from an allocator that the place there owns. -/
  region : Name → Path → Obj → Prop
  /-- Whether an object is reached through the pointers stored there. -/
  owns : Name → Path → Obj → Prop

/-- A path from the storage of a local, or from where a pointer points. -/
inductive Place
  | loc (l : Nat) (p : Path)
  | ptr (x : Nat) (p : Path)
deriving DecidableEq

def Place.path : Place → Path
  | loc _ p => p
  | ptr _ p => p

/-- Whether a deferred statement runs on an exit: an `errdefer` may or may not on a `return`
of a value that may be an error. -/
inductive When | yes | no | maybe
deriving DecidableEq

inductive Cmd
  | skip
  | seq (c d : Cmd)
  | ite (c d : Cmd)
  /-- Goes round until a `brk 0`. `cut`: a handler's clause may leave the loop, or its
  iteration, from any point in it. -/
  | loop (cut : Bool) (c : Cmd)
  /-- A labelled `with`, left by a `brk 0`. `cut`: a clause may leave it from any point in it. -/
  | block (cut : Bool) (c : Cmd)
  /-- Leaves `n` loops and blocks and ends the next one. `e` names this statement. -/
  | brk (n e : Nat)
  /-- Declares a local, whose storage ends after `c`. -/
  | scope (l : Nat) (c : Cmd)
  /-- `defer d` before `c`: `how e` says whether `d` runs on the exit by statement `e`. -/
  | defer_ (how : Nat → When) (d c : Cmd)
  /-- A use of `x`, named `k`. -/
  | use (k x : Nat)
  /-- `x := …`, a value from outside the tracked locals: a call's result, a load. -/
  | fresh (x s : Nat)
  | copy (x y : Nat)
  /-- A pointer elsewhere into what `y` points into: `&y.f`, `y + n`, `y[a..b]`. -/
  | derive (x y : Nat)
  | addr (x l : Nat)
  /-- `x := y` where nothing is known of `y`: its value gets a name. -/
  | name (x y s : Nat)
  /-- Loads the pointer stored at a place. -/
  | read (x s : Nat) (pl : Place)
  /-- The result of a call `#tied` to a place. -/
  | tied (x s : Nat) (pl : Place)
  /-- The same, for a parameter that points to memory holding no pointer: the result points
  into what `y` does. -/
  | flat (x y : Nat) (pl : Place)
  /-- The allocator `y` is installed as `r`. -/
  | install (r y : Nat)
  | alloc (x s r : Nat)
  | free (x : Nat)
  /-- A call `#invalidates` of a place. -/
  | invalidate (pl : Place)
  /-- An assignment to the place, or a call that is passed a pointer to it. -/
  | replace (pl : Place)

/-! ## Runs -/

/-- One path leads into the other's place. -/
def Comp (p q : Path) : Prop := p <+: q ∨ q <+: p

instance (p q : Path) : Decidable (Comp p q) := inferInstanceAs (Decidable (_ ∨ _))

/-- Whether a place is exactly path `pl.path` of the value named `n`. -/
def Exact (s : St) (n : Name) : Place → Prop
  | .loc l _ => n = .stor l
  | .ptr x _ => s.val x = s.at_ n

/-- What replacing the pointers at a place may change: a path of name `n`. -/
def Hit (s : St) (n : Name) (q : Path) : Place → Prop
  | .loc l p => (s.at_ n).src = .stor l ∧ (n = .stor l → Comp p q)
  | .ptr x p => (s.at_ n).src = (s.val x).src ∧ (s.val x = s.at_ n → Comp p q)

def Place.alive (s : St) : Place → Prop
  | .loc _ _ => True
  | .ptr x _ => ¬ s.dead (s.val x).obj

def set {α} (f : Nat → α) (x : Nat) (v : α) : Nat → α := fun y => if y = x then v else f y

/-- `s'` differs from `s` at most in what name `n` stands for, and local `x`. -/
structure Upd (n : Name) (x : Nat) (s s' : St) : Prop where
  val : ∀ y, y ≠ x → s'.val y = s.val y
  dead : s'.dead = s.dead
  at_ : ∀ m, m ≠ n → s'.at_ m = s.at_ m
  stored : ∀ m, m ≠ n → s'.stored m = s.stored m
  region : ∀ m, m ≠ n → s'.region m = s.region m
  owns : ∀ m, m ≠ n → s'.owns m = s.owns m
  new : s'.val x = s'.at_ n

/-- Where a use is: a statement, or one of a deferred statement, run after the end of what it was
deferred in, on an exit, or when a handler's clause cut it short. -/
inductive Exit | fall | jump (e : Nat) | cut
deriving DecidableEq

inductive Pt
  | here (k : Nat)
  | late (e : Exit) (p : Pt)
deriving DecidableEq

inductive Out
  | norm (s : St)
  | brk (n e : Nat) (s : St)
  /-- Cut short by a handler's clause; the deferred statements have run. -/
  | cut (s : St)
  /-- The run has reached use `p`, of a value that is dead or not. -/
  | at_ (p : Pt) (dead : Prop)

/-- What a deferred statement `d` makes of the run it ends: `f` puts its state in place. -/
def Out.late (e : Exit) (f : St → Out) : Out → Option Out
  | .norm s => some (f s)
  | .at_ p b => some (.at_ (.late e p) b)
  | _ => none

def killed (s : St) (o : Obj) : St := { s with dead := fun o' => s.dead o' ∨ o' = o }

inductive Run : Cmd → St → Out → Prop
  /-- A clause may cut any statement short. -/
  | stop {c s} : Run c s (.cut s)
  | skip {s} : Run .skip s (.norm s)
  | seq {c d s s' o} : Run c s (.norm s') → Run d s' o → Run (.seq c d) s o
  | seqOut {c d s o} : Run c s o → (∀ s', o ≠ .norm s') → Run (.seq c d) s o
  | iteL {c d s o} : Run c s o → Run (.ite c d) s o
  | iteR {c d s o} : Run d s o → Run (.ite c d) s o
  | loopNext {b c s s' o} : Run c s (.norm s') → Run (.loop b c) s' o → Run (.loop b c) s o
  | loopCutNext {c s s' o} : Run c s (.cut s') → Run (.loop true c) s' o → Run (.loop true c) s o
  | loopCutEnd {c s s'} : Run c s (.cut s') → Run (.loop true c) s (.norm s')
  | loopEnd {b c s e s'} : Run c s (.brk 0 e s') → Run (.loop b c) s (.norm s')
  | loopOut {b c s n e s'} : Run c s (.brk (n + 1) e s') → Run (.loop b c) s (.brk n e s')
  | loopCut {b c s s'} : Run c s (.cut s') → Run (.loop b c) s (.cut s')
  | loopAt {b c s p q} : Run c s (.at_ p q) → Run (.loop b c) s (.at_ p q)
  | block {b c s s'} : Run c s (.norm s') → Run (.block b c) s (.norm s')
  | blockCutEnd {c s s'} : Run c s (.cut s') → Run (.block true c) s (.norm s')
  | blockEnd {b c s e s'} : Run c s (.brk 0 e s') → Run (.block b c) s (.norm s')
  | blockOut {b c s n e s'} : Run c s (.brk (n + 1) e s') → Run (.block b c) s (.brk n e s')
  | blockCut {b c s s'} : Run c s (.cut s') → Run (.block b c) s (.cut s')
  | blockAt {b c s p q} : Run c s (.at_ p q) → Run (.block b c) s (.at_ p q)
  | brk {n e s} : Run (.brk n e) s (.brk n e s)
  | scope {l c s s₁ o} : (∀ x, s₁.val x = s.val x) → s₁.dead = s.dead →
      (∀ m, m ≠ .stor l → s₁.at_ m = s.at_ m ∧ s₁.stored m = s.stored m ∧
        s₁.region m = s.region m ∧ s₁.owns m = s.owns m) →
      (s₁.at_ (.stor l)).src = .stor l → Run c s₁ o →
      Run (.scope l c) s (match o with
        | .norm t => .norm (killed t (s₁.at_ (.stor l)).obj)
        | .brk n e t => .brk n e (killed t (s₁.at_ (.stor l)).obj)
        | .cut t => .cut (killed t (s₁.at_ (.stor l)).obj)
        | .at_ p b => .at_ p b)
  | deferNorm {how d c s s' o o'} : Run c s (.norm s') → Run d s' o →
      o.late .fall .norm = some o' → Run (.defer_ how d c) s o'
  | deferBrk {how d c s n e s' o o'} : Run c s (.brk n e s') → how e ≠ .no → Run d s' o →
      o.late (.jump e) (.brk n e) = some o' → Run (.defer_ how d c) s o'
  | deferSkip {how d c s n e s'} : Run c s (.brk n e s') → how e ≠ .yes →
      Run (.defer_ how d c) s (.brk n e s')
  | deferCut {how d c s s' o o'} : Run c s (.cut s') → Run d s' o →
      o.late .cut .cut = some o' → Run (.defer_ how d c) s o'
  | deferAt {how d c s p q} : Run c s (.at_ p q) → Run (.defer_ how d c) s (.at_ p q)
  | useAt {k x s} : Run (.use k x) s (.at_ (.here k) (s.dead (s.val x).obj))
  | use {k x s} : ¬ s.dead (s.val x).obj → Run (.use k x) s (.norm s)
  | fresh {x i s s'} : Upd (.site i) x s s' → (s'.val x).src = .site i →
      Run (.fresh x i) s (.norm s')
  | copy {x y s} : ¬ s.dead (s.val y).obj →
      Run (.copy x y) s (.norm { s with val := set s.val x (s.val y) })
  | derive {x y s off} : ¬ s.dead (s.val y).obj →
      Run (.derive x y) s (.norm { s with val := set s.val x { s.val y with off := off } })
  | addr {x l s} : Run (.addr x l) s (.norm { s with val := set s.val x (s.at_ (.stor l)) })
  | name {x y i s s'} : ¬ s.dead (s.val y).obj → Upd (.own i) x s s' → s'.val x = s.val y →
      Run (.name x y i) s (.norm s')
  | read {x i pl s s'} : pl.alive s → Upd (.site i) x s s' → (s'.val x).src = .site i →
      (∀ n, Exact s n pl → (s'.val x).obj = s.stored n pl.path) → Run (.read x i pl) s (.norm s')
  | tied {x i pl s s'} : pl.alive s → Upd (.site i) x s s' → (s'.val x).src = .site i →
      (∀ n, Exact s n pl → s.owns n pl.path (s'.val x).obj) → Run (.tied x i pl) s (.norm s')
  | flat {x y pl s off} : ¬ s.dead (s.val y).obj → pl.alive s →
      (∀ n, Exact s n pl → s.owns n pl.path (s.val y).obj) →
      Run (.flat x y pl) s (.norm { s with val := set s.val x { s.val y with off := off } })
  /-- What an allocator that is owned at a place gives is the place's too. -/
  | install {r y s v} : ¬ s.dead (s.val y).obj →
      (∀ n p, s.owns n p (s.val y).obj ∨ s.region n p (s.val y).obj → s.region n p v.obj) →
      Run (.install r y) s (.norm { s with val := set s.val r v })
  | alloc {x i r s s'} : ¬ s.dead (s.val r).obj → Upd (.site i) x s s' →
      (s'.val x).src = .site i →
      (∀ n p, s.owns n p (s.val r).obj ∨ s.region n p (s.val r).obj →
        s.region n p (s'.val x).obj) → Run (.alloc x i r) s (.norm s')
  | free {x s} : ¬ s.dead (s.val x).obj → Run (.free x) s (.norm (killed s (s.val x).obj))
  /-- All that the place owns dies. What survives the call is owned as before it. -/
  | invalidate {pl s s'} : pl.alive s → s'.val = s.val → s'.at_ = s.at_ →
      (∀ o, s.dead o → s'.dead o) →
      (∀ n q, Exact s n pl → pl.path <+: q → s'.dead (s.stored n q) ∧
        (∀ o, s.region n q o ∨ s.owns n q o → s'.dead o)) →
      (∀ n q, s'.dead (s.stored n q) ∨ s'.stored n q = s.stored n q) →
      (∀ n q o, s.region n q o → s'.dead o ∨ s'.region n q o) →
      (∀ n q o, s.owns n q o → s'.dead o ∨ s'.owns n q o) →
      Run (.invalidate pl) s (.norm s')
  /-- Only what the place owns changes; through a pointer, which may lead into memory that
  any place reaches, also what is reached from anywhere. -/
  | replace {pl s s'} : pl.alive s → s'.val = s.val → s'.at_ = s.at_ → s'.dead = s.dead →
      (∀ n q, ¬ Hit s n q pl → s'.stored n q = s.stored n q ∧ s'.region n q = s.region n q) →
      (∀ n q l p, pl = .loc l p → ¬ Hit s n q pl → s'.owns n q = s.owns n q) →
      Run (.replace pl) s (.norm s')

/-! ## The analysis -/

inductive Anc
  /-- The value points into the object that `n` does. -/
  | obj (n : Name)
  /-- The value is `n`. -/
  | whole (n : Name)
  | stored (n : Name) (p : Path)
  | region (n : Name) (p : Path)
  | owned (n : Name) (p : Path)
deriving DecidableEq

def Anc.name : Anc → Name
  | obj n | whole n | stored n _ | region n _ | owned n _ => n

structure Fact where
  anc : List Anc
  dead : Bool
deriving DecidableEq

/-- Nothing is known. -/
def top : Fact := ⟨[], false⟩

/-- The facts of the tracked locals. -/
abbrev A := List Fact

def A.look (a : A) (x : Nat) : Fact := a.getD x top
def A.set (a : A) (x : Nat) (t : List Anc) : A := List.set a x ⟨t, false⟩

def joinF (f g : Fact) : Fact := ⟨f.anc.filter (· ∈ g.anc), f.dead && g.dead⟩
def join (a b : A) : A := List.zipWith joinF a b

/-- A state, or `none` where no path arrives. -/
def joinO : Option A → Option A → Option A
  | none, b => b
  | a, none => a
  | some a, some b => some (join a b)

def sameF (f g : Fact) : Bool :=
  f.dead == g.dead && f.anc.all (· ∈ g.anc) && g.anc.all (· ∈ f.anc)
def same (a b : A) : Bool :=
  a.length == b.length && (List.zipWith sameF a b).all id

def forgetF (g : Anc → Bool) (f : Fact) : Fact :=
  if f.dead then f else ⟨f.anc.filter (fun t => !g t), false⟩
def forget (a : A) (g : Anc → Bool) : A := a.map (forgetF g)

def killF (g : Anc → Bool) (f : Fact) : Fact := if f.anc.any g then ⟨f.anc, true⟩ else f
def kill (a : A) (g : Anc → Bool) : A := a.map (killF g)

def wholes : List Anc → List Name
  | [] => []
  | .whole n :: t => n :: wholes t
  | _ :: t => wholes t

/-- The name whose value a place is a path from, if it is known. -/
def root (a : A) : Place → Option Name
  | .loc l _ => some (.stor l)
  | .ptr x _ => match wholes (a.look x).anc with
    | [n] => some n
    | _ => none

def isOwn : Name → Bool
  | .own _ => true
  | _ => false

def isOwned : Anc → Bool
  | .owned _ _ => true
  | _ => false

/-- An anchor that says what the value is derived from. -/
def tells : Anc → Bool
  | .obj n => !isOwn n
  | _ => false

def inexact (t : List Anc) : List Anc := t.filter fun
  | .whole _ => false
  | _ => true

/-- What a place is a part of, from the anchors of the pointer that leads to it. -/
def base (a : A) : Place → List Anc
  | .loc l _ => [.obj (.stor l)]
  | .ptr x _ => inexact (a.look x).anc

/-- `dv_replaced`: whether replacing the pointers at `pl` may change what `n` owns at `q`. -/
def touched (a : A) (pl : Place) (n : Name) (q : Path) : Bool :=
  !(base a pl).any tells || isOwn n ||
  match root a pl with
  | some r => isOwn r || n == r && decide (Comp pl.path q)
  | none => Anc.obj n ∈ base a pl

def replaced (a : A) (pl : Place) : Anc → Bool
  | .obj _ | .whole _ => false
  | .stored n q | .region n q => touched a pl n q
  | .owned n q => touched a pl n q || (match pl with | .loc _ _ => false | .ptr _ _ => true)

/-- What a call that invalidates a place `p` of `r` kills. -/
def below (r : Name) (p : Path) : Anc → Bool
  | .stored n q | .region n q | .owned n q => n == r && decide (p <+: q)
  | _ => false

def isPlace : Anc → Bool
  | .obj _ | .whole _ => false
  | _ => true

/-- `dv_freed`. -/
def freed : Anc → Bool
  | .region _ _ | .owned _ _ => false
  | _ => true

/-- An allocator's region: the places that own it. -/
def regions (t : List Anc) : List Anc := t.filterMap fun
  | .owned n p | .region n p => some (.region n p)
  | _ => none

def at' (a : A) (pl : Place) (f : Name → Path → Anc) : List Anc :=
  match root a pl with
  | some r => [f r pl.path]
  | none => []

/-- The tracked locals that a statement may assign. -/
def assigned : Cmd → List Nat
  | .seq c d | .ite c d | .defer_ _ c d => assigned c ++ assigned d
  | .loop _ c | .block _ c | .scope _ c => assigned c
  | .fresh x _ | .copy x _ | .derive x _ | .addr x _ | .name x _ _ | .read x _ _
  | .tied x _ _ | .flat x _ _ | .install x _ | .alloc x _ _ => [x]
  | .skip | .brk _ _ | .use _ _ | .free _ | .invalidate _ | .replace _ => []

def clear : List Nat → A → A
  | [], a => a
  | x :: xs, a => clear xs (a.set x [])

/-- `dv_weaken`: what is still known at any point while `c` runs from `a`, or after. -/
def weaken (c : Cmd) (a : A) : A := forget (clear (assigned c) a) isPlace

/-- What the analysis finds: the state at the end, those at the exits, and the uses reported. -/
structure Res where
  norm : Option A
  brk : List (Nat × Nat × A)
  bad : List Pt

def Res.nil : Res := ⟨none, [], []⟩
def Res.one (a : A) : Res := ⟨some a, [], []⟩

/-- The states of the exits that end here, and the others, one level further out. -/
def ends : List (Nat × Nat × A) → Option A
  | [] => none
  | (0, _, a) :: r => joinO (some a) (ends r)
  | (_ + 1, _, _) :: r => ends r
def outer : List (Nat × Nat × A) → List (Nat × Nat × A)
  | [] => []
  | (0, _, _) :: r => outer r
  | (n + 1, e, a) :: r => (n, e, a) :: outer r

/-- Follows a loop until the state at the start of an iteration stops changing. -/
def fix (f : A → Option Res) (early : A → Option A) : Nat → A → Option Res
  | 0, _ => none
  | fuel + 1, a =>
    match f a with
    | none => none
    | some r =>
      match joinO r.norm (early a) with
      | none => some ⟨joinO (ends r.brk) (early a), outer r.brk, r.bad⟩
      | some b =>
        if same (join a b) a then some ⟨joinO (ends r.brk) (early a), outer r.brk, r.bad⟩
        else fix f early fuel (join a b)

/-- The deferred statement `f` on each exit. -/
def exits (how : Nat → When) (f : A → Option Res) (weak : A → A) :
    List (Nat × Nat × A) → Option Res
  | [] => some .nil
  | (n, e, a) :: r =>
    match exits how f weak r with
    | none => none
    | some t =>
      match how e with
      | .no => some ⟨none, (n, e, a) :: t.brk, t.bad⟩
      | .maybe => some ⟨none, (n, e, weak a) :: t.brk, t.bad⟩
      | .yes => match f a with
        | none => none
        | some d => some ⟨none, (d.norm.toList.map fun b => (n, e, b)) ++ t.brk,
            d.bad.map (.late (.jump e)) ++ t.bad⟩

/-- The analysis of a statement from state `a`; `none` if it runs out of `fuel` in a loop. -/
def an (fuel : Nat) : Cmd → A → Option Res
  | .skip, a => some (.one a)
  | .seq c d, a =>
    match an fuel c a with
    | none => none
    | some r => match r.norm with
      | none => some r
      | some b => match an fuel d b with
        | none => none
        | some t => some ⟨t.norm, r.brk ++ t.brk, r.bad ++ t.bad⟩
  | .ite c d, a =>
    match an fuel c a, an fuel d a with
    | some r, some t => some ⟨joinO r.norm t.norm, r.brk ++ t.brk, r.bad ++ t.bad⟩
    | _, _ => none
  | .loop b c, a => fix (an fuel c) (fun a => if b then some (weaken c a) else none) fuel a
  | .block b c, a =>
    match an fuel c a with
    | none => none
    | some r => some ⟨joinO (joinO r.norm (if b then some (weaken c a) else none)) (ends r.brk),
        outer r.brk, r.bad⟩
  | .brk n e, a => some ⟨none, [(n, e, a)], []⟩
  | .scope l c, a =>
    match an fuel c a with
    | none => none
    | some r =>
      let k := fun a => kill a (· == .obj (.stor l))
      some ⟨r.norm.map k, r.brk.map fun (n, e, a) => (n, e, k a), r.bad⟩
  | .defer_ how d c, a =>
    match an fuel c a with
    | none => none
    | some r =>
      match exits how (an fuel d) (weaken d) r.brk with
      | none => none
      | some t => match r.norm with
        | none => some ⟨none, t.brk, r.bad ++ t.bad⟩
        | some b => match an fuel d b with
          | none => none
          | some u => some ⟨u.norm, t.brk, r.bad ++ u.bad.map (.late .fall) ++ t.bad⟩
  | .use k x, a => some ⟨some a, [], if (a.look x).dead then [.here k] else []⟩
  | .fresh x i, a => some (.one (a.set x [.obj (.site i), .whole (.site i)]))
  | .copy x y, a => some (.one (a.set x (a.look y).anc))
  | .derive x y, a => some (.one (a.set x (inexact (a.look y).anc)))
  | .addr x l, a => some (.one (a.set x [.obj (.stor l), .whole (.stor l)]))
  | .name x _ i, a => some (.one (a.set x [.obj (.own i), .whole (.own i)]))
  | .read x i pl, a =>
    some (.one (a.set x (.obj (.site i) :: .whole (.site i) :: at' a pl .stored)))
  | .tied x i pl, a => some (.one (a.set x (.obj (.site i) :: at' a pl .owned)))
  | .flat x y pl, a => some (.one (a.set x (inexact (a.look y).anc ++ at' a pl .owned)))
  | .install r y, a => some (.one (a.set r (regions (a.look y).anc)))
  | .alloc x i r, a =>
    some (.one (a.set x (.obj (.site i) :: .whole (.site i) :: regions (a.look r).anc)))
  | .free x, a => some (.one (kill a fun t => freed t && t ∈ (a.look x).anc))
  | .invalidate pl, a => some (.one (match root a pl with
    | some r => kill a (below r pl.path)
    | none => a))
  | .replace pl, a => some (.one (forget a (replaced a pl)))

/-! ## Well-formed statements -/

/-- The names that a statement gives a value to. -/
def defs : Cmd → List Name
  | .seq c d | .ite c d | .defer_ _ c d => defs c ++ defs d
  | .loop _ c | .block _ c => defs c
  | .scope l c => .stor l :: defs c
  | .fresh _ i | .read _ i _ | .tied _ i _ | .alloc _ i _ => [.site i]
  | .name _ _ i => [.own i]
  | _ => []

def Place.stors : Place → List Name
  | .loc l _ => [.stor l]
  | .ptr _ _ => []

/-- The names that a statement may leave in the facts. -/
def intro_ : Cmd → List Name
  | .seq c d | .ite c d | .defer_ _ c d => intro_ c ++ intro_ d
  | .loop _ c | .block _ c => intro_ c
  | .scope l c => .stor l :: intro_ c
  | .fresh _ i | .alloc _ i _ => [.site i]
  | .read _ i pl | .tied _ i pl => .site i :: pl.stors
  | .flat _ _ pl => pl.stors
  | .name _ _ i => [.own i]
  | .addr _ l => [.stor l]
  | _ => []

/-- The names of the uses in a statement. -/
def uses : Cmd → List Nat
  | .seq c d | .ite c d | .defer_ _ c d => uses c ++ uses d
  | .loop _ c | .block _ c | .scope _ c => uses c
  | .use k _ => [k]
  | _ => []

/-- The names of the exits that may leave a statement. -/
def jumps : Cmd → List Nat
  | .seq c d | .ite c d => jumps c ++ jumps d
  | .loop _ c | .block _ c | .scope _ c | .defer_ _ _ c => jumps c
  | .brk _ e => [e]
  | _ => []

def Disj {α} (a b : List α) : Prop := ∀ x, x ∈ a → x ∉ b

/-- Each expression and each statement has its own name, and a local is named in its scope. -/
def Wf : Cmd → Prop
  | .seq c d => Wf c ∧ Wf d ∧ Disj (intro_ c) (defs d) ∧ Disj (uses c) (uses d)
  | .ite c d => Wf c ∧ Wf d ∧ Disj (uses c) (uses d)
  | .loop _ c | .block _ c => Wf c
  | .scope l c => Wf c ∧ .stor l ∉ defs c
  | .defer_ _ d c => Wf d ∧ Wf c ∧ Disj (intro_ c) (defs d) ∧ Disj (uses c) (uses d) ∧
      (jumps c).Nodup
  | _ => True

/-! ## What facts say -/

def holds (s : St) (v : Val) : Anc → Prop
  | .obj n => v.obj = (s.at_ n).obj ∧ (isOwn n = false → v.src = n)
  | .whole n => v = s.at_ n
  | .stored n q => v.obj = s.stored n q
  | .region n q => s.region n q v.obj
  | .owned n q => s.owns n q v.obj

/-- What fact `f` says of the value `v`. Of a dead value, its anchors say nothing. -/
def ok (s : St) (v : Val) (f : Fact) : Prop :=
  (f.dead = true → s.dead v.obj) ∧ (s.dead v.obj ∨ ∀ t ∈ f.anc, holds s v t)

def Sat (a : A) (s : St) : Prop := ∀ x, ok s (s.val x) (a.look x)

/-- A name is derived from itself. -/
def Src (s : St) : Prop := ∀ n, isOwn n = false → (s.at_ n).src = n

/-- The facts mention only names that `P` allows. -/
def Names (a : A) (P : Name → Prop) : Prop := ∀ x t, t ∈ (a.look x).anc → P t.name

theorem ok_top (s : St) (v : Val) : ok s v top := ⟨nofun, .inr nofun⟩

/-! ### Lookups -/

theorem look_set (a : A) (x y : Nat) (t : List Anc) :
    (a.set x t).look y = if y = x ∧ x < a.length then ⟨t, false⟩ else a.look y := by
  unfold A.look A.set
  simp only [List.getD_eq_getElem?_getD, List.getElem?_set]
  by_cases h : x = y
  · subst h
    by_cases h' : x < a.length
    · simp [h']
    · simp [h', List.getElem?_eq_none (Nat.le_of_not_lt h')]
  · simp [h, Ne.symm h]

theorem look_map (a : A) (g : Fact → Fact) (h : g top = top) (x : Nat) :
    A.look (a.map g) x = g (a.look x) := by
  unfold A.look
  simp only [List.getD_eq_getElem?_getD, List.getElem?_map]
  cases a[x]? <;> simp [h]

theorem look_forget (a : A) (g : Anc → Bool) (x : Nat) :
    (forget a g).look x = forgetF g (a.look x) := look_map a _ rfl x

theorem look_kill (a : A) (g : Anc → Bool) (x : Nat) :
    (kill a g).look x = killF g (a.look x) := look_map a _ rfl x

theorem look_join (a b : A) (x : Nat) :
    (join a b).look x = joinF (a.look x) (b.look x) ∨ (join a b).look x = top := by
  unfold A.look join
  simp only [List.getD_eq_getElem?_getD, List.getElem?_zipWith]
  cases a[x]? <;> cases b[x]? <;> simp

theorem same_look {a b : A} (h : same a b = true) (x : Nat) :
    sameF (a.look x) (b.look x) = true := by
  simp only [same, Bool.and_eq_true, beq_iff_eq, List.all_eq_true] at h
  obtain ⟨hl, h⟩ := h
  by_cases hx : x < a.length
  · have hx' : x < b.length := hl ▸ hx
    have := h (sameF a[x] b[x]) (by
      rw [List.mem_iff_getElem]
      exact ⟨x, by simp; omega, by simp⟩)
    simpa [A.look, List.getD_eq_getElem?_getD, hx, hx'] using this
  · have hx' : ¬ x < b.length := hl ▸ hx
    simp [A.look, List.getD_eq_getElem?_getD, List.getElem?_eq_none (Nat.le_of_not_lt hx),
      List.getElem?_eq_none (Nat.le_of_not_lt hx')]
    rfl

/-! ### Joins -/

theorem ok_sub {s v f g} (h : ok s v f) (hd : g.dead = true → f.dead = true)
    (ha : ∀ t ∈ g.anc, t ∈ f.anc) : ok s v g :=
  ⟨fun x => h.1 (hd x), h.2.imp id fun k t ht => k t (ha t ht)⟩

theorem sat_joinL {a b s} (h : Sat a s) : Sat (join a b) s := by
  intro x
  rcases look_join a b x with e | e <;> rw [e]
  · exact ok_sub (h x) (by simp [joinF]; intro h _; exact h) (by simp [joinF]; intro t h _; exact h)
  · exact ok_top _ _

theorem sat_joinR {a b s} (h : Sat b s) : Sat (join a b) s := by
  intro x
  rcases look_join a b x with e | e <;> rw [e]
  · exact ok_sub (h x) (by simp [joinF]) (by simp [joinF])
  · exact ok_top _ _

theorem sat_same {a b s} (h : same a b = true) (k : Sat a s) : Sat b s := by
  intro x
  have := same_look h x
  simp only [sameF, Bool.and_eq_true, beq_iff_eq, List.all_eq_true, decide_eq_true_eq] at this
  exact ok_sub (k x) (by rw [this.1.1]; exact id) this.2

def SatO (a : Option A) (s : St) : Prop := ∃ b, a = some b ∧ Sat b s

theorem sat_joinO {a b s} (h : SatO a s ∨ SatO b s) : SatO (joinO a b) s := by
  rcases h with ⟨c, rfl, h⟩ | ⟨c, rfl, h⟩
  · cases b with
    | none => exact ⟨c, rfl, h⟩
    | some b => exact ⟨_, rfl, sat_joinL h⟩
  · cases a with
    | none => exact ⟨c, rfl, h⟩
    | some a => exact ⟨_, rfl, sat_joinR h⟩

theorem names_join {a b P} (h : Names a P) : Names (join a b) P := by
  intro x t ht
  rcases look_join a b x with e | e <;> rw [e] at ht
  · simp only [joinF, List.mem_filter] at ht
    exact h x t ht.1
  · cases ht

def NamesO (a : Option A) (P : Name → Prop) : Prop := ∀ b, a = some b → Names b P

theorem names_joinO {a b P} (h : NamesO a P) (k : NamesO b P) : NamesO (joinO a b) P := by
  intro c hc
  cases a with
  | none => exact k c hc
  | some a => cases b with
    | none => exact h c hc
    | some b => cases hc; exact names_join (h a rfl)

/-! ### Changes of facts -/

theorem names_mono {a P Q} (h : Names a P) (k : ∀ n, P n → Q n) : Names a Q :=
  fun x t ht => k _ (h x t ht)

theorem names_set {a : A} {P x t} (h : Names a P) (k : ∀ u ∈ t, P u.name) :
    Names (a.set x t) P := by
  intro y u hu
  rw [look_set] at hu
  split at hu
  · exact k u hu
  · exact h y u hu

theorem names_forget {a P g} (h : Names a P) : Names (forget a g) P := by
  intro y u hu
  rw [look_forget] at hu
  unfold forgetF at hu
  split at hu
  · exact h y u hu
  · exact h y u (List.mem_filter.1 hu).1

theorem names_kill {a P g} (h : Names a P) : Names (kill a g) P := by
  intro y u hu
  rw [look_kill] at hu
  unfold killF at hu
  split at hu <;> exact h y u hu

theorem names_clear {xs : List Nat} : ∀ {a P}, Names a P → Names (clear xs a) P := by
  induction xs with
  | nil => exact id
  | cons x xs ih => exact fun h => ih (names_set h nofun)

theorem names_weaken {c a P} (h : Names a P) : Names (weaken c a) P :=
  names_forget (names_clear h)

theorem names_inexact {t : List Anc} {P : Name → Prop} (h : ∀ u ∈ t, P u.name) :
    ∀ u ∈ inexact t, P u.name := fun u hu => h u (List.mem_filter.1 hu).1

theorem names_regions {t : List Anc} {P : Name → Prop} (h : ∀ u ∈ t, P u.name) :
    ∀ u ∈ regions t, P u.name := by
  intro u hu
  simp only [regions, List.mem_filterMap] at hu
  obtain ⟨w, hw, e⟩ := hu
  have := h w hw
  split at e <;> simp only [Option.some.injEq, reduceCtorEq] at e
  all_goals subst e; exact this

theorem mem_wholes {t : List Anc} {n : Name} (h : n ∈ wholes t) : Anc.whole n ∈ t := by
  induction t with
  | nil => cases h
  | cons u t ih =>
    cases u <;> simp only [wholes, List.mem_cons] at h ⊢
    case whole m => exact h.imp (fun e => by rw [e]) ih
    all_goals exact .inr (ih h)

theorem root_ptr {a : A} {x p n} (h : root a (.ptr x p) = some n) :
    Anc.whole n ∈ (a.look x).anc := by
  simp only [root] at h
  split at h
  · rename_i m e
    cases h
    exact mem_wholes (by rw [e]; exact .head _)
  · cases h

theorem names_at {a : A} {P : Name → Prop} {pl f} (h : Names a P) (k : ∀ n ∈ pl.stors, P n)
    (e : ∀ n p, (f n p).name = n) : ∀ u ∈ at' a pl f, P u.name := by
  intro u hu
  unfold at' at hu
  split at hu
  · rename_i r hr
    rw [List.mem_singleton.1 hu, e]
    cases pl with
    | loc l p => cases hr; exact k _ (.head _)
    | ptr x p => exact h x _ (root_ptr hr)
  · cases hu

/-! ### What a run leaves alone -/

/-- What statement `c` cannot have changed between `s` and `t`. -/
structure Frame (c : Cmd) (s t : St) : Prop where
  at_ : ∀ n, n ∉ defs c → t.at_ n = s.at_ n
  val : ∀ x, x ∉ assigned c → t.val x = s.val x
  dead : ∀ o, s.dead o → t.dead o
  src : Src s → Src t

theorem Frame.refl (c : Cmd) (s : St) : Frame c s s := ⟨fun _ _ => rfl, fun _ _ => rfl, fun _ h => h, id⟩

theorem Frame.trans {c s t u} (h : Frame c s t) (k : Frame c t u) : Frame c s u :=
  ⟨fun n hn => (k.at_ n hn).trans (h.at_ n hn), fun x hx => (k.val x hx).trans (h.val x hx),
    fun o ho => k.dead o (h.dead o ho), fun hs => k.src (h.src hs)⟩

theorem Frame.mono {c d s t} (h : Frame c s t) (hd : ∀ n, n ∈ defs c → n ∈ defs d)
    (ha : ∀ x, x ∈ assigned c → x ∈ assigned d) : Frame d s t :=
  ⟨fun n hn => h.at_ n fun k => hn (hd n k), fun x hx => h.val x fun k => hx (ha x k), h.dead, h.src⟩

def FrameO (c : Cmd) (s : St) : Out → Prop
  | .norm t | .brk _ _ t | .cut t => Frame c s t
  | .at_ _ _ => True

theorem upd_frame {n x s s'} {c : Cmd} (h : Upd n x s s') (hd : n ∈ defs c) (ha : x ∈ assigned c)
    (hs : isOwn n = false → (s'.val x).src = n) : Frame c s s' where
  at_ m hm := h.at_ m fun e => hm (by rw [e]; exact hd)
  val y hy := h.val y fun e => hy (by rw [e]; exact ha)
  dead o ho := h.dead ▸ ho
  src k m hm := by
    by_cases e : m = n
    · subst e; rw [← h.new]; exact hs hm
    · rw [h.at_ m e]; exact k m hm

theorem set_frame {s : St} {c : Cmd} {x v} (ha : x ∈ assigned c) :
    Frame c s { s with val := set s.val x v } where
  at_ _ _ := rfl
  val y hy := ite_eq_right fun e => hy (by rw [e]; exact ha)
  dead _ h := h
  src := id

private theorem inl {α} {a b : List α} : ∀ x, x ∈ a → x ∈ a ++ b := fun _ => List.mem_append_left _
private theorem inr {α} {a b : List α} : ∀ x, x ∈ b → x ∈ a ++ b := fun _ => List.mem_append_right _

theorem frame {c s o} (h : Run c s o) : FrameO c s o := by
  induction h with
  | stop | skip | brk | use _ => exact Frame.refl _ _
  | useAt => trivial
  | @seq c d s s' o _ _ ih1 ih2 =>
    have i1 : Frame (.seq c d) s s' := Frame.mono ih1 inl inl
    cases o <;> first
      | trivial
      | exact i1.trans (Frame.mono ih2 inr inr)
  | @seqOut c d s o _ _ ih =>
    cases o <;> first
      | trivial
      | exact Frame.mono ih inl inl
  | @iteL c d s o _ ih =>
    cases o <;> first
      | trivial
      | exact Frame.mono ih inl inl
  | @iteR c d s o _ ih =>
    cases o <;> first
      | trivial
      | exact Frame.mono ih inr inr
  | @loopNext b c s s' o _ _ ih1 ih2 =>
    cases o <;> first
      | trivial
      | exact (Frame.mono ih1 (fun _ => id) (fun _ => id) : Frame (.loop b c) _ _).trans ih2
  | @loopCutNext c s s' o _ _ ih1 ih2 =>
    cases o <;> first
      | trivial
      | exact (Frame.mono ih1 (fun _ => id) (fun _ => id) : Frame (.loop true c) _ _).trans ih2
  | loopCutEnd _ ih | loopEnd _ ih | loopOut _ ih | loopCut _ ih | block _ ih | blockCutEnd _ ih
  | blockEnd _ ih | blockOut _ ih | blockCut _ ih => exact Frame.mono ih (fun _ => id) (fun _ => id)
  | loopAt | blockAt | deferAt => trivial
  | @scope l c s s₁ o hv hd hm hs _ ih =>
    have i : Frame (.scope l c) s s₁ := {
      at_ := fun n hn => (hm n fun e => hn (by simp [defs, e])).1
      val := fun x _ => hv x
      dead := fun o ho => hd ▸ ho
      src := fun k n hn => by
        by_cases e : n = .stor l
        · subst e; exact hs
        · rw [(hm n e).1]; exact k n hn }
    have k : ∀ t, Frame c s₁ t → Frame (.scope l c) s (killed t (s₁.at_ (.stor l)).obj) :=
      fun t ht => i.trans <| Frame.trans (t := t)
        (ht.mono (d := .scope l c) (fun _ => List.mem_cons_of_mem _) (fun _ => id))
        ⟨fun _ _ => rfl, fun _ _ => rfl, fun _ h => Or.inl h, id⟩
    cases o <;> first
      | trivial
      | exact k _ ih
  | @deferNorm how d c s s' o o' _ _ e ih1 ih2 =>
    cases o <;> simp only [Out.late, Option.some.injEq, reduceCtorEq] at e <;> subst e <;> first
      | trivial
      | exact (Frame.mono ih1 inr inr : Frame (.defer_ how d c) _ _).trans
          (Frame.mono ih2 inl inl)
  | @deferBrk how d c s n e' s' o o' _ _ _ e ih1 ih2 =>
    cases o <;> simp only [Out.late, Option.some.injEq, reduceCtorEq] at e <;> subst e <;> first
      | trivial
      | exact (Frame.mono ih1 inr inr : Frame (.defer_ how d c) _ _).trans
          (Frame.mono ih2 inl inl)
  | deferSkip _ _ ih => exact Frame.mono ih inr inr
  | @deferCut how d c s s' o o' _ _ e ih1 ih2 =>
    cases o <;> simp only [Out.late, Option.some.injEq, reduceCtorEq] at e <;> subst e <;> first
      | trivial
      | exact (Frame.mono ih1 inr inr : Frame (.defer_ how d c) _ _).trans
          (Frame.mono ih2 inl inl)
  | fresh h hs => exact upd_frame h (.head _) (.head _) fun _ => hs
  | read _ h hs _ => exact upd_frame h (.head _) (.head _) fun _ => hs
  | tied _ h hs _ => exact upd_frame h (.head _) (.head _) fun _ => hs
  | alloc _ h hs _ => exact upd_frame h (.head _) (.head _) fun _ => hs
  | name _ h _ => exact upd_frame h (.head _) (.head _) nofun
  | copy | derive | addr | flat | install => exact set_frame (.head _)
  | free _ => exact ⟨fun _ _ => rfl, fun _ _ => rfl, fun _ h => .inl h, id⟩
  | invalidate _ hv ha hd => exact ⟨fun _ _ => by rw [ha], fun _ _ => by rw [hv], hd, fun k n => ha ▸ k n⟩
  | replace _ hv ha hd => exact ⟨fun _ _ => by rw [ha], fun _ _ => by rw [hv], fun _ h => hd ▸ h, fun k n => ha ▸ k n⟩

/-! ### Weakening -/

theorem look_clear (xs : List Nat) (a : A) (x : Nat) :
    (clear xs a).look x = a.look x ∧ x ∉ xs ∨ (clear xs a).look x = top := by
  induction xs generalizing a with
  | nil => exact .inl ⟨rfl, nofun⟩
  | cons y xs ih =>
    rcases ih (a.set y []) with ⟨e, h⟩ | e
    · rw [look_set] at e
      split at e
      · exact .inr e
      · rename_i hn
        by_cases k : x = y
        · subst k
          right
          have : ¬ x < a.length := fun h => hn ⟨rfl, h⟩
          rw [clear, e]
          simp [A.look, List.getD_eq_getElem?_getD, List.getElem?_eq_none (Nat.le_of_not_lt this)]
        · exact .inl ⟨e, by simp [k, h]⟩
    · exact .inr e

theorem sat_weaken {c a s t} (h : Sat a s) (hf : Names a (· ∉ defs c)) (k : Frame c s t) :
    Sat (weaken c a) t := by
  intro x
  rw [weaken, look_forget]
  rcases look_clear (assigned c) a x with ⟨e, hx⟩ | e
  · rw [e, k.val x hx]
    have hx' := h x
    unfold forgetF
    split
    · rename_i d
      exact ⟨fun _ => k.dead _ (hx'.1 d), .inl (k.dead _ (hx'.1 d))⟩
    · refine ⟨nofun, hx'.2.imp (k.dead _) fun g u hu => ?_⟩
      obtain ⟨hu, hp⟩ := List.mem_filter.1 hu
      have := g u hu
      have hn := k.at_ _ (hf x u hu)
      cases u <;> simp [isPlace] at hp
      all_goals simp only [Anc.name] at hn; simp only [holds, hn] at this ⊢; exact this
  · rw [e]; exact ok_top _ _

/-! ### Names that the analysis brings in -/

theorem names_ends {r : List (Nat × Nat × A)} {P} (h : ∀ x ∈ r, Names x.2.2 P) :
    NamesO (ends r) P := by
  induction r with
  | nil => nofun
  | cons x r ih =>
    obtain ⟨n, e, a⟩ := x
    have := ih fun y hy => h y (.tail _ hy)
    cases n with
    | zero => exact names_joinO (fun b hb => by cases hb; exact h _ (.head _)) this
    | succ n => exact this

theorem mem_outer {r : List (Nat × Nat × A)} {n e a} :
    (n, e, a) ∈ outer r ↔ (n + 1, e, a) ∈ r := by
  induction r with
  | nil => simp [outer]
  | cons x r ih =>
    obtain ⟨m, e', a'⟩ := x
    cases m <;> simp [outer, ih]

theorem sat_ends {r : List (Nat × Nat × A)} {e a s} (h : (0, e, a) ∈ r) (k : Sat a s) :
    SatO (ends r) s := by
  induction r with
  | nil => cases h
  | cons x r ih =>
    obtain ⟨n, e', b⟩ := x
    cases n with
    | zero =>
      rcases List.mem_cons.1 h with h | h
      · cases h; exact sat_joinO (.inl ⟨_, rfl, k⟩)
      · exact sat_joinO (.inr (ih h))
    | succ n =>
      rcases List.mem_cons.1 h with h | h
      · cases h
      · exact ih h

/-- More fuel changes no result. -/
theorem fix_more {f : A → Option Res} {early : A → Option A} {fuel a R}
    (h : fix f early fuel a = some R) : fix f early (fuel + 1) a = some R := by
  induction fuel generalizing a with
  | zero => cases h
  | succ fuel ih =>
    rw [fix] at h ⊢
    cases hr : f a with
    | none => rw [hr] at h; cases h
    | some r =>
      rw [hr] at h
      dsimp only at h ⊢
      cases hb : joinO r.norm (early a) with
      | none => rw [hb] at h; exact h
      | some b =>
        rw [hb] at h
        dsimp only at h ⊢
        split at h
        · rename_i hs; rw [ite_eq_left hs]; exact h
        · rename_i hs; rw [ite_eq_right hs]; exact ih h

/-- What a loop's analysis settles on. -/
theorem fix_spec {f : A → Option Res} {early : A → Option A} {fuel a R}
    (h : fix f early fuel a = some R) :
    ∃ I r, f I = some r ∧ (∀ s, Sat a s → Sat I s) ∧ (∀ P, Names a P → Names I P) ∧
      (∀ s, SatO (joinO r.norm (early I)) s → Sat I s) ∧ fix f early fuel I = some R ∧
      R = ⟨joinO (ends r.brk) (early I), outer r.brk, r.bad⟩ := by
  induction fuel generalizing a with
  | zero => cases h
  | succ fuel ih =>
    have h0 := h
    unfold fix at h
    split at h
    · cases h
    · rename_i r hr
      split at h
      · rename_i hn
        exact ⟨a, r, hr, fun _ => id, fun _ => id, fun s ⟨b, hb, _⟩ => (by rw [hn] at hb; cases hb),
          h0, by cases h; rfl⟩
      · rename_i b hb
        split at h
        · rename_i hs
          exact ⟨a, r, hr, fun _ => id, fun _ => id,
            fun s ⟨c, hc, k⟩ => by rw [hb] at hc; cases hc; exact sat_same hs (sat_joinR k),
            h0, by cases h; rfl⟩
        · obtain ⟨I, r', h1, h2, h3, h4, h5, h6⟩ := ih h
          refine ⟨I, r', h1, fun s k => h2 s (sat_joinL k), fun P k => h3 P (names_join k), h4, ?_, h6⟩
          -- With one more step of fuel, the state it settles on is still settled.
          exact fix_more h5

/-- The deferred statement's analysis, on each exit. -/
theorem exits_spec {how f weak} {l : List (Nat × Nat × A)} {R}
    (h : exits how f weak l = some R) :
    R.norm = none ∧
    (∀ n e a, (n, e, a) ∈ l → match how e with
      | .no => (n, e, a) ∈ R.brk
      | .maybe => (n, e, weak a) ∈ R.brk
      | .yes => ∃ d, f a = some d ∧ ∀ b, d.norm = some b → (n, e, b) ∈ R.brk) ∧
    (∀ n e b, (n, e, b) ∈ R.brk → ∃ a, (n, e, a) ∈ l ∧
      (b = a ∨ b = weak a ∨ ∃ d, f a = some d ∧ d.norm = some b)) ∧
    (∀ p, p ∈ R.bad → ∃ n e a d q, (n, e, a) ∈ l ∧ how e = .yes ∧ f a = some d ∧ q ∈ d.bad ∧
      p = .late (.jump e) q) ∧
    (R.brk.map (·.2.1)).Sublist (l.map (·.2.1)) := by
  induction l generalizing R with
  | nil => cases h; exact ⟨rfl, nofun, nofun, nofun, .slnil⟩
  | cons x l ih =>
    obtain ⟨n, e, a⟩ := x
    unfold exits at h
    split at h
    · cases h
    rename_i t ht
    obtain ⟨-, i2, i3, i4, i5⟩ := ih ht
    split at h
    · rename_i hw
      cases h
      refine ⟨rfl, ?_, ?_, ?_, i5.cons_cons _⟩
      · intro n' e' a' hm
        rcases List.mem_cons.1 hm with hm | hm
        · cases hm; simp only [hw]; exact .head _
        · have := i2 _ _ _ hm
          split at this <;> rename_i hw' <;> simp only [hw']
          · exact .tail _ this
          · exact .tail _ this
          · obtain ⟨d, h1, h2⟩ := this; exact ⟨d, h1, fun b hb => .tail _ (h2 b hb)⟩
      · intro n' e' b hm
        rcases List.mem_cons.1 hm with hm | hm
        · cases hm; exact ⟨a, .head _, .inl rfl⟩
        · obtain ⟨a', h1, h2⟩ := i3 _ _ _ hm; exact ⟨a', .tail _ h1, h2⟩
      · intro p hp
        obtain ⟨n', e', a', d, q, h1, h2⟩ := i4 p hp; exact ⟨n', e', a', d, q, .tail _ h1, h2⟩
    · rename_i hw
      cases h
      refine ⟨rfl, ?_, ?_, ?_, i5.cons_cons _⟩
      · intro n' e' a' hm
        rcases List.mem_cons.1 hm with hm | hm
        · cases hm; simp only [hw]; exact .head _
        · have := i2 _ _ _ hm
          split at this <;> rename_i hw' <;> simp only [hw']
          · exact .tail _ this
          · exact .tail _ this
          · obtain ⟨d, h1, h2⟩ := this; exact ⟨d, h1, fun b hb => .tail _ (h2 b hb)⟩
      · intro n' e' b hm
        rcases List.mem_cons.1 hm with hm | hm
        · cases hm; exact ⟨a, .head _, .inr (.inl rfl)⟩
        · obtain ⟨a', h1, h2⟩ := i3 _ _ _ hm; exact ⟨a', .tail _ h1, h2⟩
      · intro p hp
        obtain ⟨n', e', a', d, q, h1, h2⟩ := i4 p hp; exact ⟨n', e', a', d, q, .tail _ h1, h2⟩
    · rename_i hw
      split at h
      · cases h
      rename_i d hd
      cases h
      refine ⟨rfl, ?_, ?_, ?_, ?_⟩
      · intro n' e' a' hm
        rcases List.mem_cons.1 hm with hm | hm
        · cases hm; simp only [hw]
          exact ⟨d, hd, fun b hb => List.mem_append_left _ (by simp [hb])⟩
        · have := i2 _ _ _ hm
          split at this <;> rename_i hw' <;> simp only [hw']
          · exact List.mem_append_right _ this
          · exact List.mem_append_right _ this
          · obtain ⟨d, h1, h2⟩ := this; exact ⟨d, h1, fun b hb => List.mem_append_right _ (h2 b hb)⟩
      · intro n' e' b hm
        rcases List.mem_append.1 hm with hm | hm
        · simp only [List.mem_map, Option.mem_toList, Option.mem_def] at hm
          obtain ⟨c, hc, hm⟩ := hm
          cases hm; exact ⟨a, .head _, .inr (.inr ⟨d, hd, hc⟩)⟩
        · obtain ⟨a', h1, h2⟩ := i3 _ _ _ hm; exact ⟨a', .tail _ h1, h2⟩
      · intro p hp
        rcases List.mem_append.1 hp with hp | hp
        · obtain ⟨q, hq, e⟩ := List.mem_map.1 hp
          exact ⟨n, _, a, d, q, .head _, hw, hd, hq, e.symm⟩
        · obtain ⟨n', e', a', d, q, h1, h2⟩ := i4 p hp; exact ⟨n', e', a', d, q, .tail _ h1, h2⟩
      · cases d.norm with
        | none => exact i5.cons _
        | some b => exact i5.cons_cons _

/-- The use that a point is of. -/
def key : Pt → Nat
  | .here k => k
  | .late _ p => key p

/-- What holds of a result whatever the run. -/
structure Tidy (c : Cmd) (a : A) (r : Res) : Prop where
  norm : ∀ P, Names a P → (∀ n ∈ intro_ c, P n) → NamesO r.norm P
  brk : ∀ P, Names a P → (∀ n ∈ intro_ c, P n) → ∀ x ∈ r.brk, Names x.2.2 P
  bad : ∀ p ∈ r.bad, key p ∈ uses c
  jumps : (r.brk.map (·.2.1)).Sublist (jumps c)

theorem outer_sub (l : List (Nat × Nat × A)) :
    ((outer l).map (·.2.1)).Sublist (l.map (·.2.1)) := by
  induction l with
  | nil => exact .slnil
  | cons x l ih =>
    obtain ⟨n, e, a⟩ := x
    cases n with
    | zero => exact ih.cons _
    | succ n => exact ih.cons_cons _

theorem tidy_one {c a b} (h : ∀ P, Names a P → (∀ n ∈ intro_ c, P n) → Names b P) :
    Tidy c a (.one b) :=
  ⟨fun P h1 h2 _ e => by cases e; exact h P h1 h2, fun _ _ _ => nofun, nofun, List.nil_sublist _⟩

theorem tidy {fuel c a r} (h : an fuel c a = some r) : Tidy c a r := by
  induction c generalizing a r with
  | skip => cases h; exact tidy_one fun _ h _ => h
  | seq c d ih1 ih2 =>
    simp only [an] at h
    split at h
    · cases h
    rename_i r1 h1
    have i1 := ih1 h1
    split at h
    · cases h
      exact ⟨fun P hP k => i1.norm P hP fun n hn => k n (inl _ hn),
        fun P hP k => i1.brk P hP fun n hn => k n (inl _ hn), fun p hp => inl _ (i1.bad p hp),
        i1.jumps.trans (List.sublist_append_left _ _)⟩
    · rename_i b hb
      split at h
      · cases h
      rename_i r2 h2
      cases h
      have i2 := ih2 h2
      refine ⟨fun P hP k => i2.norm P (i1.norm P hP (fun n hn => k n (inl _ hn)) b hb) fun n hn => k n (inr _ hn), ?_, ?_, ?_⟩
      · intro P hP k x hx
        rcases List.mem_append.1 hx with hx | hx
        · exact i1.brk P hP (fun n hn => k n (inl _ hn)) x hx
        · exact i2.brk P (i1.norm P hP (fun n hn => k n (inl _ hn)) b hb) (fun n hn => k n (inr _ hn)) x hx
      · intro p hp
        rcases List.mem_append.1 hp with hp | hp
        · exact inl _ (i1.bad p hp)
        · exact inr _ (i2.bad p hp)
      · simpa [jumps] using i1.jumps.append i2.jumps
  | ite c d ih1 ih2 =>
    simp only [an] at h
    split at h
    · rename_i r1 r2 h1 h2
      cases h
      have i1 := ih1 h1
      have i2 := ih2 h2
      refine ⟨fun P hP k => names_joinO (i1.norm P hP fun n hn => k n (inl _ hn)) (i2.norm P hP fun n hn => k n (inr _ hn)), ?_, ?_, ?_⟩
      · intro P hP k x hx
        rcases List.mem_append.1 hx with hx | hx
        · exact i1.brk P hP (fun n hn => k n (inl _ hn)) x hx
        · exact i2.brk P hP (fun n hn => k n (inr _ hn)) x hx
      · intro p hp
        rcases List.mem_append.1 hp with hp | hp
        · exact inl _ (i1.bad p hp)
        · exact inr _ (i2.bad p hp)
      · simpa [jumps] using i1.jumps.append i2.jumps
    · cases h
  | loop b c ih =>
    obtain ⟨I, r', h1, -, h3, -, -, rfl⟩ := fix_spec h
    have i := ih h1
    have he : ∀ P, Names a P → NamesO (if b then some (weaken c I) else none) P := by
      intro P hP x hx
      split at hx <;> cases hx
      exact names_weaken (h3 P hP)
    exact ⟨fun P hP k => names_joinO (names_ends (i.brk P (h3 P hP) k)) (he P hP),
      fun P hP k x hx => i.brk P (h3 P hP) k (x.1 + 1, x.2) (mem_outer.1 hx), i.bad,
      (outer_sub _).trans i.jumps⟩
  | block b c ih =>
    simp only [an] at h
    split at h
    · cases h
    rename_i r1 h1
    cases h
    have i := ih h1
    have he : ∀ P, Names a P → NamesO (if b then some (weaken c a) else none) P := by
      intro P hP x hx
      split at hx <;> cases hx
      exact names_weaken hP
    exact ⟨fun P hP k => names_joinO (names_joinO (i.norm P hP k) (he P hP)) (names_ends (i.brk P hP k)),
      fun P hP k x hx => i.brk P hP k (x.1 + 1, x.2) (mem_outer.1 hx), i.bad,
      (outer_sub _).trans i.jumps⟩
  | brk n e =>
    cases h
    refine ⟨fun _ _ _ => nofun, fun P hP _ x hx => ?_, nofun, List.Sublist.refl _⟩
    cases List.mem_singleton.1 hx; exact hP
  | scope l c ih =>
    simp only [an] at h
    split at h
    · cases h
    rename_i r1 h1
    cases h
    have i := ih h1
    refine ⟨fun P hP k x hx => ?_, fun P hP k x hx => ?_, i.bad, ?_⟩
    · obtain ⟨y, hy, rfl⟩ := Option.map_eq_some_iff.1 hx
      exact names_kill (i.norm P hP (fun n hn => k n (.tail _ hn)) y hy)
    · obtain ⟨y, hy, rfl⟩ := List.mem_map.1 hx
      exact names_kill (i.brk P hP (fun n hn => k n (.tail _ hn)) y hy)
    · simpa [Function.comp_def, jumps] using i.jumps
  | defer_ how d c ihd ihc =>
    simp only [an] at h
    split at h
    · cases h
    rename_i r1 h1
    have i := ihc h1
    split at h
    · cases h
    rename_i t ht
    obtain ⟨-, -, e3, e4, e5⟩ := exits_spec ht
    have hb : ∀ P, Names a P → (∀ n ∈ intro_ (.defer_ how d c), P n) → ∀ x ∈ t.brk, Names x.2.2 P := by
      intro P hP k x hx
      obtain ⟨a', h1, h2⟩ := e3 x.1 x.2.1 x.2.2 hx
      have ha := i.brk P hP (fun n hn => k n (inr _ hn)) _ h1
      rcases h2 with h2 | h2 | ⟨u, h2, h3⟩
      · rw [h2]; exact ha
      · rw [h2]; exact names_weaken ha
      · exact (ihd h2).norm P ha (fun n hn => k n (inl _ hn)) _ h3
    have hk : ∀ p ∈ t.bad, key p ∈ uses (.defer_ how d c) := by
      intro p hp
      obtain ⟨n, e, a', u, q, -, -, h2, h3, rfl⟩ := e4 p hp
      exact inl _ ((ihd h2).bad q h3)
    split at h
    · cases h
      refine ⟨fun _ _ _ => nofun, hb, ?_, e5.trans i.jumps⟩
      intro p hp
      rcases List.mem_append.1 hp with hp | hp
      · exact inr _ (i.bad p hp)
      · exact hk p hp
    · rename_i b hb'
      split at h
      · cases h
      rename_i u hu
      cases h
      refine ⟨fun P hP k => (ihd hu).norm P (i.norm P hP (fun n hn => k n (inr _ hn)) b hb') fun n hn => k n (inl _ hn), hb, ?_, e5.trans i.jumps⟩
      intro p hp
      simp only [List.mem_append, List.mem_map] at hp
      rcases hp with (hp | ⟨q, hq, rfl⟩) | hp
      · exact inr _ (i.bad p hp)
      · exact inl _ ((ihd hu).bad q hq)
      · exact hk p hp
  | use k x =>
    cases h
    refine ⟨fun P hP _ b hb => by cases hb; exact hP, fun _ _ _ => nofun, ?_, List.Sublist.refl _⟩
    intro p hp
    dsimp only at hp
    split at hp
    · rw [List.mem_singleton.1 hp]; exact .head _
    · cases hp
  | fresh x i => cases h; exact tidy_one fun P h k => names_set h (by simpa [Anc.name, intro_] using k)
  | name x y i => cases h; exact tidy_one fun P h k => names_set h (by simpa [Anc.name, intro_] using k)
  | addr x l => cases h; exact tidy_one fun P h k => names_set h (by simpa [Anc.name, intro_] using k)
  | copy x y => cases h; exact tidy_one fun P h k => names_set h (h y)
  | derive x y => cases h; exact tidy_one fun P h k => names_set h (names_inexact (h y))
  | install x y => cases h; exact tidy_one fun P h k => names_set h (names_regions (h y))
  | read x i pl =>
    cases h
    refine tidy_one fun P h k => names_set h fun u hu => ?_
    rcases List.mem_cons.1 hu with rfl | hu
    · exact k _ (.head _)
    rcases List.mem_cons.1 hu with rfl | hu
    · exact k _ (.head _)
    exact names_at h (fun n hn => k n (.tail _ hn)) (fun _ _ => rfl) u hu
  | tied x i pl =>
    cases h
    refine tidy_one fun P h k => names_set h fun u hu => ?_
    rcases List.mem_cons.1 hu with rfl | hu
    · exact k _ (.head _)
    exact names_at h (fun n hn => k n (.tail _ hn)) (fun _ _ => rfl) u hu
  | flat x y pl =>
    cases h
    refine tidy_one fun P h k => names_set h fun u hu => ?_
    rcases List.mem_append.1 hu with hu | hu
    · exact names_inexact (h y) u hu
    exact names_at h k (fun _ _ => rfl) u hu
  | alloc x i r =>
    cases h
    refine tidy_one fun P h k => names_set h fun u hu => ?_
    rcases List.mem_cons.1 hu with rfl | hu
    · exact k _ (.head _)
    rcases List.mem_cons.1 hu with rfl | hu
    · exact k _ (.head _)
    exact names_regions (h r) u hu
  | free x => cases h; exact tidy_one fun P h k => names_kill h
  | invalidate pl =>
    cases h
    refine tidy_one fun P h k => ?_
    split
    · exact names_kill h
    · exact h
  | replace pl => cases h; exact tidy_one fun P h k => names_forget h

/-! ## The proof -/

theorem run_key {c s o} (h : Run c s o) : ∀ p b, o = .at_ p b → key p ∈ uses c := by
  induction h with
  | seq _ _ _ ih => exact fun p b e => inr _ (ih p b e)
  | seqOut _ _ ih => exact fun p b e => inl _ (ih p b e)
  | iteL _ ih => exact fun p b e => inl _ (ih p b e)
  | iteR _ ih => exact fun p b e => inr _ (ih p b e)
  | loopNext _ _ _ ih | loopCutNext _ _ _ ih | loopAt _ ih | blockAt _ ih => exact ih
  | @scope _ _ _ _ o _ _ _ _ _ ih =>
    intro p b e
    cases o <;> cases e
    exact ih p b rfl
  | @deferNorm _ _ _ _ _ o _ _ _ e _ ih | @deferBrk _ _ _ _ _ _ _ o _ _ _ _ e _ ih
  | @deferCut _ _ _ _ _ o _ _ _ e _ ih =>
    intro p b e'
    subst e'
    cases o <;> simp only [Out.late, Option.some.injEq, reduceCtorEq, Out.at_.injEq] at e
    obtain ⟨rfl, rfl⟩ := e
    have := ih _ _ rfl
    exact inl _ this
  | deferAt _ ih => exact fun p b e => inr _ (ih p b e)
  | useAt => intro p b e; cases e; exact .head _
  | _ => exact fun _ _ => nofun

theorem holds_upd {n x s s' v} {t : Anc} (h : Upd n x s s') (hn : t.name ≠ n) (k : holds s v t) :
    holds s' v t := by
  cases t <;> simp only [Anc.name] at hn <;> simp only [holds] at k ⊢
  · rw [h.at_ _ hn]; exact k
  · rw [h.at_ _ hn]; exact k
  · rw [h.stored _ hn]; exact k
  · rw [h.region _ hn]; exact k
  · rw [h.owns _ hn]; exact k

/-- A statement that gives `x` a value with anchors `t`, and may give the name `n` one. -/
theorem sat_upd {n x s s' a t} (h : Upd n x s s') (hs : Sat a s) (hn : Names a (· ≠ n))
    (k : ∀ u ∈ t, holds s' (s'.val x) u) : Sat (a.set x t) s' := by
  intro y
  rw [look_set]
  by_cases e : y = x
  · subst e
    split
    · exact ⟨nofun, .inr k⟩
    · rename_i hl
      have : ¬ y < a.length := fun h => hl ⟨rfl, h⟩
      rw [show a.look y = top by
        simp [A.look, List.getD_eq_getElem?_getD, List.getElem?_eq_none (Nat.le_of_not_lt this)]]
      exact ok_top _ _
  · rw [ite_eq_right fun h => e h.1, h.val y e]
    have := hs y
    unfold ok at this ⊢
    rw [h.dead]
    exact ⟨this.1, this.2.imp id fun g u hu => holds_upd h (hn y u hu) (g u hu)⟩

theorem sat_set {x s a v t} (hs : Sat a s) (k : ∀ u ∈ t, holds s v u) :
    Sat (a.set x t) { s with val := set s.val x v } := by
  intro y
  rw [look_set]
  by_cases e : y = x
  · subst e
    split
    · exact ⟨nofun, .inr fun u hu => by simpa [set, holds] using k u hu⟩
    · rename_i hl
      have : ¬ y < a.length := fun h => hl ⟨rfl, h⟩
      rw [show a.look y = top by
        simp [A.look, List.getD_eq_getElem?_getD, List.getElem?_eq_none (Nat.le_of_not_lt this)]]
      exact ok_top _ _
  · rw [ite_eq_right fun h => e h.1]
    have := hs y
    simpa [ok, holds, set, e] using this

/-- What the facts of a live value say holds. -/
theorem live {a s x} (h : Sat a s) (k : ¬ s.dead (s.val x).obj) :
    ∀ u ∈ (a.look x).anc, holds s (s.val x) u := (h x).2.resolve_left k

theorem root_exact {a s pl r} (h : Sat a s) (k : pl.alive s) (e : root a pl = some r) :
    Exact s r pl := by
  cases pl with
  | loc l p => cases e; rfl
  | ptr x p => exact live h k _ (root_ptr e)

theorem holds_inexact {s v off} {t : List Anc} (h : ∀ u ∈ t, holds s v u) :
    ∀ u ∈ inexact t, holds s { v with off := off } u := by
  intro u hu
  obtain ⟨h1, h2⟩ := List.mem_filter.1 hu
  have := h u h1
  cases u <;> first
    | exact this
    | simp at h2

theorem holds_killed {s o v} {t : Anc} (h : holds s v t) : holds (killed s o) v t := by
  cases t <;> exact h

theorem sat_kill {a s o g} (h : Sat a s)
    (k : ∀ v u, g u = true → holds s v u → v.obj = o ∨ s.dead v.obj) :
    Sat (kill a g) (killed s o) := by
  intro x
  rw [look_kill]
  have hx := h x
  have hd : ∀ o', s.dead o' → (killed s o).dead o' := fun _ => .inl
  have base : ok (killed s o) (s.val x) (a.look x) :=
    ⟨fun e => hd _ (hx.1 e), hx.2.imp (hd _) fun g u hu => holds_killed (g u hu)⟩
  unfold killF
  split
  · rename_i e
    obtain ⟨u, hu, hg⟩ := List.any_eq_true.1 e
    have : (killed s o).dead (s.val x).obj := by
      rcases hx.2 with hx | hx
      · exact hd _ hx
      · rcases k _ u hg (hx u hu) with e | e
        · exact .inr e
        · exact hd _ e
    exact ⟨fun _ => this, .inl this⟩
  · exact base

theorem sat_free {a s x} (h : Sat a s) (k : ¬ s.dead (s.val x).obj) :
    Sat (kill a fun t => freed t && t ∈ (a.look x).anc) (killed s (s.val x).obj) := by
  refine sat_kill h fun v u hu hv => .inl ?_
  simp only [Bool.and_eq_true, decide_eq_true_eq] at hu
  have hx := live h k u hu.2
  cases u with
  | obj n => exact hv.1.trans hx.1.symm
  | whole n => exact congrArg Val.obj (Eq.trans hv hx.symm)
  | stored n q => exact Eq.trans hv (Eq.symm hx)
  | region | owned => simp [freed] at hu

theorem sat_invalidate {a s s' pl} (h : Sat a s) (al : pl.alive s) (hv : s'.val = s.val)
    (ha : s'.at_ = s.at_) (hd : ∀ o, s.dead o → s'.dead o)
    (hk : ∀ n q, Exact s n pl → pl.path <+: q → s'.dead (s.stored n q) ∧
      (∀ o, s.region n q o ∨ s.owns n q o → s'.dead o))
    (hs : ∀ n q, s'.dead (s.stored n q) ∨ s'.stored n q = s.stored n q)
    (hr : ∀ n q o, s.region n q o → s'.dead o ∨ s'.region n q o)
    (ho : ∀ n q o, s.owns n q o → s'.dead o ∨ s'.owns n q o) :
    Sat (match root a pl with | some r => kill a (below r pl.path) | none => a) s' := by
  have base : ∀ x, ok s' (s.val x) (a.look x) := by
    intro x
    refine ⟨fun e => hd _ ((h x).1 e), ?_⟩
    rcases (h x).2 with e | g
    · exact .inl (hd _ e)
    · by_cases dd : s'.dead (s.val x).obj
      · exact .inl dd
      refine .inr fun u hu => ?_
      have := g u hu
      cases u with
      | obj n => simp only [holds, ha]; exact this
      | whole n => simp only [holds, ha]; exact this
      | stored n q =>
        simp only [holds] at this ⊢
        rcases hs n q with e | e
        · rw [← this] at e; exact absurd e dd
        · rw [e]; exact this
      | region n q => exact (hr n q _ this).resolve_left dd
      | owned n q => exact (ho n q _ this).resolve_left dd
  intro x
  rw [hv]
  split
  · rename_i r e
    have ex := root_exact h al e
    rw [look_kill]
    unfold killF
    split
    · rename_i hu
      obtain ⟨u, hu, hg⟩ := List.any_eq_true.1 hu
      have : s'.dead (s.val x).obj := by
        rcases (h x).2 with e | g
        · exact hd _ e
        · have := g u hu
          cases u <;> simp only [below, Bool.and_eq_true, beq_iff_eq, decide_eq_true_eq, reduceCtorEq,
            Bool.false_eq_true] at hg
          all_goals obtain ⟨rfl, hp⟩ := hg
          · simp only [holds] at this; rw [this]; exact (hk _ _ ex hp).1
          · exact (hk _ _ ex hp).2 _ (.inl this)
          · exact (hk _ _ ex hp).2 _ (.inr this)
      exact ⟨fun _ => this, .inl this⟩
    · exact base x
  · exact base x

/-- What the analysis takes to be unchanged is. -/
theorem not_hit {a s pl n q} (h : Sat a s) (hs : Src s) (al : pl.alive s)
    (e : touched a pl n q = false) : ¬ Hit s n q pl := by
  simp only [touched, Bool.or_eq_false_iff, Bool.not_eq_false'] at e
  obtain ⟨⟨e1, e2⟩, e3⟩ := e
  have hn := hs n e2
  obtain ⟨u, hu, ht⟩ := List.any_eq_true.1 e1
  cases pl with
  | loc l p =>
    intro ⟨h1, h2⟩
    have : n = .stor l := hn.symm.trans h1
    simp [root, isOwn, this] at e3
    exact e3 (h2 this)
  | ptr x p =>
    intro ⟨h1, h2⟩
    have hu' := hu
    simp only [base, inexact, List.mem_filter] at hu'
    have hx := live h al u hu'.1
    cases u <;> simp only [tells, Bool.not_eq_true', Bool.false_eq_true] at ht
    rename_i m
    have hm : n = m := hn.symm.trans (h1.trans (hx.2 ht))
    subst hm
    split at e3
    · rename_i r hr
      simp only [Bool.or_eq_false_iff] at e3
      have hr' : s.val x = s.at_ r := root_exact h al hr
      have : r = n := (hs r e3.1).symm.trans ((congrArg Val.src hr').symm.trans (h1.symm.trans hn))
      subst this
      have := h2 hr'
      simp [Place.path, this] at e3
    · simp only [decide_eq_false_iff_not] at e3
      exact e3 hu

theorem sat_replace {a s s' pl} (h : Sat a s) (hs : Src s) (al : pl.alive s) (hv : s'.val = s.val)
    (ha : s'.at_ = s.at_) (hd : s'.dead = s.dead)
    (h1 : ∀ n q, ¬ Hit s n q pl → s'.stored n q = s.stored n q ∧ s'.region n q = s.region n q)
    (h2 : ∀ n q l p, pl = .loc l p → ¬ Hit s n q pl → s'.owns n q = s.owns n q) :
    Sat (forget a (replaced a pl)) s' := by
  intro x
  rw [look_forget, hv]
  unfold forgetF ok
  rw [hd]
  split
  · rename_i e; exact ⟨fun _ => (h x).1 e, .inl ((h x).1 e)⟩
  refine ⟨nofun, (h x).2.imp id fun g u hu => ?_⟩
  obtain ⟨hu, hr⟩ := List.mem_filter.1 hu
  have := g u hu
  cases u with
  | obj n => simp only [holds, ha]; exact this
  | whole n => simp only [holds, ha]; exact this
  | stored n q =>
    simp only [holds, (h1 n q (not_hit h hs al (by simpa [replaced] using hr))).1]; exact this
  | region n q =>
    simp only [holds, (h1 n q (not_hit h hs al (by simpa [replaced] using hr))).2]; exact this
  | owned n q =>
    cases pl with
    | ptr => simp [replaced] at hr
    | loc l p =>
      simp only [holds, h2 n q l p rfl (not_hit h hs al (by simpa [replaced] using hr))]; exact this

theorem holds_at {a s s' pl f n x v} (h : Sat a s) (al : pl.alive s) (hu : Upd n x s s')
    (hn : Names a (· ≠ n)) (hl : ∀ m ∈ pl.stors, m ≠ n)
    (e : ∀ m p, (f m p).name = m) (k : ∀ m, Exact s m pl → holds s v (f m pl.path)) :
    ∀ u ∈ at' a pl f, holds s' v u := by
  intro u hu'
  have hm := names_at (P := (· ≠ n)) hn hl e u hu'
  unfold at' at hu'
  split at hu'
  · rename_i r hr
    rw [List.mem_singleton.1 hu'] at hm ⊢
    exact holds_upd hu hm (k r (root_exact h al hr))
  · cases hu'

theorem holds_regions {s : St} {v w : Val} {t : List Anc} (h : ∀ u ∈ t, holds s v u)
    (k : ∀ n p, s.owns n p v.obj ∨ s.region n p v.obj → s.region n p w.obj) :
    ∀ u ∈ regions t, holds s w u := by
  intro u hu
  simp only [regions, List.mem_filterMap] at hu
  obtain ⟨x, hx, e⟩ := hu
  have := h x hx
  split at e <;> simp only [Option.some.injEq, reduceCtorEq] at e <;> subst e
  · exact k _ _ (.inl this)
  · exact k _ _ (.inr this)

theorem holds_new {n x s s'} (h : Upd n x s s') (hs : isOwn n = false → (s'.val x).src = n) :
    holds s' (s'.val x) (.obj n) ∧ holds s' (s'.val x) (.whole n) :=
  ⟨⟨congrArg Val.obj h.new, hs⟩, h.new⟩

/-- What the result `r` of the analysis says of how a run ends. -/
def Good (r : Res) : Out → Prop
  | .norm t => SatO r.norm t
  | .brk n e t => ∃ b, (n, e, b) ∈ r.brk ∧ Sat b t
  | .cut _ => True
  | .at_ p d => p ∈ r.bad → d

theorem nodup_mem {l : List (Nat × Nat × A)} (h : (l.map (·.2.1)).Nodup) {n m e a b}
    (h1 : (n, e, a) ∈ l) (h2 : (m, e, b) ∈ l) : a = b := by
  induction l with
  | nil => cases h1
  | cons x l ih =>
    simp only [List.map_cons, List.nodup_cons, List.mem_map, not_exists, not_and] at h
    rcases List.mem_cons.1 h1 with k1 | k1 <;> rcases List.mem_cons.1 h2 with k2 | k2
    · cases k1; cases k2; rfl
    · subst k1; exact (h.1 _ k2 rfl).elim
    · subst k2; exact (h.1 _ k1 rfl).elim
    · exact ih h.2 k1 k2

theorem sound {fuel c s o} (h : Run c s o) : ∀ {a r}, Sat a s → Src s → Names a (· ∉ defs c) →
    Wf c → an fuel c a = some r → Good r o := by
  induction h with
  | stop => intros; trivial
  | skip => intro a r ha _ _ _ h; cases h; exact ⟨_, rfl, ha⟩
  | @seq c d s s' o hc hd ih1 ih2 =>
    intro a r ha hs hn hw h
    simp only [an] at h
    split at h
    · cases h
    rename_i r1 h1
    have hn1 : Names a (· ∉ defs c) := names_mono hn fun n k e => k (inl _ e)
    obtain ⟨b, hb, k⟩ := ih1 ha hs hn1 hw.1 h1
    rw [hb] at h
    dsimp only at h
    split at h
    · cases h
    rename_i r2 h2
    cases h
    have g := ih2 k ((frame hc).src hs) ((tidy h1).norm _ (names_mono hn fun n k e => k (inr _ e))
      (fun n hn => hw.2.2.1 n hn) b hb) hw.2.1 h2
    cases o with
    | norm t => exact g
    | brk n e t => obtain ⟨b, h1, h2⟩ := g; exact ⟨b, List.mem_append_right _ h1, h2⟩
    | cut t => trivial
    | at_ p q =>
      intro hp
      rcases List.mem_append.1 hp with hp | hp
      · exact absurd (run_key hd _ _ rfl) (hw.2.2.2 _ ((tidy h1).bad p hp))
      · exact g hp
  | @seqOut c d s o hc hno ih =>
    intro a r ha hs hn hw h
    simp only [an] at h
    split at h
    · cases h
    rename_i r1 h1
    have g := ih ha hs (names_mono hn fun n k e => k (inl _ e)) hw.1 h1
    split at h
    · cases h
      cases o with
      | norm t => exact absurd rfl (hno t)
      | brk | cut | at_ => exact g
    · split at h
      · cases h
      rename_i r2 h2
      cases h
      cases o with
      | norm t => exact absurd rfl (hno t)
      | brk n e t => obtain ⟨b, h1, h2⟩ := g; exact ⟨b, List.mem_append_left _ h1, h2⟩
      | cut => trivial
      | at_ p q =>
        intro hp
        rcases List.mem_append.1 hp with hp | hp
        · exact g hp
        · exact absurd ((tidy h2).bad p hp) (hw.2.2.2 _ (run_key hc _ _ rfl))
  | @iteL c d s o hc ih =>
    intro a r ha hs hn hw h
    simp only [an] at h
    split at h
    · rename_i r1 r2 h1 h2
      cases h
      have g := ih ha hs (names_mono hn fun n k e => k (inl _ e)) hw.1 h1
      cases o with
      | norm t => exact sat_joinO (.inl g)
      | brk n e t => obtain ⟨b, h1, h2⟩ := g; exact ⟨b, List.mem_append_left _ h1, h2⟩
      | cut => trivial
      | at_ p q =>
        intro hp
        rcases List.mem_append.1 hp with hp | hp
        · exact g hp
        · exact absurd ((tidy h2).bad p hp) (hw.2.2 _ (run_key hc _ _ rfl))
    · cases h
  | @iteR c d s o hd ih =>
    intro a r ha hs hn hw h
    simp only [an] at h
    split at h
    · rename_i r1 r2 h1 h2
      cases h
      have g := ih ha hs (names_mono hn fun n k e => k (inr _ e)) hw.2.1 h2
      cases o with
      | norm t => exact sat_joinO (.inr g)
      | brk n e t => obtain ⟨b, h1, h2⟩ := g; exact ⟨b, List.mem_append_right _ h1, h2⟩
      | cut => trivial
      | at_ p q =>
        intro hp
        rcases List.mem_append.1 hp with hp | hp
        · exact absurd (run_key hd _ _ rfl) (hw.2.2 _ ((tidy h1).bad p hp))
        · exact g hp
    · cases h
  | @loopNext b c s s' o hc _ ih1 ih2 =>
    intro a R ha hs hn hw h
    obtain ⟨I, r, h1, h2, h3, h4, h5, -⟩ := fix_spec h
    have g := ih1 (h2 _ ha) hs (h3 _ hn) hw h1
    exact ih2 (h4 _ (sat_joinO (.inl g))) ((frame hc).src hs) (h3 _ hn) hw h5
  | @loopCutNext c s s' o hc _ _ ih2 =>
    intro a R ha hs hn hw h
    obtain ⟨I, r, h1, h2, h3, h4, h5, -⟩ := fix_spec h
    exact ih2 (h4 _ (sat_joinO (.inr ⟨_, rfl, sat_weaken (h2 _ ha) (h3 _ hn) (frame hc)⟩)))
      ((frame hc).src hs) (h3 _ hn) hw h5
  | @loopCutEnd c s s' hc _ =>
    intro a R ha hs hn hw h
    obtain ⟨I, r, h1, h2, h3, h4, h5, rfl⟩ := fix_spec h
    exact sat_joinO (.inr ⟨_, rfl, sat_weaken (h2 _ ha) (h3 _ hn) (frame hc)⟩)
  | loopEnd _ ih =>
    intro a R ha hs hn hw h
    obtain ⟨I, r, h1, h2, h3, h4, h5, rfl⟩ := fix_spec h
    obtain ⟨b, k1, k2⟩ := ih (h2 _ ha) hs (h3 _ hn) hw h1
    exact sat_joinO (.inl (sat_ends k1 k2))
  | loopOut _ ih =>
    intro a R ha hs hn hw h
    obtain ⟨I, r, h1, h2, h3, h4, h5, rfl⟩ := fix_spec h
    obtain ⟨b, k1, k2⟩ := ih (h2 _ ha) hs (h3 _ hn) hw h1
    exact ⟨b, mem_outer.2 k1, k2⟩
  | loopCut | blockCut => intros; trivial
  | loopAt _ ih =>
    intro a R ha hs hn hw h
    obtain ⟨I, r, h1, h2, h3, h4, h5, rfl⟩ := fix_spec h
    have g := ih (h2 _ ha) hs (h3 _ hn) hw h1
    exact g
  | block _ ih =>
    intro a R ha hs hn hw h
    simp only [an] at h
    split at h
    · cases h
    rename_i r h1
    cases h
    exact sat_joinO (.inl (sat_joinO (.inl (ih ha hs hn hw h1))))
  | blockCutEnd hc _ =>
    intro a R ha hs hn hw h
    simp only [an] at h
    split at h
    · cases h
    rename_i r h1
    cases h
    exact sat_joinO (.inl (sat_joinO (.inr ⟨_, rfl, sat_weaken ha hn (frame hc)⟩)))
  | blockEnd _ ih =>
    intro a R ha hs hn hw h
    simp only [an] at h
    split at h
    · cases h
    rename_i r h1
    cases h
    obtain ⟨b, k1, k2⟩ := ih ha hs hn hw h1
    exact sat_joinO (.inr (sat_ends k1 k2))
  | blockOut _ ih =>
    intro a R ha hs hn hw h
    simp only [an] at h
    split at h
    · cases h
    rename_i r h1
    cases h
    obtain ⟨b, k1, k2⟩ := ih ha hs hn hw h1
    exact ⟨b, mem_outer.2 k1, k2⟩
  | blockAt _ ih =>
    intro a R ha hs hn hw h
    simp only [an] at h
    split at h
    · cases h
    rename_i r h1
    cases h
    have g := ih ha hs hn hw h1
    exact g
  | brk => intro a R ha hs hn hw h; cases h; exact ⟨a, .head _, ha⟩
  | @scope l c s s₁ o hv hd hm hsrc hc ih =>
    intro a R ha hs hn hw h
    simp only [an] at h
    split at h
    · cases h
    rename_i r h1
    cases h
    have ha₁ : Sat a s₁ := by
      intro x
      have := ha x
      unfold ok at this ⊢
      rw [hv, hd]
      refine ⟨this.1, this.2.imp id fun g u hu => ?_⟩
      have hne : u.name ≠ .stor l := fun e => hn x u hu (by rw [e]; exact .head _)
      have := g u hu
      obtain ⟨m1, m2, m3, m4⟩ := hm _ hne
      cases u <;> simp only [Anc.name] at m1 m2 m3 m4 <;> simp only [holds, m1, m2, m3, m4] at this ⊢ <;>
        exact this
    have hs₁ : Src s₁ := fun n hn => by
      by_cases e : n = .stor l
      · subst e; exact hsrc
      · rw [(hm n e).1]; exact hs n hn
    have g := ih ha₁ hs₁ (names_mono hn fun n k e => k (.tail _ e)) hw.1 h1
    have fr := frame hc
    have kill : ∀ t b, Frame c s₁ t → Sat b t →
        Sat (kill b (· == .obj (.stor l))) (killed t (s₁.at_ (.stor l)).obj) := by
      intro t b ft hb
      refine sat_kill hb fun v u hu hv => .inl ?_
      simp only [beq_iff_eq] at hu
      subst hu
      rw [← ft.at_ _ hw.2]; exact hv.1
    cases o with
    | norm t => obtain ⟨b, hb, k⟩ := g; exact ⟨_, by simp only [hb]; rfl, kill t b fr k⟩
    | brk n e t =>
      obtain ⟨b, hb, k⟩ := g
      exact ⟨_, List.mem_map.2 ⟨_, hb, rfl⟩, kill t b fr k⟩
    | cut => trivial
    | at_ p q => exact g
  | @deferNorm how d c s s' o o' hc hd e ih1 ih2 =>
    intro a R ha hs hn hw h
    simp only [an] at h
    split at h
    · cases h
    rename_i r1 h1
    have hn1 : Names a (· ∉ defs c) := names_mono hn fun n k e => k (inr _ e)
    obtain ⟨b, hb, k⟩ := ih1 ha hs hn1 hw.2.1 h1
    split at h
    · cases h
    rename_i t ht
    rw [hb] at h
    dsimp only at h
    split at h
    · cases h
    rename_i u hu
    cases h
    have g := ih2 k ((frame hc).src hs) ((tidy h1).norm _ (names_mono hn fun n k e => k (inl _ e))
      (fun n hn => hw.2.2.1 n hn) b hb) hw.1 hu
    cases o <;> simp only [Out.late, Option.some.injEq, reduceCtorEq] at e <;> subst e
    · exact g
    · intro hp
      simp only [List.mem_append, List.mem_map] at hp
      rcases hp with (hp | ⟨q, hq, e⟩) | hp
      · have hk := (tidy h1).bad _ hp
        exact absurd (run_key hd _ _ rfl) (hw.2.2.2.1 _ hk)
      · cases e; exact g hq
      · obtain ⟨_, _, _, _, _, _, _, _, _, e⟩ := (exits_spec ht).2.2.2.1 _ hp
        cases e
  | @deferBrk how d c s n e' s' o o' hc hy hd e ih1 ih2 =>
    intro a R ha hs hn hw h
    simp only [an] at h
    split at h
    · cases h
    rename_i r1 h1
    have hn1 : Names a (· ∉ defs c) := names_mono hn fun n k e => k (inr _ e)
    obtain ⟨b, hb, k⟩ := ih1 ha hs hn1 hw.2.1 h1
    have hnb : Names b (· ∉ defs d) := (tidy h1).brk _ (names_mono hn fun n k e => k (inl _ e))
      (fun n hn => hw.2.2.1 n hn) _ hb
    have hs' := (frame hc).src hs
    split at h
    · cases h
    rename_i t ht
    obtain ⟨-, e2, -, e4, -⟩ := exits_spec ht
    have hR : R.brk = t.brk ∧ ∀ q, .late (.jump e') q ∈ R.bad → .late (.jump e') q ∈ t.bad ∨
        .late (.jump e') q ∈ r1.bad := by
      split at h
      · cases h; exact ⟨rfl, fun q hq => (List.mem_append.1 hq).symm⟩
      · split at h
        · cases h
        cases h
        refine ⟨rfl, fun q hq => ?_⟩
        simp only [List.mem_append, List.mem_map] at hq
        rcases hq with (hq | ⟨_, _, e⟩) | hq
        · exact .inr hq
        · cases e
        · exact .inl hq
    have hex := e2 _ _ _ hb
    cases o <;> simp only [Out.late, Option.some.injEq, reduceCtorEq] at e <;> subst e
    · rename_i t'
      show ∃ b, _ ∈ R.brk ∧ _
      rw [hR.1]
      split at hex
      · rename_i hw'; exact absurd hw' hy
      · exact ⟨_, hex, sat_weaken k hnb (frame hd)⟩
      · obtain ⟨u, hu, hu'⟩ := hex
        obtain ⟨b', hb', k'⟩ := ih2 k hs' hnb hw.1 hu
        exact ⟨b', hu' b' hb', k'⟩
    · intro hp
      rcases hR.2 _ hp with hp | hp
      · obtain ⟨n', e₁, a', u, q, m1, m2, m3, m4, e⟩ := e4 _ hp
        cases e
        have : a' = b := nodup_mem ((tidy h1).jumps.nodup hw.2.2.2.2) m1 hb
        subst this
        exact ih2 k hs' hnb hw.1 m3 m4
      · have hk := (tidy h1).bad _ hp
        exact absurd (run_key hd _ _ rfl) (hw.2.2.2.1 _ hk)
  | @deferSkip how d c s n e' s' hc hy ih1 =>
    intro a R ha hs hn hw h
    simp only [an] at h
    split at h
    · cases h
    rename_i r1 h1
    have hn1 : Names a (· ∉ defs c) := names_mono hn fun n k e => k (inr _ e)
    obtain ⟨b, hb, k⟩ := ih1 ha hs hn1 hw.2.1 h1
    have hnb : Names b (· ∉ defs d) := (tidy h1).brk _ (names_mono hn fun n k e => k (inl _ e))
      (fun n hn => hw.2.2.1 n hn) _ hb
    split at h
    · cases h
    rename_i t ht
    have hex := (exits_spec ht).2.1 _ _ _ hb
    have hR : R.brk = t.brk := by
      split at h
      · cases h; rfl
      · split at h <;> cases h
        rfl
    show ∃ b, _ ∈ R.brk ∧ _
    rw [hR]
    split at hex
    · exact ⟨_, hex, k⟩
    · exact ⟨_, hex, sat_weaken k hnb (Frame.refl d _)⟩
    · rename_i hw'; exact absurd hw' hy
  | @deferCut how d c s s' o o' hc hd e _ _ =>
    intro a R ha hs hn hw h
    simp only [an] at h
    split at h
    · cases h
    rename_i r1 h1
    split at h
    · cases h
    rename_i t ht
    cases o <;> simp only [Out.late, Option.some.injEq, reduceCtorEq] at e <;> subst e
    · trivial
    · intro hp
      have hr : ∀ q, .late .cut q ∈ r1.bad → key q ∈ uses d → False := fun q hq hk =>
        hw.2.2.2.1 _ ((tidy h1).bad _ hq) hk
      have ht' : ∀ q, .late .cut q ∉ t.bad := fun q hq => by
        obtain ⟨_, _, _, _, _, _, _, _, _, e⟩ := (exits_spec ht).2.2.2.1 _ hq
        cases e
      have hk := run_key hd _ _ rfl
      split at h
      · cases h
        rcases List.mem_append.1 hp with hp | hp
        · exact (hr _ hp hk).elim
        · exact absurd hp (ht' _)
      · split at h <;> cases h
        simp only [List.mem_append, List.mem_map] at hp
        rcases hp with (hp | ⟨_, _, e⟩) | hp
        · exact (hr _ hp hk).elim
        · cases e
        · exact absurd hp (ht' _)
  | @deferAt how d c s p q hc ih =>
    intro a R ha hs hn hw h
    simp only [an] at h
    split at h
    · cases h
    rename_i r1 h1
    have g := ih ha hs (names_mono hn fun n k e => k (inr _ e)) hw.2.1 h1
    have hk := run_key hc _ _ rfl
    split at h
    · cases h
    rename_i t ht
    have ht' : p ∉ t.bad := fun hp => by
      obtain ⟨_, _, _, u, q, _, _, h3, h4, e⟩ := (exits_spec ht).2.2.2.1 _ hp
      subst e
      exact hw.2.2.2.1 _ hk ((tidy h3).bad q h4)
    intro hp
    split at h
    · cases h
      rcases List.mem_append.1 hp with hp | hp
      · exact g hp
      · exact absurd hp ht'
    · split at h
      · cases h
      rename_i u hu
      cases h
      simp only [List.mem_append, List.mem_map] at hp
      rcases hp with (hp | ⟨q, hq, e⟩) | hp
      · exact g hp
      · subst e; exact absurd ((tidy hu).bad q hq) (hw.2.2.2.1 _ hk)
      · exact absurd hp ht'
  | @useAt k x s =>
    intro a R ha hs hn hw h
    cases h
    intro hp
    dsimp only at hp
    split at hp
    · rename_i hd; exact (ha x).1 hd
    · cases hp
  | use _ => intro a R ha hs hn hw h; cases h; exact ⟨a, rfl, ha⟩
  | fresh hu hs' =>
    intro a R ha hs hn hw h
    cases h
    have := holds_new hu fun _ => hs'
    refine ⟨_, rfl, sat_upd hu ha (names_mono hn fun n k e => k (by simp [defs, e])) ?_⟩
    simpa using this
  | copy al => intro a R ha hs hn hw h; cases h; exact ⟨_, rfl, sat_set ha (live ha al)⟩
  | derive al =>
    intro a R ha hs hn hw h; cases h
    exact ⟨_, rfl, sat_set ha (holds_inexact (live ha al))⟩
  | @addr x l _ =>
    intro a R ha hs hn hw h; cases h
    refine ⟨_, rfl, sat_set ha ?_⟩
    have := hs (.stor l) rfl
    simp only [List.mem_cons, List.not_mem_nil, or_false, forall_eq_or_imp, forall_eq]
    exact ⟨⟨rfl, fun _ => this⟩, rfl⟩
  | name al hu e =>
    intro a R ha hs hn hw h
    cases h
    have := holds_new hu nofun
    refine ⟨_, rfl, sat_upd hu ha (names_mono hn fun n k e => k (by simp [defs, e])) ?_⟩
    simpa using this
  | @read x i pl s s' al hu hs' hx =>
    intro a R ha hs hn hw h
    cases h
    have hn' : Names a (· ≠ .site i) := names_mono hn fun n k e => k (by simp [defs, e])
    have := holds_new hu fun _ => hs'
    refine ⟨_, rfl, sat_upd hu ha hn' ?_⟩
    simp only [List.mem_cons, forall_eq_or_imp]
    exact ⟨this.1, this.2, holds_at ha al hu hn' (by cases pl <;> simp [Place.stors]) (fun _ _ => rfl) hx⟩
  | @tied x i pl s s' al hu hs' hx =>
    intro a R ha hs hn hw h
    cases h
    have hn' : Names a (· ≠ .site i) := names_mono hn fun n k e => k (by simp [defs, e])
    have := holds_new hu fun _ => hs'
    refine ⟨_, rfl, sat_upd hu ha hn' ?_⟩
    simp only [List.mem_cons, forall_eq_or_imp]
    exact ⟨this.1, holds_at ha al hu hn' (by cases pl <;> simp [Place.stors]) (fun _ _ => rfl) hx⟩
  | @flat x y pl s off al1 al2 hx =>
    intro a R ha hs hn hw h
    cases h
    refine ⟨_, rfl, sat_set ha fun u hu => ?_⟩
    rcases List.mem_append.1 hu with hu | hu
    · exact holds_inexact (live ha al1) u hu
    · unfold at' at hu
      split at hu
      · rename_i r hr
        rw [List.mem_singleton.1 hu]
        exact hx r (root_exact ha al2 hr)
      · cases hu
  | install al hx =>
    intro a R ha hs hn hw h
    cases h
    exact ⟨_, rfl, sat_set ha (holds_regions (live ha al) hx)⟩
  | @alloc x i r s s' al hu hs' hx =>
    intro a R ha hs hn hw h
    cases h
    have hn' : Names a (· ≠ .site i) := names_mono hn fun n k e => k (by simp [defs, e])
    have := holds_new hu fun _ => hs'
    refine ⟨_, rfl, sat_upd hu ha hn' ?_⟩
    simp only [List.mem_cons, forall_eq_or_imp]
    refine ⟨this.1, this.2, fun u hu' => ?_⟩
    have hnu := names_regions (P := (· ≠ .site i)) (hn' r) u hu'
    simp only [regions, List.mem_filterMap] at hu'
    obtain ⟨w, hw', e⟩ := hu'
    have hl := live ha al w hw'
    split at e <;> simp only [Option.some.injEq, reduceCtorEq] at e <;> subst e
    · exact holds_upd hu hnu (hx _ _ (.inl hl))
    · exact holds_upd hu hnu (hx _ _ (.inr hl))
  | free al => intro a R ha hs hn hw h; cases h; exact ⟨_, rfl, sat_free ha al⟩
  | invalidate al h1 h2 h3 h4 h5 h6 h7 =>
    intro a R ha hs hn hw h
    cases h
    exact ⟨_, rfl, sat_invalidate ha al h1 h2 h3 h4 h5 h6 h7⟩
  | replace al h1 h2 h3 h4 h5 =>
    intro a R ha hs hn hw h
    cases h
    exact ⟨_, rfl, sat_replace ha hs al h1 h2 h3 h4 h5⟩

/-- The state at the start of a function with `n` tracked locals, of which nothing is known. -/
def start (n : Nat) : A := List.replicate n top

/-- **Each use that the compiler reports is of a dead value, in every run that reaches it.** -/
theorem reported_is_dead {fuel n c r p s} {dead : Prop} (hw : Wf c) (h : an fuel c (start n) = some r)
    (hp : p ∈ r.bad) (hs : Src s) (hr : Run c s (.at_ p dead)) : dead := by
  have hl : ∀ x, (start n).look x = top := by
    intro x
    unfold A.look start
    rw [List.getD_eq_getElem?_getD, List.getElem?_replicate]
    split <;> rfl
  exact sound hr (fun x => by rw [hl]; exact ok_top _ _) hs (fun x t ht => by rw [hl] at ht; cases ht) hw h hp

/-! Two programs: the first is reported, and the second, where a handler's clause may leave the
body before the `free`, is not. The third replaces a list between a pointer into it and a call
that frees the new one. -/

/-- `x := make(…); free(x); use(x)` -/
def freed_then_used : Cmd := .seq (.fresh 0 0) (.seq (.free 0) (.use 0 0))
/-- `x := make(…); with h { free(x) }; use(x)` -/
def maybe_left (cut : Bool) : Cmd := .seq (.fresh 0 0) (.seq (.block cut (.free 0)) (.use 0 0))
/-- `l := …; x := l.items; [l.items = …;] l.deinit(); use(x)` -/
def list_freed (mid : Cmd) : Cmd :=
  .scope 0 (.seq (.read 0 0 (.loc 0 [0])) (.seq mid (.seq (.invalidate (.loc 0 [])) (.use 0 0))))
/-- `defer use(x); if … { free(x); return }`: reported on that exit alone. -/
def deferred : Cmd :=
  .seq (.fresh 0 0) (.defer_ (fun _ => .yes) (.use 0 0) (.ite (.seq (.free 0) (.brk 0 7)) .skip))

def reports (c : Cmd) : Option (List Pt) := (an 9 c (start 2)).map (·.bad)

example : reports freed_then_used = some [.here 0] := by decide
example : reports (maybe_left false) = some [.here 0] := by decide
example : reports (maybe_left true) = some [] := by decide
example : reports (list_freed .skip) = some [.here 0] := by decide
example : reports (list_freed (.replace (.loc 0 [0]))) = some [] := by decide
example : reports deferred = some [.late (.jump 7) (.here 0)] := by decide

/-- info: 'GammaCore.Dead.reported_is_dead' depends on axioms: [propext, Classical.choice, Quot.sound] -/
#guard_msgs in
#print axioms reported_is_dead

end GammaCore.Dead
