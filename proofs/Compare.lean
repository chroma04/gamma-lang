import GammaCore.Machine

/-!
# Is the core language Gamma's?

The proof is about `GammaCore.Machine`, so it says something about Gamma only as far as the
machine does what Gamma does. This program checks that by example: `compare DIR SEED COUNT`
makes random core programs that keep the typing rules, runs each on the machine, and writes
it to `DIR` as a Gamma program whose first line is what the machine did. `compare.sh`
compiles and runs them.
-/

open GammaCore

namespace Compare

def thunk : Ty := .clo .unit .int []

/-- Two effects of each kind; the second one passes a second-class function or a pointer, and
the first one has another operation: with a default result, or (`C1`) of another kind. -/
def sigs : Sigs
  | "F1", _ => ⟨.fn, .int, .int⟩
  | "F2", _ => ⟨.fn, thunk, .int⟩
  | "E1", "e1b" => ⟨.fn, .int, .int⟩
  | "E1", _ => ⟨.esc, .int, .int⟩
  | "E2", _ => ⟨.esc, thunk, .int⟩
  | "C1", "c1b" => ⟨.esc, .int, .int⟩
  | "C1", _ => ⟨.ctl, .int, .int⟩
  | _, _ => ⟨.ctl, .ptr .int, .int⟩

def effects : List Eff := ["F1", "F2", "E1", "E2", "C1", "C2"]

def ops (e : Eff) : List Op :=
  let o := e.toLower
  if e.endsWith "1" then [o, o ++ "b"] else [o]

/-- The default result of an `fn` operation that has one. -/
def default? (op : Op) : Option Int := if op = "f1b" || op = "e1b" then some 7 else none

/-! ## Printing -/

def needs (es : List Eff) : String :=
  if es.isEmpty then "" else " needs " ++ " + ".intercalate es

/-- Every function may allocate, so that all may use `new`. -/
def showTy : Ty → String
  | .unit => "()"
  | .bool => "bool"
  | .int => "i64"
  | .ptr t => "^" ++ showTy t
  | .fnptr a b es => "^fn(" ++ showTy a ++ ") -> " ++ showTy b ++ needs (es ++ ["Alloc"])
  | .clo a b es => "fn(" ++ showTy a ++ ") -> " ++ showTy b ++ needs es
  | .cont r => "cont(" ++ showTy r ++ ")"

def showKind : Kind → String
  | .fn => "fn"
  | .esc => "esc"
  | .ctl => "ctl"

/-- What a label is for: the ones of `break`, `continue` and `return`, and those of a `with`. -/
def isLabel (kind : Char) (l : Name) : Bool := l.startsWith kind.toString

/-- `e` with `leave k` written `leave ("c" ++ b)`: a `continue` names the loop's label `b`. -/
partial def relabel (k b : Name) : Exp → Exp
  | .leave l x => .leave (if l = k then "c" ++ b else l) x
  | .letE x t e body => .letE x t (relabel k b e) (relabel k b body)
  | .ite c e f => .ite c (relabel k b e) (relabel k b f)
  | .handle e t p q clause body => .handle e t p q (fun op => relabel k b (clause op)) (relabel k b body)
  | .loop c body => .loop (relabel k b c) (relabel k b body)
  | .label l t body => .label l t (relabel k b body)
  | .defer d body => .defer d (relabel k b body)
  | e => e

