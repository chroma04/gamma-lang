/-!
# The core language: types, expressions and the typing rules

A core of Gamma (`gamma-spec.md`) with the features whose interaction decides whether the
type system is sound: locals captured by reference, second-class functions (§11.6),
function pointers (§11.7), effects with `fn`, `esc` and `ctl` operations (§12), `defer`
(§8.8), one-shot continuations (§14) and pointers (§15). `README.md` lists what is left out.

Operands are names of locals: `f(g(x))` is written `let y = g(x); f(y)`.
-/

namespace GammaCore

abbrev Name := String
abbrev Eff := String
abbrev Op := String

/-- The kind of an effect's operation (§12.2). -/
inductive Kind | fn | esc | ctl
  deriving DecidableEq, Repr

inductive Ty
  | unit | bool | int
  /-- `^T` -/
  | ptr (t : Ty)
  /-- `^fn(a) -> b needs es`: a function pointer, first-class. -/
  | fnptr (a b : Ty) (es : List Eff)
  /-- `fn(a) -> b needs es`: a second-class function. -/
  | clo (a b : Ty) (es : List Eff)
  /-- `cont(r)` -/
  | cont (r : Ty)
  deriving DecidableEq, Repr

/-- Whether values of the type may outlive the scopes they were made in (§11.6). -/
def Ty.fc : Ty → Bool
  | .clo .. => false
  | _ => true

/-- An operation, `op : kind(arg) -> res`. -/
structure OpSig where
  kind : Kind
  arg : Ty
  res : Ty

/-- What §11.6 asks of an operation: its result is first-class, and so is the argument of
a `ctl` operation, whose clause may go on after the performing fiber is gone. -/
def OpSig.WF (o : OpSig) : Prop :=
  o.res.fc = true ∧ (o.kind = .ctl → o.arg.fc = true)

/-- The operations of each effect. (Every name is an operation of every effect; a program uses
those that it likes.) -/
abbrev Sigs := Eff → Op → OpSig

inductive Exp
  | unit
  | bool (b : Bool)
  | int (n : Int)
  | var (x : Name)
  | add (x y : Name)
  | lt (x y : Name)
  /-- The top-level function number `f`, as a pointer. -/
  | fnref (f : Nat)
  /-- A function pointer cast to a type with more effects (§6.6). -/
  | widen (x : Name) (es : List Eff)
  /-- `fn(p: a) needs es { body }`, capturing by reference. -/
  | lam (p : Name) (a : Ty) (es : List Eff) (body : Exp)
  /-- `{ x: t = e; body }`: `x` lives until the end of `body`. -/
  | letE (x : Name) (t : Ty) (e body : Exp)
  | assign (x y : Name)
  | ite (c : Name) (a b : Exp)
  /-- `&x` -/
  | addr (x : Name)
  /-- `x.cast(^t)` between data pointers: any pointer to any pointee (§6.6). -/
  | cast (x : Name) (t : Ty)
  /-- `x^` at type `t` -/
  | load (t : Ty) (x : Name)
  /-- `x^ = y` at type `t` -/
  | store (t : Ty) (x y : Name)
  /-- `new(x)` at type `t` -/
  | new (t : Ty) (x : Name)
  /-- `destroy(x)` -/
  | free (x : Name)
  /-- A call through a function pointer. -/
  | callP (f x : Name)
  /-- A call of a second-class function. -/
  | callC (f x : Name)
  /-- `E.op(x)` -/
  | perform (e : Eff) (op : Op) (x : Name)
  /-- `with (handler e { op(p, k) => clause op, … }) { body }`, of type `t`; `k` is bound for a
  `ctl` operation only. An operation whose clause is left out has its default result for a
  clause (§12.1). -/
  | handle (e : Eff) (t : Ty) (p k : Name) (clause : Op → Exp) (body : Exp)
  /-- `while c body` -/
  | loop (c body : Exp)
  /-- `l: { body }`, of type `t`: a place that `leave l` goes to the end of. Around a loop, it
  makes `leave` a `break`; around the body of one, a `continue`; around that of a function,
  a `return`. -/
  | label (l : Name) (t : Ty) (body : Exp)
  /-- Leaves the `label` `l`, which gets the value of `x`: also from a clause, for a handler
  written inside the label (§12.7.1). -/
  | leave (l x : Name)
  /-- `defer d; body` -/
  | defer (d body : Exp)
  /-- `break x` in a clause: leaves the `with` that installed it. -/
  | brk (x : Name)
  | resume (k x : Name)
  /-- `k.cancel()` -/
  | cancel (k : Name)
  | trap

