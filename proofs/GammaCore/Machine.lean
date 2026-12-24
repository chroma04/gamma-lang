import GammaCore.Syntax

/-!
# The machine

An abstract machine that runs a core program in small steps, as a Safe build does. It has
three ways to stop:

* `done`: the program finished;
* `trap`: a check failed that Gamma defines to trap (§18.5);
* `stuck`: the program did something that has **no** defined meaning and that no check
  catches: it used a captured local whose scope has ended, performed an effect without a
  handler, left a `with` or a label that is not there, or used a value as something it is not.

`Soundness.lean` proves that a well-typed program is never stuck.
-/

namespace GammaCore

/-- A cell of the store, by its place in it; a cell is never used again. -/
abbrev Id := Nat
/-- An installed handler, by its place in the table of handlers. -/
abbrev Mark := Nat

/-- Where a function literal was written: the handlers that its effects had there, and the
number that the next call would have got. -/
structure Written where
  ev : Eff → Option Mark
  before : Nat

/-- The call that running code belongs to. Nothing depends on it: it is what `Handlers.lean` is
about. -/
structure Call where
  /-- Calls are numbered in the order they begin; 0 is the program. -/
  id : Nat
  /-- The effects of the function's type, and the handlers of its caller. -/
  es : List Eff
  ev : Eff → Option Mark
  /-- For a second-class function. -/
  written : Option Written

/-- What running code reaches besides its expression: its locals, by reference; the
handler of each effect; and, in a clause, the handler the clause belongs to. -/
structure Ctx where
  env : Name → Option Id
  ev : Eff → Option Mark
  cur : Option Mark
  /-- The labels it may leave, by the marks of their `label`s. -/
  lbl : Name → Option Mark
  call : Call

inductive Val
  | unit
  | bool (b : Bool)
  | int (n : Int)
  | ptr (id : Id)
  | fnptr (f : Nat)
  /-- A second-class function: its code, the context where it was written, and the number that
  the next call would have got there. -/
  | clo (p : Name) (a : Ty) (es : List Eff) (body : Exp) (ctx : Ctx) (before : Nat)
  | cont (k : Nat)

/-- An exit in progress. -/
inductive Act
  /-- To the end of the `with` of `m`, giving it `v`. -/
  | exit (m : Mark) (v : Val)
  /-- Out of a clause of `m`, then into continuation `k` with `v` (§14.3). -/
  | resume (m : Mark) (k : Nat) (v : Val)
  /-- To the base of a fiber being cancelled (§14.5). -/
  | base

inductive Frame
  /-- `{ x: t = □; body }` -/
  | letF (x : Name) (t : Ty) (body : Exp) (ctx : Ctx)
  /-- The end of the scope of a local. -/
  | scopeF (id : Id)
  /-- A registered `defer`, the `n`th of the program. -/
  | deferF (n : Nat) (d : Exp) (ctx : Ctx)
  /-- Gives `v` once a deferred expression, that of `defer` number `n`, has run. -/
  | retF (n : Nat) (v : Val)
  /-- The end of the `with` (or `label`) of `m`. -/
  | withF (m : Mark)
  /-- `while □ body` -/
  | testF (c body : Exp) (ctx : Ctx)
  /-- The end of the body of a loop, which goes on with its condition. -/
  | againF (c body : Exp) (ctx : Ctx)
  /-- Goes on with an exit once a deferred expression has run: that of `defer` number `n`, or
  those of a fiber that is being cancelled. -/
  | unwF (n : Option Nat) (a : Act)
  /-- The base of a fiber of `m` that is being cancelled. -/
  | baseF (m : Mark)

abbrev Stack := List Frame

/-- `val` is `none` once the object's lifetime has ended. -/
structure Cell where
  tag : Ty
  heap : Bool
  val : Option Val

/-- A handler; a `label` is in the table too, as one of no effect. -/
structure Handler where
  eff : Option Eff
  p : Name
  k : Name
  clause : Op → Exp
  ctx : Ctx

/-- A suspended fiber of the `with` of `m`; `seg` is `none` once it is consumed. -/
structure Cont where
  m : Mark
  seg : Option Stack

inductive Mode
  | eval (ctx : Ctx) (e : Exp)
  | ret (v : Val)
  | unw (a : Act)

structure State where
  mode : Mode
  stk : Stack
  store : List Cell
  hs : List Handler
  ks : List Cont
  /-- How many `defer`s have been registered, and the numbers of those whose expressions have
  run to their end. Nothing depends on them: they are what `Cleanup.lean` is about. -/
  defers : Nat := 0
  ran : List Nat := []