partial def show' (ind : String) : Exp → String
  | .unit => "()"
  | .bool b => toString b
  | .int n => toString n
  | .var x => x
  | .add x y => s!"{x} + {y}"
  | .lt x y => s!"{x} < {y}"
  | .fnref f => s!"g{f}"
  | .widen x es => s!"{x}.cast({showTy (.fnptr .int .int es)})"
  | .lam p a es body => s!"fn({p}: {showTy a}) -> i64{needs es} \{ {show' ind body} }"
  | .letE x t e body =>
    let i := ind ++ "    "
    let first := match t with
      | .clo .. => s!"{x}: {showTy t} : {show' i e}"
      | .unit => match e with
        | .unit => s!"{x}: () = ()"
        | _ => s!"{show' i e};\n{i}{x}: () = ()"
      | _ => s!"{x}: {showTy t} = {show' i e}"
    s!"\{\n{i}{first};\n{i}{show' i body}\n{ind}}"
  | .assign x y => s!"{x} = {y}"
  | .ite c a b => s!"if {c} \{ {show' ind a} } else \{ {show' ind b} }"
  -- The compiler rejects the clearest uses of dead objects (§15.6). Functions of their own
  -- for these hide them, so that they run.
  | .addr x => s!"address(&{x})"
  | .cast x t => s!"{x}.cast(^{showTy t})"
  | .load _ x => s!"{x}^"
  | .store _ x y => s!"{x}^ = {y}"
  | .new _ x => s!"address(new({x}))"
  | .free x => s!"free_it({x})"
  | .callP f x | .callC f x => s!"{f}({x})"
  | .perform e op x => s!"{e}.{op}({x})"
  | .loop c body => s!"while ({show' ind c}) {show' ind body}"
  | .label b _ (.loop c (.label k _ body)) =>
    -- `break` and `continue` name the same loop.
    let i := ind ++ "    "
    s!"{b}: while ({show' ind c}) \{\n{i}{k.replace "c" "n"}: () = ();\n{i}{show' i (relabel k b body)}\n{ind}}"
  | .label l t body =>
    if isLabel 'r' l then show' ind body else
      let i := ind ++ "    "
      s!"\{\n{i}w{l}: {showTy t} = {l}: with (handler Nop \{ nop(n) => n }) \{ {show' i body} };\n{i}w{l}\n{ind}}"
  | .leave l x =>
    if isLabel 'r' l then s!"return {x}"
    else if isLabel 'b' l then s!"break {l}"
    else if isLabel 'c' l then s!"continue {l.drop 1}"
    else s!"break {l} {x}"
  | .handle e t p k clause body =>
    let i := ind ++ "    "
    let ctl := (ops e).any fun op => (sigs e op).kind = .ctl
    let on := if ctl then s!" on s{k}" else ""
    let stack := if ctl then s!"s{k}: []u8 = make(u8, 65536);\n{i}" else ""
    -- A clause that gives the default result is left out.
    let given := (ops e).filter fun op => match default? op, clause op with
      | some d, .int n => d != n
      | _, _ => true
    let one (op : Op) : String :=
      let ps := if (sigs e op).kind = .ctl then s!"{p}, {k}" else p
      s!"{op}({ps}) => {show' i (clause op)}"
    let clause := s!"h{p} :: handler {e} \{ {", ".intercalate (given.map one)} };\n{i}"
    s!"\{\n{i}{stack}{clause}w{p}: {showTy t} = with h{p}{on} \{ {show' i body} };\n{i}w{p}\n{ind}}"
  | .defer d body =>
    let i := ind ++ "    "
    s!"\{\n{i}defer \{ {show' i d} };\n{i}{show' i body}\n{ind}}"
  | .brk x => s!"break {x}"
  | .resume k x => s!"resume({k}, {x})"
  | .cancel k => s!"{k}.cancel()"
  | .trap => "trap(\"the program's\")"

/-! ## Generating -/

structure Local where
  name : Name
  ty : Ty
  /-- Whether it can be assigned to and have its address taken: not a parameter. -/
  mutable : Bool
  /-- Whether it is in `Γₒ`. -/
  outer : Bool

structure Scope where
  locals : List Local
  effs : List Eff
  /-- In a clause: the type of its `with`. -/
  clause : Option Ty := none
  /-- The labels it may leave, with their types. -/
  labels : List (Name × Ty) := []
  /-- The functions that may be named: those before the current one. -/
  fns : Nat
  sigs : List (List Eff)

structure Seed where
  gen : StdGen
  next : Nat

abbrev Gen := StateM Seed

instance : Inhabited Exp := ⟨.unit⟩

def rand (n : Nat) : Gen Nat := do
  let s ← get
  let (r, g) := randNat s.gen 0 (n - 1)
  set { s with gen := g }
  return r

def fresh (p : String) : Gen Name := do
  let s ← get
  set { s with next := s.next + 1 }
  return s!"{p}{s.next}"

def pick (xs : List α) (d : α) : Gen α := return xs.getD (← rand (max xs.length 1)) d

def subset (xs : List α) : Gen (List α) := xs.filterM fun _ => return (← rand 2) == 0

def Scope.push (g : Scope) (x : Name) (t : Ty) (mut_ : Bool := true) (outer : Bool := false) :
    Scope :=
  { g with locals := ⟨x, t, mut_, outer⟩ :: g.locals }

