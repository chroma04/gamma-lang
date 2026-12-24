import GammaCore.Machine

/-!
# The invariant of well-typed programs

What holds of every state that a well-typed program reaches. The central idea: at each
point of the stack there is a set `L` of cells whose scopes are still open below it, and a
set `M` of handlers whose `with`s are. A second-class function is *valid at* `L`, `M` when it
refers only to those. First-class values are valid anywhere, so they may go anywhere.
-/

namespace GammaCore

/-- What the proof remembers of a cell: the type it was made with, and the cells and
handlers that were there before it. -/
structure CInfo where
  ty : Ty
  L : List Id
  M : List Mark

/-- Of a handler: its effect, the type of its `with`, and what is below that `with`. -/
structure HInfo where
  eff : Option Eff
  ty : Ty
  L : List Id
  M : List Mark

/-- Of a continuation: its `with`, and the type it is resumed with. -/
structure KInfo where
  m : Mark
  res : Ty

/-- The facts about everything made so far. They only ever grow. -/
structure World where
  cells : List CInfo
  hs : List HInfo
  ks : List KInfo

structure World.Le (W W' : World) : Prop where
  cells : ∀ {i : Nat} {x}, W.cells[i]? = some x → W'.cells[i]? = some x
  hs : ∀ {i : Nat} {x}, W.hs[i]? = some x → W'.hs[i]? = some x
  ks : ∀ {i : Nat} {x}, W.ks[i]? = some x → W'.ks[i]? = some x

section
variable (S : Sigs) (F : List FnDef) (W : World)

/-- Everything reachable from `L` and `M` is in `L` and `M`. -/
structure Closed (L : List Id) (M : List Mark) : Prop where
  cells : ∀ id ∈ L, ∃ c, W.cells[id]? = some c ∧ c.L ⊆ L ∧ c.M ⊆ M
  hs : ∀ m ∈ M, ∃ h, W.hs[m]? = some h ∧ h.L ⊆ L ∧ h.M ⊆ M

def EnvOK (L : List Id) (env : Name → Option Id) (Γ : Tenv) : Prop :=
  ∀ x t, Γ x = some t → ∃ id c, env x = some id ∧ id ∈ L ∧ W.cells[id]? = some c ∧ c.ty = t

def EvOK (M : List Mark) (ev : Eff → Option Mark) (D : List Eff) : Prop :=
  ∀ e ∈ D, ∃ m h, ev e = some m ∧ m ∈ M ∧ W.hs[m]? = some h ∧ h.eff = some e

/-- The labels that may be left are open. -/
def LblOK (M : List Mark) (lbl : Name → Option Mark) (Λ : Tenv) : Prop :=
  ∀ l t, Λ l = some t → ∃ m h, lbl l = some m ∧ m ∈ M ∧ W.hs[m]? = some h ∧ h.ty = t

def CurOK (M : List Mark) (cur : Option Mark) (C : Option Clause) : Prop :=
  ∀ c, C = some c → ∃ m h, cur = some m ∧ m ∈ M ∧ W.hs[m]? = some h ∧ h.ty = c.t

structure CtxOK (L : List Id) (M : List Mark) (c : Ctx) (Γ : Tenv) (D : List Eff)
    (C : Exits) : Prop where
  env : EnvOK W L c.env Γ
  ev : EvOK W M c.ev D
  cur : CurOK W M c.cur C.clause
  lbl : LblOK W M c.lbl C.labels

/-- `v` is a value of type `t`, valid at `L`, `M`. -/
def VT (L : List Id) (M : List Mark) : Val → Ty → Prop
  | .unit, .unit => True
  | .bool _, .bool => True
  | .int _, .int => True
  -- Nothing is promised about a pointer: each access is checked.
  | .ptr _, .ptr _ => True
  | .fnptr f, .fnptr a b es => ∃ d, F[f]? = some d ∧ d.arg = a ∧ d.res = b ∧ d.es ⊆ es
  | .cont k, .cont r => ∃ i, W.ks[k]? = some i ∧ i.res = r
  | .clo p a' es' body c _, .clo a b es => a' = a ∧ es' = es ∧ b.fc = true ∧
      ∃ Γ D, EnvOK W L c.env Γ ∧ EvOK W M c.ev D ∧
        HasTy S F (upd Γ p a) (upd Γ p a) (es ++ D) .none body b
  | _, _ => False

/-- An expression of type `t` whose value must be valid at `L`, `M`: if it is second-class, the
locals `Γₒ` it may refer to are there. -/
def HoleOK (L : List Id) (M : List Mark) (c : Ctx) (Γₒ : Tenv) (D : List Eff) (t : Ty) : Prop :=
  t.fc = false → EnvOK W L c.env Γₒ ∧ EvOK W M c.ev D ∧ Closed W L M

/-- The exit `a` finds its target in a stack with the handlers `M`, and, if `b`, with the
base of a fiber being cancelled. -/
def ActOK (M : List Mark) (b : Prop) : Act → Prop
  | .exit m v => m ∈ M ∧ ∃ h, W.hs[m]? = some h ∧ h.ty.fc = true ∧ VT S F W [] [] v h.ty
  | .resume m k v => m ∈ M ∧ ∃ i, W.ks[k]? = some i ∧ i.res.fc = true ∧ VT S F W [] [] v i.res
  | .base => b


/-- What a stack, or a part of one, stands on: the cells and handlers below, and the type of
value it gives. -/
structure Base where
  L : List Id
  M : List Mark
  ty : Ty

/-- A whole stack, of a program whose result has type `t₀`. -/
def Base.top (t₀ : Ty) : Base := ⟨[], [], t₀⟩

/-- The frames on the `with` of `m`. -/
def HInfo.on (h : HInfo) (m : Mark) : Base := ⟨h.L, m :: h.M, h.ty⟩

/-- Whether a fiber is being cancelled in `k`. -/
def hasBase (k : Stack) : Prop := k.any Frame.isBase = true

/-- `KT b k t Lₒ Mₒ L M`: the frames `k` on `b` take a value of type `t`, valid at `Lₒ`, `Mₒ`;
the cells and handlers there are `L` and `M`. Frames that take first-class values only leave
`Lₒ` and `Mₒ` open. -/
inductive KT (b : Base) :
    Stack → Ty → List Id → List Mark → List Id → List Mark → Prop
  | nil : b.ty.fc = true → KT b [] b.ty Lₒ Mₒ b.L b.M
  | letF : KT b k u Lₒ Mₒ L M → HasTy S F (upd Γ x t) (erase Γₒ x) D C body u →
      CtxOK W L M c Γ D C → HoleOK W Lₒ Mₒ c Γₒ D u →
      KT b (.letF x t body c :: k) t L M L M
  | scopeF {id : Id} {i : CInfo} : KT b k t Lₒ Mₒ L M → W.cells[id]? = some i → i.L = L → i.M = M →
      KT b (.scopeF id :: k) t Lₒ Mₒ (id :: L) M
  | deferF : KT b k t Lₒ Mₒ L M → HasTy S F Γ Γ D .none d .unit → CtxOK W L M c Γ D .none →
      KT b (.deferF n d c :: k) t Lₒ Mₒ L M
  | retF : KT b k t Lₒ Mₒ L M → VT S F W Lₒ Mₒ v t → KT b (.retF n v :: k) .unit Lₒ' Mₒ' L M
  | withF {h : HInfo} : KT b k h.ty Lₒ Mₒ h.L h.M → W.hs[m]? = some h → h.ty.fc = true →
      KT b (.withF m :: k) h.ty Lₒ' Mₒ' h.L (m :: h.M)
  | testF : KT b k .unit Lₒ Mₒ L M → HasTy S F Γ Γ D C c .bool → HasTy S F Γ Γ D C body .unit →
      CtxOK W L M x Γ D C → KT b (.testF c body x :: k) .bool Lₒ' Mₒ' L M
  | againF : KT b k .unit Lₒ Mₒ L M → HasTy S F Γ Γ D C c .bool → HasTy S F Γ Γ D C body .unit →
      CtxOK W L M x Γ D C → KT b (.againF c body x :: k) .unit Lₒ' Mₒ' L M
  | unwF : KT b k t Lₒ Mₒ L M → ActOK S F W M (hasBase k) a →
      KT b (.unwF n a :: k) .unit Lₒ' Mₒ' L M
  /-- The frames of a cancelled fiber see what was below their own `with`, not what is
  below them now. -/
  | baseF {h : HInfo} : KT b k .unit Lₒ Mₒ L M → W.hs[m]? = some h → h.ty.fc = true →
      h.L ⊆ L → h.M ⊆ M → m ∈ M → KT b (.baseF m :: k) h.ty Lₒ' Mₒ' h.L (m :: h.M)

/-- The clauses of a handler, in what is below its `with`. -/
def HandlerOK (r : Handler) (h : HInfo) : Prop :=
  r.eff = h.eff ∧ h.ty.fc = true ∧ ∀ e, h.eff = some e → ∃ Γ D Λ, EnvOK W h.L r.ctx.env Γ ∧
    EvOK W h.M r.ctx.ev D ∧ LblOK W h.M r.ctx.lbl Λ ∧ ∀ op,
    let o := S e op
    let Γp := upd Γ r.p o.arg
    let Γk := upd Γp r.k (.cont o.res)
    match o.kind with
    | .fn => HasTy S F Γp Γp D .none (r.clause op) o.res
    | .esc => HasTy S F Γp Γp D ⟨some ⟨h.ty, false⟩, Λ⟩ (r.clause op) o.res
    | .ctl => HasTy S F Γk Γk D ⟨some ⟨h.ty, true⟩, Λ⟩ (r.clause op) h.ty

/-- A suspended fiber can go on from the `with` it belongs to. -/
def ContOK (r : Cont) (i : KInfo) : Prop :=
  r.m = i.m ∧ ∀ seg, r.seg = some seg → ∃ h Lₒ Mₒ L M,
    W.hs[i.m]? = some h ∧ h.ty.fc = true ∧ KT S F W (h.on i.m) seg i.res Lₒ Mₒ L M

/-- The world and the store, the table of handlers and that of continuations agree. -/
structure TablesOK (st : List Cell) (hs : List Handler) (ks : List Cont) : Prop where
  nc : W.cells.length = st.length
  nh : W.hs.length = hs.length
  nk : W.ks.length = ks.length
  closedC : ∀ {i : Nat} {c}, W.cells[i]? = some c → Closed W c.L c.M
  closedH : ∀ {i : Nat} {h}, W.hs[i]? = some h → Closed W h.L h.M
  store : ∀ {i : Nat} {cell c}, st[i]? = some cell → W.cells[i]? = some c →
    cell.tag = c.ty ∧ ∀ v, cell.val = some v → VT S F W c.L c.M v c.ty
  handlers : ∀ {i : Nat} {r h}, hs[i]? = some r → W.hs[i]? = some h → HandlerOK S F W r h
  conts : ∀ {i : Nat} {r k}, ks[i]? = some r → W.ks[i]? = some k → ContOK S F W r k

def ModeOK (t₀ : Ty) (k : Stack) : Mode → Prop
  | .eval c e => ∃ Γ Γₒ D C t Lₒ Mₒ L M, KT S F W (.top t₀) k t Lₒ Mₒ L M ∧
      HasTy S F Γ Γₒ D C e t ∧ CtxOK W L M c Γ D C ∧ HoleOK W Lₒ Mₒ c Γₒ D t
  | .ret v => ∃ t Lₒ Mₒ L M, KT S F W (.top t₀) k t Lₒ Mₒ L M ∧ VT S F W Lₒ Mₒ v t
  | .unw a => ∃ t Lₒ Mₒ L M, KT S F W (.top t₀) k t Lₒ Mₒ L M ∧
      ActOK S F W M (hasBase k) a

end

/-! ## Each open scope is open once, and its cell is alive -/

/-- How often the scope of `id` is open in `k`. -/
def scopes (id : Id) : Stack → Nat
  | [] => 0
  | .scopeF j :: k => (if j = id then 1 else 0) + scopes id k
  | _ :: k => scopes id k

/-- How often it is open in the suspended fibers. -/
def scopesK (id : Id) : List Cont → Nat
  | [] => 0
  | c :: r => (match c.seg with | some s => scopes id s | none => 0) + scopesK id r

def LiveOK (k : Stack) (st : List Cell) (ks : List Cont) : Prop :=
  ∀ id, scopes id k + scopesK id ks ≤ 1 ∧
    (0 < scopes id k + scopesK id ks → ∃ t v, st[id]? = some ⟨t, false, some v⟩)

/-- The invariant, for a program whose result has type `t₀`. -/
def Inv (S : Sigs) (F : List FnDef) (t₀ : Ty) (s : State) : Prop :=
  ∃ W, TablesOK S F W s.store s.hs s.ks ∧ LiveOK s.stk s.store s.ks ∧ ModeOK S F W t₀ s.stk s.mode

end GammaCore