inductive Res
  | next (s : State)
  | done (v : Val)
  | trap (why : String)
  | stuck (why : String)

/-- The value of local `x`; `none` if there is no such local or its lifetime has ended. -/
def read (st : List Cell) (c : Ctx) (x : Name) : Option Val :=
  match c.env x with
  | none => none
  | some id => match st[id]? with
    | none => none
    | some cell => cell.val

/-- Ends the lifetime of an object. -/
def kill (st : List Cell) (id : Id) : List Cell :=
  match st[id]? with
  | none => st
  | some c => st.set id { c with val := none }

/-- Splits a stack above the `with` of `m`. -/
def split (m : Mark) : Stack → Option (Stack × Stack)
  | [] => none
  | .withF n :: k => if n = m then some ([], .withF n :: k) else
      (split m k).map fun (a, b) => (.withF n :: a, b)
  | f :: k => (split m k).map fun (a, b) => (f :: a, b)

/-- Whether a fiber of `m` is being cancelled in the frames `k`. -/
def discarding (m : Mark) (k : Stack) : Bool :=
  k.any fun | .baseF n => n == m | _ => false

def Frame.isBase : Frame → Bool
  | .baseF _ => true
  | _ => false

/-- Whether a cancellation that waits in `k` for a deferred expression has its base below `k`. -/
def dangling : Stack → Bool
  | [] => false
  | .unwF _ .base :: k => !k.any Frame.isBase || dangling k
  | _ :: k => dangling k

/-- The latest suspended fiber of `m`, with its frames. -/
def newest (m : Mark) (ks : List Cont) : Option (Nat × Stack) :=
  go ks 0
where
  go : List Cont → Nat → Option (Nat × Stack)
    | [], _ => none
    | c :: r, i => match go r (i + 1) with
      | some x => some x
      | none => if c.m = m then c.seg.map fun s => (i, s) else none

def consume (ks : List Cont) (k : Nat) : List Cont :=
  match ks[k]? with
  | none => ks
  | some c => ks.set k { c with seg := none }

/-- Continues in `e` with a new local for each of `bs`, the last one innermost. -/
def enter (s : State) (c : Ctx) (x : Name) (t : Ty) (v : Val) (e : Exp) : State :=
  { s with
    mode := .eval { c with env := upd c.env x s.store.length } e
    stk := .scopeF s.store.length :: s.stk
    store := s.store ++ [⟨t, false, some v⟩] }

/-- The number of the next call. (Each call makes a cell for its parameter, so none gets the
number of another.) -/
def State.nextCall (s : State) : Nat := s.store.length + 1

section
variable (S : Sigs) (F : List FnDef)

/-- Performs `op` of `e` with argument `v` (§12.7). -/
def performOp (s : State) (c : Ctx) (e : Eff) (op : Op) (v : Val) : Res :=
  match c.ev e with
  | none => .stuck "no handler"
  | some m => match s.hs[m]? with
    | none => .stuck "no handler"
    | some h => match (S e op).kind with
      | .ctl => match split m s.stk with
        | none => .stuck "the `with` of the handler has ended"
        | some (seg, k) =>
          if discarding m seg then .trap "a `ctl` operation while a fiber is discarded" else
          if dangling seg then .trap "a cancellation suspended" else
          let s1 := enter { s with stk := k, ks := s.ks ++ [⟨m, some seg⟩] }
            { h.ctx with cur := some m } h.p (S e op).arg v (h.clause op)
          .next (enter s1 { h.ctx with cur := some m, env := upd h.ctx.env h.p s.store.length }
            h.k (.cont (S e op).res) (.cont s.ks.length) (h.clause op))
      | _ => .next (enter s { h.ctx with cur := some m } h.p (S e op).arg v (h.clause op))