/-- Seen from where a value is bound: everything outlives it. -/
def Scope.inner (g : Scope) : Scope :=
  { g with locals := g.locals.map fun l => { l with outer := true } }

/-- Seen from the body of a second-class function: what the function may refer to. -/
def Scope.captured (g : Scope) : Scope :=
  { g with locals := g.locals.filter (·.outer), clause := none, labels := [] }

def Scope.of (g : Scope) (t : Ty) : List Local := g.locals.filter (·.ty = t)

def fnOnly (es : List Eff) : List Eff := es.filter fun e => (ops e).all fun op => (sigs e op).kind = .fn

mutual

/-- An operand of type `t`: a local that is there, or a new one. `k` builds the rest. -/
partial def operand (n : Nat) (g : Scope) (t : Ty) (k : Scope → Name → Gen Exp) : Gen Exp := do
  let xs := g.of t
  if xs.isEmpty || (← rand 4) == 0 then
    let x ← fresh "x"
    let e ← gen (n / 2) g.inner t
    return .letE x t e (← k (g.push x t) x)
  else
    k g (← pick xs ⟨"?", t, false, false⟩).name

/-- `tr = tr + x`, for an `x` of the program: the trace of what ran, in order. -/
partial def note (n : Nat) (g : Scope) : Gen Exp := do
  operand n g .int fun _ x => do
    let y ← fresh "x"
    return .letE y .int (.add "tr" "tr") (.letE (y ++ "b") .int (.add y x)
      (.assign "tr" (y ++ "b")))

/-- An expression of type `()`. -/
partial def stmt (n : Nat) (g : Scope) : Gen Exp := do
  match ← rand 20 with
  | 0 | 1 => operand n g (.ptr .int) fun g p => operand n g .int fun _ x => return .store .int p x
  | 2 => operand n g (.ptr .int) fun _ p => return .free p
  | 3 | 4 =>
    let xs := (g.of .int).filter (·.mutable)
    if xs.isEmpty then note n g else
      let l ← pick xs ⟨"tr", .int, true, true⟩
      operand n g .int fun _ y => return .assign l.name y
  | 5 | 6 | 7 | 8 | 9 | 10 | 11 =>
    if g.effs.isEmpty then note n g else
      let e ← pick g.effs "F1"
      let op ← pick (ops e) "f1"
      operand n g (sigs e op).arg fun g x => do
        let y ← fresh "x"
        return .letE y .int (.perform e op x) (← note 0 (g.push y .int))
  | 12 | 13 | 14 => if n == 0 then note n g else loop' n g
  | 15 | 16 | 17 =>
    if g.labels.isEmpty then note n g else
      operand n g .int fun g a => operand n g .int fun g b => do
        let c ← fresh "x"
        return .letE c .bool (.lt a b) (.ite c (← leaveLabel 0 (g.push c .bool)) .unit)
  | _ => note n g

/-- `{ i := 0; m := 1 or 2; b: while i < m { i = i + 1; … } }`, whose body may leave it. -/
partial def loop' (n : Nat) (g : Scope) : Gen Exp := do
  let i ← fresh "n"
  let b ← fresh "b"
  let c ← fresh "c"
  let hide (g : Scope) := (g.push (i ++ "m") .int false).push (i ++ "o") .int false
  -- In a loop, its condition included, a `break` without a label leaves the loop, not the
  -- `with` of a clause.
  let gc := { hide g.inner.inner with clause := none }
  let gb := { gc with labels := (b, .unit) :: (c, .unit) :: g.labels }
  let x ← fresh "v"
  let body := Exp.letE x .unit (← stmt (n - 1) gb.inner) (← gen (n - 1) gb .unit)
  -- Often, an exit that some iteration takes.
  let body ← if (← rand 2) == 0 then pure body else do
    let y ← fresh "x"
    let z ← fresh "v"
    let exit ← leaveLabel 0 (gb.push y .bool)
    pure (Exp.letE y .bool (.lt i (i ++ "m")) (.letE z .unit (.ite y exit .unit) body))
  let next := Exp.letE (i ++ "n") .int (.add i (i ++ "o")) (.assign i (i ++ "n"))
  -- The condition may do something too.
  let test ← if (← rand 3) == 0 then do
      let y ← fresh "v"
      pure (Exp.letE y .unit (← stmt (n - 1) gc) (.lt i (i ++ "m")))
    else pure (Exp.lt i (i ++ "m"))
  return .letE i .int (.int 0) (.letE (i ++ "m") .int (.int (1 + (← rand 2))) (.letE (i ++ "o") .int (.int 1)
    (.label b .unit (.loop test (.label c .unit (.letE (i ++ "d") .unit next body))))))