/-- A top-level function. -/
structure FnDef where
  param : Name
  arg : Ty
  res : Ty
  es : List Eff
  body : Exp

/-- Types of the locals in scope. -/
abbrev Tenv := Name → Option Ty

def upd {α : Type} (f : Name → Option α) (x : Name) (a : α) : Name → Option α :=
  fun y => if y = x then some a else f y

def erase {α : Type} (f : Name → Option α) (x : Name) : Name → Option α :=
  fun y => if y = x then none else f y

/-- What a handler clause may do besides giving a value: leave its `with`, of type `t`,
with `break`, and (`ctl`) consume continuations. -/
structure Clause where
  t : Ty
  ctl : Bool

/-- Where an expression may exit to: out of its clause, and to labels, by their types. -/
structure Exits where
  clause : Option Clause
  labels : Tenv

/-- In a function and in a deferred expression, nowhere. -/
def Exits.none : Exits := ⟨.none, fun _ => .none⟩

/-- `HasTy S F Γ Γₒ D C e t`: with the locals `Γ`, the effects `D` handled and the exits `C`,
`e` has type `t`.

`Γₒ` holds the locals of `Γ` that outlive the value of `e`: a second-class value may refer
only to those, which is the rule of §11.6 that such a value does not leave a block that
declares a local it uses. For a first-class `t` it does not matter. -/
inductive HasTy (S : Sigs) (F : List FnDef) :
    Tenv → Tenv → List Eff → Exits → Exp → Ty → Prop
  | unit : HasTy S F Γ Γₒ D C .unit .unit
  | bool : HasTy S F Γ Γₒ D C (.bool b) .bool
  | int : HasTy S F Γ Γₒ D C (.int n) .int
  | var : Γ x = some t → (t.fc = false → Γₒ x = some t) → HasTy S F Γ Γₒ D C (.var x) t
  | add : Γ x = some .int → Γ y = some .int → HasTy S F Γ Γₒ D C (.add x y) .int
  | lt : Γ x = some .int → Γ y = some .int → HasTy S F Γ Γₒ D C (.lt x y) .bool
  | fnref : F[f]? = some d → HasTy S F Γ Γₒ D C (.fnref f) (.fnptr d.arg d.res d.es)
  | widen : Γ x = some (.fnptr a b es) → es ⊆ es' →
      HasTy S F Γ Γₒ D C (.widen x es') (.fnptr a b es')
  | lam : HasTy S F (upd Γₒ p a) (upd Γₒ p a) (es ++ D) .none body b → b.fc = true →
      HasTy S F Γ Γₒ D C (.lam p a es body) (.clo a b es)
  | letE : HasTy S F Γ Γ D C e t → HasTy S F (upd Γ x t) (erase Γₒ x) D C body u →
      HasTy S F Γ Γₒ D C (.letE x t e body) u
  | assign : Γ x = some t → Γ y = some t → t.fc = true →
      HasTy S F Γ Γₒ D C (.assign x y) .unit
  | ite : Γ c = some .bool → HasTy S F Γ Γₒ D C a t → HasTy S F Γ Γₒ D C b t →
      HasTy S F Γ Γₒ D C (.ite c a b) t
  | addr : Γ x = some t → t.fc = true → HasTy S F Γ Γₒ D C (.addr x) (.ptr t)
  | cast : Γ x = some (.ptr t) → HasTy S F Γ Γₒ D C (.cast x t') (.ptr t')
  | load : Γ x = some (.ptr t) → t.fc = true → HasTy S F Γ Γₒ D C (.load t x) t
  | store : Γ x = some (.ptr t) → Γ y = some t → t.fc = true →
      HasTy S F Γ Γₒ D C (.store t x y) .unit
  | new : Γ x = some t → t.fc = true → HasTy S F Γ Γₒ D C (.new t x) (.ptr t)
  | free : Γ x = some (.ptr t) → HasTy S F Γ Γₒ D C (.free x) .unit
  | callP : Γ f = some (.fnptr a b es) → Γ x = some a → es ⊆ D →
      HasTy S F Γ Γₒ D C (.callP f x) b
  | callC : Γ f = some (.clo a b es) → Γ x = some a → es ⊆ D →
      HasTy S F Γ Γₒ D C (.callC f x) b
  | perform : e ∈ D → Γ x = some (S e op).arg → HasTy S F Γ Γₒ D C (.perform e op x) (S e op).res
  | handle : t.fc = true →
      (∀ op, (S e op).kind = .fn →
        HasTy S F (upd Γ p (S e op).arg) (upd Γ p (S e op).arg) D .none (clause op) (S e op).res) →
      (∀ op, (S e op).kind = .esc →
        HasTy S F (upd Γ p (S e op).arg) (upd Γ p (S e op).arg) D ⟨some ⟨t, false⟩, C.labels⟩
          (clause op) (S e op).res) →
      -- A `ctl` clause that reaches its end acts as if by `break` (Gamma asks for the `break`).
      (∀ op, (S e op).kind = .ctl →
        HasTy S F (upd (upd Γ p (S e op).arg) k (.cont (S e op).res))
          (upd (upd Γ p (S e op).arg) k (.cont (S e op).res)) D ⟨some ⟨t, true⟩, C.labels⟩
          (clause op) t) →
      HasTy S F Γ Γ (e :: D) C body t →
      HasTy S F Γ Γₒ D C (.handle e t p k clause body) t
  | loop : HasTy S F Γ Γ D C c .bool → HasTy S F Γ Γ D C body .unit →
      HasTy S F Γ Γₒ D C (.loop c body) .unit
  | label : t.fc = true → HasTy S F Γ Γ D ⟨C.clause, upd C.labels l t⟩ body t →
      HasTy S F Γ Γₒ D C (.label l t body) t
  | leave : C.labels l = some u → Γ x = some u → HasTy S F Γ Γₒ D C (.leave l x) t
  | defer : HasTy S F Γ Γ D .none d .unit → HasTy S F Γ Γₒ D C body t →
      HasTy S F Γ Γₒ D C (.defer d body) t
  | brk : C.clause = some c → Γ x = some c.t → HasTy S F Γ Γₒ D C (.brk x) t
  | resume : C.clause = some c → c.ctl = true → Γ k = some (.cont r) → Γ x = some r → r.fc = true →
      HasTy S F Γ Γₒ D C (.resume k x) t
  | cancel : C.clause = some c → c.ctl = true → Γ k = some (.cont r) →
      HasTy S F Γ Γₒ D C (.cancel k) .unit
  | trap : HasTy S F Γ Γₒ D C .trap t

/-- A well-typed program: operations as §11.6 asks, and every function's body has its
declared result with its declared effects. -/
structure ProgOK (S : Sigs) (F : List FnDef) : Prop where
  sigs : ∀ e op, (S e op).WF
  fns : ∀ (f : Nat) d, F[f]? = some d → d.res.fc = true ∧
    HasTy S F (upd (fun _ => none) d.param d.arg) (upd (fun _ => none) d.param d.arg)
      d.es .none d.body d.res

end GammaCore