def evalStep (s : State) (c : Ctx) : Exp → Res
  | .unit => .next { s with mode := .ret .unit }
  | .bool b => .next { s with mode := .ret (.bool b) }
  | .int n => .next { s with mode := .ret (.int n) }
  | .var x => match read s.store c x with
    | some v => .next { s with mode := .ret v }
    | none => .stuck "a dead local"
  | .add x y => match read s.store c x, read s.store c y with
    | some (.int a), some (.int b) => .next { s with mode := .ret (.int (a + b)) }
    | _, _ => .stuck "add"
  | .lt x y => match read s.store c x, read s.store c y with
    | some (.int a), some (.int b) => .next { s with mode := .ret (.bool (a < b)) }
    | _, _ => .stuck "lt"
  | .fnref f => .next { s with mode := .ret (.fnptr f) }
  | .widen x _ => match read s.store c x with
    | some v => .next { s with mode := .ret v }
    | none => .stuck "a dead local"
  | .lam p a es body => .next { s with mode := .ret (.clo p a es body c s.nextCall) }
  | .letE x t e body => .next { s with mode := .eval c e, stk := .letF x t body c :: s.stk }
  | .assign x y => match c.env x, read s.store c x, read s.store c y with
    | some id, some _, some v => match s.store[id]? with
      | some cell => .next { s with mode := .ret .unit, store := s.store.set id { cell with val := some v } }
      | none => .stuck "a dead local"
    | _, _, _ => .stuck "a dead local"
  | .ite x a b => match read s.store c x with
    | some (.bool t) => .next { s with mode := .eval c (if t then a else b) }
    | _ => .stuck "if"
  | .addr x => match c.env x with
    | some id => .next { s with mode := .ret (.ptr id) }
    | none => .stuck "no such local"
  | .cast x _ => match read s.store c x with
    | some v => .next { s with mode := .ret v }
    | none => .stuck "a dead local"
  | .load t x => match read s.store c x with
    | some (.ptr id) => match s.store[id]? with
      | some ⟨tag, _, some v⟩ => if tag = t then .next { s with mode := .ret v } else .trap "another type"
      | _ => .trap "dangling pointer"
    | _ => .stuck "load"
  | .store t x y => match read s.store c x, read s.store c y with
    | some (.ptr id), some v => match s.store[id]? with
      | some ⟨tag, heap, some _⟩ =>
        if tag = t then .next { s with mode := .ret .unit, store := s.store.set id ⟨tag, heap, some v⟩ }
        else .trap "another type"
      | _ => .trap "dangling pointer"
    | _, _ => .stuck "store"
  | .new t x => match read s.store c x with
    | some v => .next { s with mode := .ret (.ptr s.store.length), store := s.store ++ [⟨t, true, some v⟩] }
    | none => .stuck "a dead local"
  | .free x => match read s.store c x with
    | some (.ptr id) => match s.store[id]? with
      | some ⟨_, true, some _⟩ => .next { s with mode := .ret .unit, store := kill s.store id }
      | _ => .trap "not a live allocation"
    | _ => .stuck "free"
  | .callP f x => match read s.store c f, read s.store c x with
    | some (.fnptr n), some v => match F[n]? with
      | some d => .next (-- A function sees the handlers of the effects that it declares, and no others (§12.7).
        enter s ⟨fun _ => none, fun e => if e ∈ d.es then c.ev e else none, none, fun _ => none,
            ⟨s.nextCall, d.es, c.ev, none⟩⟩
          d.param d.arg v d.body)
      | none => .stuck "no such function"
    | _, _ => .stuck "call"
  | .callC f x => match read s.store c f, read s.store c x with
    | some (.clo p a es body d w), some v =>
      -- The effects of the function's type are handled where it is called, its others
      -- where it was written (§11.6).
      .next (enter s ⟨d.env, fun e => if e ∈ es then c.ev e else d.ev e, none, fun _ => none,
        ⟨s.nextCall, es, c.ev, some ⟨d.ev, w⟩⟩⟩ p a v body)
    | _, _ => .stuck "call"
  | .perform e op x => match read s.store c x with
    | some v => performOp S s c e op v
    | none => .stuck "a dead local"
  | .handle e _ p k clause body =>
    .next { s with
      mode := .eval { c with ev := upd c.ev e s.hs.length } body
      stk := .withF s.hs.length :: s.stk
      hs := s.hs ++ [⟨some e, p, k, clause, c⟩] }
  | .loop b body => .next { s with mode := .eval c b, stk := .testF b body c :: s.stk }
  | .label l _ body =>
    .next { s with
      mode := .eval { c with lbl := upd c.lbl l s.hs.length } body
      stk := .withF s.hs.length :: s.stk
      hs := s.hs ++ [⟨none, "", "", fun _ => .trap, c⟩] }
  | .leave l x => match c.lbl l, read s.store c x with
    | some m, some v => .next { s with mode := .unw (.exit m v) }
    | _, _ => .stuck "leave"
  | .defer d body => .next { s with mode := .eval c body, stk := .deferF s.defers d c :: s.stk, defers := s.defers + 1 }
  | .brk x => match c.cur, read s.store c x with
    | some m, some v => .next { s with mode := .unw (.exit m v) }
    | _, _ => .stuck "break"
  | .resume k x => match c.cur, read s.store c k, read s.store c x with
    | some m, some (.cont k), some v => .next { s with mode := .unw (.resume m k v) }
    | _, _, _ => .stuck "resume"
  | .cancel k => match c.cur, read s.store c k with
    | some m, some (.cont k) => match s.ks[k]? with
      | some ⟨m', some seg⟩ =>
        if m' = m then
          .next { s with mode := .unw .base, stk := seg ++ .baseF m :: s.stk, ks := consume s.ks k }
        else .trap "a continuation of another `with`"
      | some ⟨_, none⟩ => .trap "a continuation consumed twice"
      | none => .stuck "cancel"
    | _, _ => .stuck "cancel"
  | .trap => .trap "trap"