/-- Leaves one of the labels in scope. -/
partial def leaveLabel (n : Nat) (g : Scope) : Gen Exp := do
  let (l, u) ← pick g.labels ("?", .unit)
  let y ← fresh "x"
  if u = .unit then return .letE y .unit .unit (.leave l y)
  operand n g u fun _ x => return .leave l x

/-- An expression of type `t`. -/
partial def gen (n : Nat) (g : Scope) (t : Ty) : Gen Exp := do
  if n == 0 then leaf g t else
  match ← rand 12 with
  | 0 | 1 => -- a local of some type
    let u ← localTy g
    let x ← fresh "x"
    let e ← gen (n - 1) g.inner u
    return .letE x u e (← gen (n - 1) (g.push x u) t)
  | 2 | 3 =>
    let x ← fresh "v"
    return .letE x .unit (← stmt (n - 1) g.inner) (← gen (n - 1) g t)
  | 4 =>
    let d ← stmt (n - 1) { g.inner with effs := fnOnly g.effs, clause := none, labels := [] }
    return .defer d (← gen (n - 1) g t)
  | 5 =>
    operand (n - 1) g .int fun g a => operand (n - 1) g .int fun g b => do
      let c ← fresh "x"
      let g' := g.push c .bool
      -- One branch may leave a label or, in a clause of an `esc` operation, the `with`.
      let a' ← if !g'.labels.isEmpty && (← rand 2) == 0 then leaveLabel (n - 1) g' else
        match g.clause with
        | some u =>
          if (← rand 2) == 0 then
            operand (n - 1) g' u fun _ x => return .brk x
          else gen (n - 1) g' t
        | none => gen (n - 1) g' t
      return .letE c .bool (.lt a b) (.ite c a' (← gen (n - 1) g' t))
  | 6 | 7 | 8 | 9 => if t.fc then handler n g t else leafN n g t
  | 10 =>
    if !t.fc || t = .unit then leafN n g t else
      let l ← fresh "l"
      return .label l t (← gen (n - 1) { g.inner with labels := (l, t) :: g.labels } t)
  | _ => leafN n g t

partial def handler (n : Nat) (g : Scope) (t : Ty) : Gen Exp := do
  let e ← pick effects "F1"
  let p ← fresh "p"
  let k ← fresh "k"
  let one (op : Op) : Gen Exp := do
    let o := sigs e op
    let gc := { g.inner with clause := none }.push p o.arg false true
    if (default? op).isSome && (← rand 2) == 0 then return .int 7
    match o.kind with
    | .fn => gen (n - 1) { gc with labels := [] } o.res
    | .esc =>
      if !gc.labels.isEmpty && (← rand 3) == 0 then leaveLabel (n - 1) gc
      else if (← rand 2) == 0 then operand (n - 1) gc t fun _ x => return .brk x
      else gen (n - 1) { gc with clause := some t } o.res
    | .ctl => leave (n - 1) gc k t
  let clauses ← (ops e).mapM fun op => return (op, ← one op)
  let clause (op : Op) : Exp := (clauses.lookup op).getD .trap
  let body ← gen (n - 1) { g.inner with effs := e :: g.effs.erase e, clause := none } t
  return .handle e t p k clause body

/-- The body of a clause of a `ctl` operation, which does not end. `live` is whether `k` is
still to be consumed: the compiler asks that every path does so once (§14.2). -/
partial def leave (n : Nat) (g : Scope) (k : Name) (t : Ty) (live : Bool := true) :
    Gen Exp := do
  match ← rand (if n == 0 then 5 else 9) with
  | 0 | 1 | 2 | 3 =>
    if live then operand (n - 1) g .int fun _ x => return .resume k x
    else if !g.labels.isEmpty && (← rand 2) == 0 then leaveLabel (n - 1) g
    else operand (n - 1) g t fun _ x => return .brk x
  | 4 | 5 =>
    if live then
      let x ← fresh "v"
      return .letE x .unit (.cancel k) (← leave (n - 1) g k t false)
    else operand (n - 1) g t fun _ x => return .brk x
  | 6 | 7 =>
    let x ← fresh "v"
    return .letE x .unit (← stmt (n - 1) g.inner) (← leave (n - 1) g k t live)
  | _ => operand (n - 1) g .int fun g a => operand (n - 1) g .int fun g b => do
    let c ← fresh "x"
    let g := g.push c .bool
    return .letE c .bool (.lt a b)
      (.ite c (← leave (n - 1) g k t live) (← leave (n - 1) g k t live))

partial def localTy (g : Scope) : Gen Ty := do
  match ← rand 8 with
  | 0 | 1 => return .int
  | 2 | 3 => return .ptr .int
  | 4 => return .fnptr .int .int (← subset g.effs)
  | 5 => return .clo .unit .int (← subset g.effs)
  | _ => return thunk

/-- An expression whose operands are locals. -/
partial def leafN (n : Nat) (g : Scope) (t : Ty) : Gen Exp := do
  match t with
  | .int =>
    match ← rand 9 with
    | 0 => operand (n - 1) g .int fun g x => operand (n - 1) g .int fun _ y => return .add x y
    | 1 | 2 => operand (n - 1) g (.ptr .int) fun _ p => return .load .int p
    | 3 | 4 =>
      let fs := g.locals.filter fun l => match l.ty with
        | .fnptr _ _ es | .clo _ _ es => es.all g.effs.contains
        | _ => false
      if fs.isEmpty then leaf g t else
        let f ← pick fs ⟨"?", .int, false, false⟩
        match f.ty with
        | .fnptr a _ _ => operand (n - 1) g a fun _ x => return .callP f.name x
        | .clo a _ _ => operand (n - 1) g a fun _ x => return .callC f.name x
        | _ => leaf g t
    | _ =>
      if g.effs.isEmpty then leaf g t else
        let e ← pick g.effs "F1"
        let op ← pick (ops e) "f1"
        operand (n - 1) g (sigs e op).arg fun _ x => return .perform e op x
  | .clo a _ es =>
    let p ← fresh "p"
    let c := { g.captured with labels := [("r", .int)] }
    return .lam p a es (.label "r" .int (← gen (n - 1) ({ c with effs := es ++ c.effs.filter (!es.contains ·) }.push
      p a false true).inner .int))
  | _ => leaf g t

partial def leaf (g : Scope) (t : Ty) : Gen Exp := do
  let vars := (g.of t).filter fun l => t.fc || l.outer
  if !vars.isEmpty && (← rand 3) != 0 then
    return .var (← pick vars ⟨"?", t, false, false⟩).name
  match t with
  | .unit => return .unit
  | .bool => return .bool ((← rand 2) == 0)
  | .int => return .int (← rand 10)
  | .ptr u =>
    let xs := (g.of u).filter (·.mutable)
    if xs.isEmpty || (← rand 3) == 0 then
      let x ← fresh "x"
      return .letE x u (← leaf g u) (← if (← rand 3) == 0 then pure (.addr x) else pure (.new u x))
    else return .addr (← pick xs ⟨"?", u, true, true⟩).name
  | .fnptr _ _ es =>
    let fs := (List.range g.fns).filter fun i => (g.sigs.getD i effects).all es.contains
    let i ← pick fs 0
    let x ← fresh "x"
    return .letE x (.fnptr .int .int (g.sigs.getD i [])) (.fnref i) (.widen x es)
  | .clo a _ es =>
    let p ← fresh "p"
    return .lam p a es (← leaf (g.captured.push p a false true).inner .int)
  | .cont _ => return .trap

end

/-- Doubles the trace, and adds the result, so that one number shows both. -/
def finish : Nat → Name → Exp
  | 0, x => .add x "r"
  | n + 1, x => .letE s!"t{n}" .int (.add x x) (finish n s!"t{n}")

structure Program where
  fns : List FnDef
  main : Exp