/-- Gives `v` to the top frame. -/
def retStep (s : State) (v : Val) : Res :=
  match s.stk with
  | [] => .done v
  | .letF x t body c :: k => .next (enter { s with stk := k } c x t v body)
  | .scopeF id :: k => .next { s with mode := .ret v, stk := k, store := kill s.store id }
  | .deferF n d c :: k => .next { s with mode := .eval c d, stk := .retF n v :: k }
  | .retF n w :: k => .next { s with mode := .ret w, stk := k, ran := n :: s.ran }
  | .withF m :: k => match newest m s.ks with
    | some _ => .trap "`with` completed while fibers are suspended"
    | none => .next { s with mode := .ret v, stk := k }
  | .testF b body c :: k => match v with
    | .bool true => .next { s with mode := .eval c body, stk := .againF b body c :: k }
    | .bool false => .next { s with mode := .ret .unit, stk := k }
    | _ => .stuck "while"
  | .againF b body c :: k => .next { s with mode := .eval c (.loop b body), stk := k }
  | .unwF n a :: k => .next { s with mode := .unw a, stk := k, ran := n.toList ++ s.ran }
  | .baseF _ :: k => .next { s with mode := .ret .unit, stk := k }

/-- An exit passes the `with` of `n`: the fibers still suspended under it are cancelled,
the latest first (§14.4). -/
def passWith (s : State) (a : Act) (n : Mark) (k : Stack) : Res :=
  match newest n s.ks with
  | some (i, seg) => .next { s with
      mode := .unw .base
      stk := seg ++ .baseF n :: .unwF none a :: .withF n :: k
      ks := consume s.ks i }
  | none => .next { s with mode := .unw a, stk := k }

/-- Moves the exit `a` past the top frame. -/
def unwStep (s : State) (a : Act) : Res :=
  match s.stk with
  | [] => .stuck "an exit to a `with` that has ended"
  | .letF .. :: k | .testF .. :: k | .againF .. :: k => .next { s with mode := .unw a, stk := k }
  | .retF .. :: _ | .unwF .. :: _ => .trap "an exit left a deferred statement"
  | .scopeF id :: k => .next { s with mode := .unw a, stk := k, store := kill s.store id }
  | .deferF n d c :: k => .next { s with mode := .eval c d, stk := .unwF (some n) a :: k }
  | .baseF _ :: k => match a with
    | .base => .next { s with mode := .ret .unit, stk := k }
    | a => .next { s with mode := .unw a, stk := k }
  | .withF n :: k => match a with
    | .exit m v =>
      if m = n then match newest n s.ks with
        | some _ => .trap "`with` completed while fibers are suspended"
        | none => .next { s with mode := .ret v, stk := k }
      else passWith s a n k
    | .resume m i v =>
      if m = n then match s.ks[i]? with
        | some ⟨m', some seg⟩ =>
          if m' = m then
            .next { s with mode := .ret v, stk := seg ++ .withF n :: k, ks := consume s.ks i }
          else .trap "a continuation of another `with`"
        | some ⟨_, none⟩ => .trap "a continuation consumed twice"
        | none => .stuck "resume"
      else passWith s a n k
    | .base => passWith s a n k

def step (s : State) : Res :=
  match s.mode with
  | .eval c e => evalStep S F s c e
  | .ret v => retStep s v
  | .unw a => unwStep s a

/-- The start of a program whose `main` is the expression `e`. -/
def init (e : Exp) : State :=
  ⟨.eval ⟨fun _ => none, fun _ => none, none, fun _ => none, ⟨0, [], fun _ => none, none⟩⟩ e, [], [], [], [], 0, []⟩

/-- At most `n` steps from `s`; `next` if it has not stopped by then. -/
def run : Nat → State → Res
  | 0, s => .next s
  | n + 1, s => match step S F s with
    | .next s' => run n s'
    | r => r

end
end GammaCore