def program (size : Nat) : Gen Program := do
  -- `g0` needs nothing, so that every pointer type has a value.
  let sets := [[], ← subset effects, ← subset effects]
  let mut fns := []
  for i in List.range sets.length do
    let es := sets.getD i []
    -- A function has a trace of its own: it cannot see that of `main`.
    let g : Scope := ⟨[⟨"tr", .int, true, true⟩, ⟨"p", .int, false, true⟩], es, none, [("r", .int)], i, sets⟩
    let body ← gen (size - 1) { g with locals := g.locals.map ({ · with outer := false }) } .int
    fns := fns ++ [⟨"p", .int, .int, es, .label "r" .int (.letE "tr" .int (.int 1) body)⟩]
  let g : Scope := ⟨[⟨"tr", .int, true, false⟩], [], none, [], sets.length, sets⟩
  let body ← gen size g .int
  return ⟨fns, .letE "tr" .int (.int 1) (.letE "r" .int body (finish 8 "tr"))⟩

def Program.show (p : Program) : String := Id.run do
  let mut s := ""
  for e in effects do
    let one (op : Op) : String :=
      let o := sigs e op
      let dflt := match default? op with | some n => s!" = {n}" | none => ""
      s!"{op}: {showKind o.kind}(x: {showTy o.arg}) -> i64{dflt}"
    s := s ++ s!"{e} :: effect \{ {", ".intercalate ((ops e).map one)} }\n"
  s := s ++ "Nop :: effect { nop: fn(x: i64) -> i64 }\n"
  for (f, i) in p.fns.zipIdx do
    s := s ++ s!"\ng{i} :: fn(p: i64) -> i64{needs (f.es ++ ["Alloc"])} {show' "" f.body}\n"
  s := s ++ "\naddress :: fn(p: ^i64) -> ^i64 => p\n" ++
    "free_it :: fn(p: ^i64) needs Alloc => destroy(p)\n"
  s ++ s!"\nmain :: fn() needs Alloc + Out \{\n    result: i64 = {show' "    " p.main};\n" ++
    "    print(\"value {}\\n\", result)\n}\n"

/-- What the first `n` steps from `s` do: the operations performed, and the exits, resumes and
cancellations that began. -/
def events (fns : List FnDef) : Nat → State → List String → List String
  | 0, _, l => l
  | n + 1, s, l =>
    let l := match s.mode with
      | .eval _ (.perform e op _) => showKind (sigs e op).kind :: l
      | .eval _ (.leave n _) =>
        (if isLabel 'b' n then "leave-loop" else if isLabel 'c' n then "continue"
          else if isLabel 'r' n then "return" else "leave-with") :: l
      | .eval _ (.loop ..) => "loop" :: l
      | .eval _ (.brk _) => "break" :: l
      | .eval _ (.resume ..) => "resume" :: l
      | .eval _ (.cancel _) => "cancel" :: l
      | .unw _ => match s.stk with
        | .deferF .. :: _ => "defer-in-exit" :: l
        | _ => l
      | .ret _ => match s.stk with
        | .deferF .. :: _ => "defer" :: l
        | _ => l
      | _ => l
    match step sigs fns s with
    | .next s' => events fns n s' l
    | _ => l

/-- The outcome of a run, or `none` if this program says nothing: it is too long, or uses a
number that does not fit `i64`. -/
def Program.outcome (p : Program) : Option String :=
  match run sigs p.fns 20000 (init p.main) with
  | .done (.int n) => if n.natAbs < 2 ^ 50 then some s!"value {n}" else none
  | .done _ => some "stuck: another type"
  | .trap w => some s!"trap: {w}"
  | .stuck w => some s!"stuck: {w}"
  | .next _ => none

end Compare

open Compare in
def main (args : List String) : IO UInt32 := do
  let [dir, seed, count] := args | throw (.userError "usage: compare DIR SEED COUNT")
  let mut n := 0
  let mut seed := seed.toNat!
  while n < count.toNat! do
    seed := seed + 1
    let (p, _) := (program (5 + seed % 4)).run ⟨mkStdGen (seed * 7919), 0⟩
    let text := p.show
    if text.length > 30000 then continue
    if let some o := p.outcome then
      let ran := (events p.fns 20000 (init p.main) []).eraseDups
      -- Most programs do little: keep those that do several things.
      if ran.length < 4 then continue
      IO.FS.writeFile s!"{dir}/p{seed}.gm" s!"// {o}\n// ran: {" ".intercalate ran}\n{text}"
      n := n + 1
  return 0
