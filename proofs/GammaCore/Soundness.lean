import GammaCore.Lemmas

/-!
# Soundness

`soundness`: a well-typed program is never stuck, however long it runs. Each step keeps the
invariant of `Invariant.lean` (`step_ok`), and a state with the invariant is not stuck.
-/

namespace GammaCore

variable {S : Sigs} {F : List FnDef} {W : World}

/-! ## Tables -/

theorem get_append {l r : List α} {i : Nat} {x : α} (h : l[i]? = some x) :
    (l ++ r)[i]? = some x := by
  obtain ⟨hl, _⟩ := List.getElem?_eq_some_iff.1 h
  rw [List.getElem?_append_left hl, h]

theorem get_append_one {l : List α} {i : Nat} {a x : α} (h : (l ++ [a])[i]? = some x) :
    l[i]? = some x ∨ (i = l.length ∧ x = a) := by
  rcases Nat.lt_trichotomy i l.length with hi | hi | hi
  · rw [List.getElem?_append_left hi] at h; exact .inl h
  · subst hi; simp at h; exact .inr ⟨rfl, h.symm⟩
  · rw [List.getElem?_eq_none (by simp; omega)] at h; cases h

theorem get_last {l : List α} {a : α} : (l ++ [a])[l.length]? = some a := by simp

theorem get_of_len {l : List α} {r : List β} (h : l.length = r.length) {i : Nat} {x : α}
    (hx : l[i]? = some x) : ∃ y, r[i]? = some y := by
  obtain ⟨hl, _⟩ := List.getElem?_eq_some_iff.1 hx
  exact ⟨r[i]'(h ▸ hl), List.getElem?_eq_getElem _⟩

def World.cell (W : World) (c : CInfo) : World := { W with cells := W.cells ++ [c] }
def World.handler (W : World) (h : HInfo) : World := { W with hs := W.hs ++ [h] }
def World.cont (W : World) (k : KInfo) : World := { W with ks := W.ks ++ [k] }

theorem World.le_cell {c : CInfo} : W.Le (W.cell c) := ⟨get_append, id, id⟩
theorem World.le_handler {h : HInfo} : W.Le (W.handler h) := ⟨id, get_append, id⟩
theorem World.le_cont {k : KInfo} : W.Le (W.cont k) := ⟨id, id, get_append⟩

theorem TablesOK.push_cell (T : TablesOK S F W st hs ks) (hc : Closed W L M)
    (hv : VT S F W L M v a) (heap : Bool) :
    TablesOK S F (W.cell ⟨a, L, M⟩) (st ++ [⟨a, heap, some v⟩]) hs ks where
  nc := by simp [World.cell, T.nc]
  nh := T.nh
  nk := T.nk
  closedC := by
    intro i c h
    rcases get_append_one h with h | ⟨_, rfl⟩
    · exact (T.closedC h).mono World.le_cell
    · exact hc.mono World.le_cell
  closedH := fun h => (T.closedH h).mono World.le_cell
  store := by
    intro i cell c h1 h2
    rcases get_append_one h1 with h1 | ⟨e1, rfl⟩ <;> rcases get_append_one h2 with h2 | ⟨e2, rfl⟩
    · obtain ⟨h3, h4⟩ := T.store h1 h2
      exact ⟨h3, fun v hv => (h4 v hv).mono World.le_cell (fun _ h => h) (fun _ h => h)⟩
    · have := (List.getElem?_eq_some_iff.1 h1).1; have := T.nc; omega
    · have := (List.getElem?_eq_some_iff.1 h2).1; have := T.nc; omega
    · refine ⟨rfl, fun w hw => ?_⟩
      obtain rfl : v = w := by simpa using hw
      exact hv.mono World.le_cell (fun _ h => h) (fun _ h => h)
  handlers := fun h1 h2 => (T.handlers h1 h2).mono World.le_cell
  conts := fun h1 h2 => (T.conts h1 h2).mono World.le_cell

theorem TablesOK.push_handler (T : TablesOK S F W st hs ks) (hc : Closed W L M)
    (hr : HandlerOK S F W r ⟨e, t, L, M⟩) :
    TablesOK S F (W.handler ⟨e, t, L, M⟩) st (hs ++ [r]) ks where
  nc := T.nc
  nh := by simp [World.handler, T.nh]
  nk := T.nk
  closedC := fun h => (T.closedC h).mono World.le_handler
  closedH := by
    intro i c h
    rcases get_append_one h with h | ⟨_, rfl⟩
    · exact (T.closedH h).mono World.le_handler
    · exact hc.mono World.le_handler
  store := by
    intro i cell c h1 h2
    obtain ⟨h3, h4⟩ := T.store h1 h2
    exact ⟨h3, fun v hv => (h4 v hv).mono World.le_handler (fun _ h => h) (fun _ h => h)⟩
  handlers := by
    intro i r' h h1 h2
    rcases get_append_one h1 with h1 | ⟨e1, rfl⟩ <;> rcases get_append_one h2 with h2 | ⟨e2, rfl⟩
    · exact (T.handlers h1 h2).mono World.le_handler
    · have := (List.getElem?_eq_some_iff.1 h1).1; have := T.nh; omega
    · have := (List.getElem?_eq_some_iff.1 h2).1; have := T.nh; omega
    · exact hr.mono World.le_handler
  conts := fun h1 h2 => (T.conts h1 h2).mono World.le_handler

theorem TablesOK.push_cont (T : TablesOK S F W st hs ks) (hr : ContOK S F W r i) :
    TablesOK S F (W.cont i) st hs (ks ++ [r]) where
  nc := T.nc
  nh := T.nh
  nk := by simp [World.cont, T.nk]
  closedC := fun h => (T.closedC h).mono World.le_cont
  closedH := fun h => (T.closedH h).mono World.le_cont
  store := by
    intro i cell c h1 h2
    obtain ⟨h3, h4⟩ := T.store h1 h2
    exact ⟨h3, fun v hv => (h4 v hv).mono World.le_cont (fun _ h => h) (fun _ h => h)⟩
  handlers := fun h1 h2 => (T.handlers h1 h2).mono World.le_cont
  conts := by
    intro j r' h h1 h2
    rcases get_append_one h1 with h1 | ⟨e1, rfl⟩ <;> rcases get_append_one h2 with h2 | ⟨e2, rfl⟩
    · exact (T.conts h1 h2).mono World.le_cont
    · have := (List.getElem?_eq_some_iff.1 h1).1; have := T.nk; omega
    · have := (List.getElem?_eq_some_iff.1 h2).1; have := T.nk; omega
    · exact hr.mono World.le_cont

theorem get_set {l : List α} {i j : Nat} {a x : α} (h : (l.set i a)[j]? = some x) :
    (j = i ∧ x = a) ∨ (j ≠ i ∧ l[j]? = some x) := by
  rw [List.getElem?_set] at h
  split at h
  · rename_i e; subst e
    split at h
    · simp at h; exact .inl ⟨rfl, h.symm⟩
    · cases h
  · rename_i e; exact .inr ⟨fun h => e h.symm, h⟩

theorem get_set_self {l : List α} {i : Nat} {a x : α} (h : l[i]? = some x) :
    (l.set i a)[i]? = some a := by
  obtain ⟨hl, _⟩ := List.getElem?_eq_some_iff.1 h
  rw [List.getElem?_set_self hl]

/-- Changing what a cell holds. -/
theorem TablesOK.set (T : TablesOK S F W st hs ks) (h : st[i]? = some cell) (o : Option Val)
    (hv : ∀ c v, W.cells[i]? = some c → o = some v → VT S F W c.L c.M v c.ty) :
    TablesOK S F W (st.set i ⟨cell.tag, cell.heap, o⟩) hs ks where
  nc := by simp [T.nc]
  nh := T.nh
  nk := T.nk
  closedC := T.closedC
  closedH := T.closedH
  store := by
    intro j x c h1 h2
    rcases get_set h1 with ⟨rfl, rfl⟩ | ⟨_, h1⟩
    · exact ⟨(T.store h h2).1, fun v hw => hv c v h2 hw⟩
    · exact T.store h1 h2
  handlers := T.handlers
  conts := T.conts

theorem TablesOK.kill (T : TablesOK S F W st hs ks) (i : Id) :
    TablesOK S F W (kill st i) hs ks := by
  unfold GammaCore.kill
  split
  · exact T
  · rename_i h; exact T.set h none (fun _ _ _ h => by cases h)

theorem TablesOK.consume (T : TablesOK S F W st hs ks) (i : Nat) :
    TablesOK S F W st hs (consume ks i) := by
  unfold GammaCore.consume
  split
  · exact T
  · rename_i c h
    exact
      { nc := T.nc, nh := T.nh, nk := by simp [T.nk], closedC := T.closedC, closedH := T.closedH
        store := T.store, handlers := T.handlers
        conts := by
          intro j r k h1 h2
          rcases get_set h1 with ⟨rfl, rfl⟩ | ⟨_, h1⟩
          · exact ⟨(T.conts h h2).1, fun _ h => by cases h⟩
          · exact T.conts h1 h2 }

/-! ## Lifetimes -/

theorem LiveOK.congr (h : LiveOK k st ks)
    (e : ∀ id, scopes id k' + scopesK id ks' = scopes id k + scopesK id ks) :
    LiveOK k' st ks' := by
  intro id; rw [e id]; exact h id

theorem LiveOK.push (h : LiveOK k st ks) :
    LiveOK (.scopeF st.length :: k) (st ++ [⟨a, false, some v⟩]) ks := by
  intro id
  obtain ⟨h1, h2⟩ := h id
  simp only [scopes]
  by_cases e : st.length = id
  · subst e
    have : ¬ 0 < scopes st.length k + scopesK st.length ks := by
      intro hp; obtain ⟨t, w, hw⟩ := h2 hp; simp at hw
    simp only [ite_true]
    exact ⟨by omega, fun _ => ⟨a, v, get_last⟩⟩
  · simp only [ite_eq_right e, Nat.zero_add]
    exact ⟨h1, fun hp => by obtain ⟨t, w, hw⟩ := h2 hp; exact ⟨t, w, get_append hw⟩⟩

theorem LiveOK.push_heap (h : LiveOK k st ks) : LiveOK k (st ++ [c]) ks := by
  intro id
  obtain ⟨h1, h2⟩ := h id
  exact ⟨h1, fun hp => by obtain ⟨t, w, hw⟩ := h2 hp; exact ⟨t, w, get_append hw⟩⟩

theorem LiveOK.set (h : LiveOK k st ks) (hc : st[i]? = some ⟨tag, heap, some w⟩) (v : Val) :
    LiveOK k (st.set i ⟨tag, heap, some v⟩) ks := by
  intro id
  obtain ⟨h1, h2⟩ := h id
  refine ⟨h1, fun hp => ?_⟩
  obtain ⟨t, x, hx⟩ := h2 hp
  by_cases e : i = id
  · subst e
    rw [hc] at hx
    simp only [Option.some.injEq, Cell.mk.injEq] at hx
    obtain ⟨_, rfl, _⟩ := hx
    exact ⟨tag, v, get_set_self hc⟩
  · exact ⟨t, x, by rw [List.getElem?_set_ne e]; exact hx⟩

theorem kill_ne {i j : Id} (e : i ≠ j) : (kill st i)[j]? = st[j]? := by
  unfold kill; split
  · rfl
  · rw [List.getElem?_set_ne e]

theorem LiveOK.pop (h : LiveOK (.scopeF i :: k) st ks) : LiveOK k (kill st i) ks := by
  intro id
  obtain ⟨h1, h2⟩ := h id
  simp only [scopes] at h1 h2
  by_cases e : i = id
  · simp only [ite_eq_left e] at h1 h2
    exact ⟨by omega, fun hp => by omega⟩
  · simp only [ite_eq_right e, Nat.zero_add] at h1 h2
    exact ⟨h1, fun hp => by rw [kill_ne e]; exact h2 hp⟩

theorem LiveOK.free (h : LiveOK k st ks) (hc : st[i]? = some ⟨tag, true, w⟩) :
    LiveOK k (kill st i) ks := by
  intro id
  obtain ⟨h1, h2⟩ := h id
  refine ⟨h1, fun hp => ?_⟩
  have h3 := h2 hp
  have e : i ≠ id := by
    rintro rfl
    obtain ⟨t, x, hx⟩ := h3
    rw [hc] at hx; simp at hx
  rw [kill_ne e]; exact h3

/-! ## The parts of a state besides its mode -/

structure Parts (S : Sigs) (F : List FnDef) (t₀ : Ty) (W : World) (s : State)
    (t : Ty) (Lo : List Id) (Mo : List Mark) (L : List Id) (M : List Mark) : Prop where
  T : TablesOK S F W s.store s.hs s.ks
  live : LiveOK s.stk s.store s.ks
  K : KT S F W (.top t₀) s.stk t Lo Mo L M

theorem Parts.closed (P : Parts S F t₀ W s t Lo Mo L M) : Closed W L M :=
  P.K.closed P.T.closedH ⟨fun _ h => (by cases h), fun _ h => (by cases h)⟩

/-- Entering the scope of a new local. -/
theorem Parts.enter (P : Parts S F t₀ W s t Lo Mo L M) (hv : VT S F W L M v a)
    (c : Ctx) (x : Name) (e : Exp) :
    Parts S F t₀ (W.cell ⟨a, L, M⟩) (enter s c x a v e) t Lo Mo (s.store.length :: L) M where
  T := P.T.push_cell P.closed hv false
  live := P.live.push
  K := .scopeF (P.K.mono World.le_cell) (P.T.nc ▸ get_last) rfl rfl

theorem EnvOK.upd {id : Id} {c : CInfo} (h : EnvOK W L env Γ) (hid : id ∈ L') (hl : L ⊆ L')
    (hc : W.cells[id]? = some c) : EnvOK W L' (upd env x id) (upd Γ x c.ty) := by
  intro y t hy
  simp only [GammaCore.upd] at hy ⊢
  split at hy
  · rename_i e
    simp only [ite_eq_left e]
    exact ⟨id, c, rfl, hid, hc, by simpa using hy⟩
  · rename_i e
    simp only [ite_eq_right e]
    obtain ⟨i, c', h1, h2, h3⟩ := h y t hy
    exact ⟨i, c', h1, hl h2, h3⟩

/-- The locals of code that has just entered the scope of a new one. -/
theorem Parts.locals (P : Parts S F t₀ W s t Lo Mo L M) (h : EnvOK W L' env Γ) (hl : L' ⊆ L) :
    EnvOK (W.cell ⟨a, L, M⟩) (s.store.length :: L) (upd env x s.store.length) (upd Γ x a) :=
  EnvOK.upd (c := ⟨a, L, M⟩) (h.mono World.le_cell hl) (List.mem_cons_self ..)
    (fun _ h => List.mem_cons_of_mem _ h) (P.T.nc ▸ get_last)

/-- A local in sight can be read. -/
theorem Parts.read (P : Parts S F t₀ W s t Lo Mo L M) (h : EnvOK W L c.env Γ)
    (hx : Γ x = some a) : ∃ id i v, c.env x = some id ∧ id ∈ L ∧ W.cells[id]? = some i ∧
      i.ty = a ∧ s.store[id]? = some ⟨a, false, some v⟩ ∧ GammaCore.read s.store c x = some v ∧
      VT S F W i.L i.M v a ∧ VT S F W L M v a := by
  obtain ⟨id, i, h1, h2, h3, h4⟩ := h x a hx
  obtain ⟨tag, v, h5⟩ := (P.live id).2 (Nat.lt_of_lt_of_le (P.K.open rfl h2) (Nat.le_add_right ..))
  obtain ⟨h6, h7⟩ := P.T.store h5 h3
  simp only at h6
  subst h4; subst h6
  obtain ⟨i', h8, h9, h10⟩ := P.closed.cells id h2
  obtain rfl : i = i' := by simpa [h3] using h8
  exact ⟨id, i, v, h1, h2, h3, rfl, h5, by simp [GammaCore.read, h1, h5], h7 v rfl,
    (h7 v rfl).mono .refl h9 h10⟩

theorem Parts.handler (P : Parts S F t₀ W s t Lo Mo L M) (hm : m ∈ M) (hh : W.hs[m]? = some h) :
    ∃ r, s.hs[m]? = some r ∧ HandlerOK S F W r h ∧ h.L ⊆ L ∧ h.M ⊆ M := by
  obtain ⟨r, hr⟩ := get_of_len P.T.nh hh
  obtain ⟨h', h1, h2, h3⟩ := P.closed.hs m hm
  obtain rfl : h = h' := by simpa [hh] using h1
  exact ⟨r, hr, P.T.handlers hr hh, h2, h3⟩

/-! ## Steps -/

/-- What is claimed of the outcome of a step. -/
def ResOK (S : Sigs) (F : List FnDef) (t₀ : Ty) : Res → Prop
  | .next s => Inv S F t₀ s
  | .done v => ∃ W, VT S F W [] [] v t₀
  | .trap _ => True
  | .stuck _ => False

theorem Parts.ret (P : Parts S F t₀ W s t Lo Mo L M) (hm : s.mode = .ret v)
    (hv : VT S F W Lo Mo v t) : Inv S F t₀ s :=
  ⟨W, P.T, P.live, by rw [hm]; exact ⟨_, _, _, _, _, P.K, hv⟩⟩

theorem Parts.eval (P : Parts S F t₀ W s t Lo Mo L M) (hm : s.mode = .eval c e)
    (h : HasTy S F Γ Γo D C e t) (hc : CtxOK W L M c Γ D C) (ho : HoleOK W Lo Mo c Γo D t) :
    Inv S F t₀ s :=
  ⟨W, P.T, P.live, by rw [hm]; exact ⟨_, _, _, _, _, _, _, _, _, P.K, h, hc, ho⟩⟩

theorem Parts.unw (P : Parts S F t₀ W s t Lo Mo L M) (hm : s.mode = .unw a)
    (ha : ActOK S F W M (hasBase s.stk) a) : Inv S F t₀ s :=
  ⟨W, P.T, P.live, by rw [hm]; exact ⟨_, _, _, _, _, P.K, ha⟩⟩

theorem HoleOK.fc (h : t.fc = true) : HoleOK W L M c Γ D t := by
  intro h'; rw [h] at h'; cases h'

theorem CurOK.none : CurOK W M cur none := fun _ h => by cases h
theorem LblOK.none : LblOK W M lbl (fun _ => none) := fun _ _ h => by cases h

theorem CtxOK.exits (h : CtxOK W L M c Γ D C) : CtxOK W L M c Γ D .none :=
  ⟨h.env, h.ev, CurOK.none, LblOK.none⟩

/-- Puts the frames of a suspended fiber back, on a stack that takes what they give. -/
theorem Parts.splice (P : Parts S F t₀ W s t Lo Mo L M) (hk : s.ks[i]? = some ⟨m, some seg⟩)
    (hh : W.hs[m]? = some h)
    (hK : ∀ Lo Mo, KT S F W (.top t₀) k h.ty Lo Mo h.L (m :: h.M))
    (hs : ∀ id, scopes id k = scopes id s.stk) (md : Mode) :
    ∃ x Lo' Mo' L' M', W.ks[i]? = some x ∧
      Parts S F t₀ W { s with mode := md, stk := seg ++ k, ks := consume s.ks i }
        x.res Lo' Mo' L' M' := by
  obtain ⟨x, hx⟩ := get_of_len P.T.nk.symm hk
  obtain ⟨h1, h2⟩ := P.T.conts hk hx
  obtain ⟨h', Lo', Mo', L', M', h3, _, h5⟩ := h2 seg rfl
  simp only at h1
  subst h1
  obtain rfl : h = h' := by simpa [hh] using h3
  refine ⟨x, Lo', Mo', L', M', hx, P.T.consume i, P.live.congr fun id => ?_, h5.append hK⟩
  simp only [scopes_append, hs, scopesK_consume id s.ks i _ _ hk]
  omega

theorem performOp_ok (hF : ProgOK S F) (P : Parts S F t₀ W s (S e op).res Lo Mo L M)
    (hev : EvOK W M c.ev D) (he : e ∈ D) (hv : VT S F W L M v (S e op).arg) :
    ResOK S F t₀ (performOp S s c e op v) := by
  obtain ⟨m, h, h1, h2, h3, h4⟩ := hev e he
  obtain ⟨r, h5, ⟨h6, h7, hh⟩, hl, hm⟩ := P.handler h2 h3
  obtain ⟨Γ, D', Λ, h8, h9, h9', h10⟩ := hh e h4
  have h10 := h10 op
  have hcur : ∀ b, CurOK W M (some m) (some ⟨h.ty, b⟩) := by
    intro b c hc; cases hc; exact ⟨m, h, rfl, h2, h3, rfl⟩
  obtain ⟨hw1, hw2⟩ := hF.sigs e op
  unfold performOp
  simp only [h1, h5]
  cases hkind : (S e op).kind with
  | fn =>
    simp only [hkind] at h10 ⊢
    exact (P.enter hv _ _ _).eval rfl h10
      ⟨P.locals h8 hl, h9.mono World.le_cell hm, CurOK.none, LblOK.none⟩ (.fc hw1)
  | esc =>
    simp only [hkind] at h10 ⊢
    exact (P.enter hv _ _ _).eval rfl h10
      ⟨P.locals h8 hl, h9.mono World.le_cell hm, (hcur _).mono World.le_cell (fun _ h => h),
        h9'.mono World.le_cell hm⟩ (.fc hw1)
  | ctl =>
    simp only [hkind] at h10 ⊢
    obtain ⟨⟨seg, k⟩, hsp⟩ := P.K.split_some rfl h2
    simp only [hsp]
    split
    · trivial
    split
    · trivial
    · rename_i hu
      obtain ⟨k', rfl, hstk⟩ := split_eq hsp
      obtain ⟨i, Lo', Mo', q1, q2, q3, q4⟩ := P.K.split seg k' hstk (by simpa using hu)
      obtain rfl : h = i := by simpa [h3] using q1
      have P1 : Parts S F t₀ (W.cont ⟨m, (S e op).res⟩)
          { s with stk := .withF m :: k', ks := s.ks ++ [⟨m, some seg⟩] }
          h.ty [] [] h.L (m :: h.M) :=
        { T := P.T.push_cont ⟨rfl, fun seg' e => by
            cases e; exact ⟨h, Lo, Mo, L, M, h3, h7, q4⟩⟩
          live := P.live.congr fun id => by
            simp only [scopesK_append, hstk, scopes_append, scopesK, scopes]; omega
          K := (KT.withF q3 h3 h7).mono World.le_cont }
      have P2 := P1.enter ((hv.mono World.le_cont (fun _ h => h) (fun _ h => h)).anywhere (hw2 hkind))
        { r.ctx with cur := some m } r.p (r.clause op)
      have hks : VT S F ((W.cont ⟨m, (S e op).res⟩).cell ⟨(S e op).arg, h.L, m :: h.M⟩)
          (s.store.length :: h.L) (m :: h.M) (.cont s.ks.length) (.cont (S e op).res) :=
        ⟨⟨m, (S e op).res⟩, by rw [← P.T.nk]; exact get_last, rfl⟩
      have P3 := P2.enter hks
        { r.ctx with cur := some m, env := upd r.ctx.env r.p s.store.length } r.k (r.clause op)
      have E2 := P1.locals (x := r.p) (a := (S e op).arg)
        (h8.mono World.le_cont (fun _ h => h)) (fun _ h => h)
      refine P3.eval rfl h10 ⟨P2.locals E2 (fun _ h => h), ?_, ?_, ?_⟩ (.fc h7)
      · exact ((h9.mono World.le_cont (fun _ h => List.mem_cons_of_mem _ h)).mono World.le_cell
          (fun _ h => h)).mono World.le_cell (fun _ h => h)
      · intro c hc; cases hc
        exact ⟨m, h, rfl, List.mem_cons_self .., h3, rfl⟩
      · exact ((h9'.mono World.le_cont (fun _ h => List.mem_cons_of_mem _ h)).mono World.le_cell
          (fun _ h => h)).mono World.le_cell (fun _ h => h)

theorem handle_ok {p k : Name} {clause : Op → Exp} {body : Exp} (P : Parts S F t₀ W s t Lo Mo L M)
    (hc : CtxOK W L M c Γ D C) (hfc : t.fc = true)
    (h1 : ∀ op, let Γp := upd Γ p (S e op).arg
      let Γk := upd Γp k (.cont (S e op).res)
      match (S e op).kind with
      | .fn => HasTy S F Γp Γp D .none (clause op) (S e op).res
      | .esc => HasTy S F Γp Γp D ⟨some ⟨t, false⟩, C.labels⟩ (clause op) (S e op).res
      | .ctl => HasTy S F Γk Γk D ⟨some ⟨t, true⟩, C.labels⟩ (clause op) t)
    (h2 : HasTy S F Γ Γ (e :: D) C body t) :
    ResOK S F t₀ (evalStep S F s c (.handle e t p k clause body)) := by
  have T' := P.T.push_handler (r := ⟨some e, p, k, clause, c⟩) (e := some e) (t := t) P.closed
    ⟨rfl, hfc, fun e' he' => by
      cases he'; exact ⟨Γ, D, C.labels, hc.env, hc.ev, hc.lbl, h1⟩⟩
  have hget : (W.handler ⟨some e, t, L, M⟩).hs[s.hs.length]? = some ⟨some e, t, L, M⟩ :=
    P.T.nh ▸ get_last
  refine Parts.eval (W := W.handler ⟨some e, t, L, M⟩) (Lo := []) (Mo := [])
    (M := s.hs.length :: M)
    ⟨T', P.live, .withF (h := ⟨some e, t, L, M⟩) (P.K.mono World.le_handler) hget hfc⟩ rfl h2 ?_ (.fc hfc)
  refine ⟨hc.env.mono World.le_handler (fun _ h => h), ?_,
    hc.cur.mono World.le_handler (fun _ h => List.mem_cons_of_mem _ h),
    hc.lbl.mono World.le_handler (fun _ h => List.mem_cons_of_mem _ h)⟩
  intro e' he'
  simp only [upd]
  split
  · rename_i q
    exact ⟨_, _, rfl, List.mem_cons_self .., hget, by rw [q]⟩
  · rename_i q
    exact (hc.ev.mono World.le_handler (fun _ h => List.mem_cons_of_mem _ h)) e'
      ((List.mem_cons.1 he').resolve_left q)

theorem label_ok (P : Parts S F t₀ W s t Lo Mo L M) (hc : CtxOK W L M c Γ D C)
    (hfc : t.fc = true) (h : HasTy S F Γ Γ D ⟨C.clause, upd C.labels l t⟩ body t) :
    ResOK S F t₀ (evalStep S F s c (.label l t body)) := by
  have T' := P.T.push_handler (r := ⟨none, "", "", fun _ => .trap, c⟩) (e := none) (t := t)
    P.closed ⟨rfl, hfc, fun e' he' => by cases he'⟩
  have hget : (W.handler ⟨none, t, L, M⟩).hs[s.hs.length]? = some ⟨none, t, L, M⟩ :=
    P.T.nh ▸ get_last
  refine Parts.eval (W := W.handler ⟨none, t, L, M⟩) (Lo := []) (Mo := [])
    (M := s.hs.length :: M)
    ⟨T', P.live, .withF (h := ⟨none, t, L, M⟩) (P.K.mono World.le_handler) hget hfc⟩ rfl h ?_ (.fc hfc)
  have up : M ⊆ s.hs.length :: M := fun _ h => List.mem_cons_of_mem _ h
  refine ⟨hc.env.mono World.le_handler (fun _ h => h), hc.ev.mono World.le_handler up,
    hc.cur.mono World.le_handler up, ?_⟩
  intro l' t' hl
  simp only [upd] at hl ⊢
  split at hl
  · rename_i q
    cases hl
    simp only [q, ite_true]
    exact ⟨_, _, rfl, List.mem_cons_self .., hget, rfl⟩
  · rename_i q
    simp only [ite_eq_right q]
    exact (hc.lbl.mono World.le_handler up) l' t' hl

theorem evalStep_ok (hF : ProgOK S F) (P : Parts S F t₀ W s t Lo Mo L M)
    (hm : s.mode = .eval c e) (h : HasTy S F Γ Γo D C e t) (hc : CtxOK W L M c Γ D C)
    (ho : HoleOK W Lo Mo c Γo D t) : ResOK S F t₀ (evalStep S F s c e) := by
  have retP : ∀ v, Parts S F t₀ W { s with mode := .ret v } t Lo Mo L M :=
    fun v => ⟨P.T, P.live, P.K⟩
  cases h with
  | unit => exact (retP _).ret rfl trivial
  | bool => exact (retP _).ret rfl trivial
  | int => exact (retP _).ret rfl trivial
  | var hx hx' =>
    obtain ⟨id, i, v, h1, h2, h3, h4, h5, h6, h7, h8⟩ := P.read hc.env hx
    simp only [evalStep, h6]
    refine (retP _).ret rfl ?_
    cases hfc : t.fc with
    | true => exact h7.anywhere hfc
    | false =>
      obtain ⟨q1, q2, q3⟩ := ho hfc
      obtain ⟨id', i', r1, r2, r3, r4⟩ := q1 _ _ (hx' hfc)
      obtain rfl : id = id' := by simpa [h1] using r1
      obtain ⟨i'', s1, s2, s3⟩ := q3.cells id r2
      obtain rfl : i = i'' := by simpa [h3] using s1
      exact h7.mono .refl s2 s3
  | add hx hy =>
    obtain ⟨_, _, v, _, _, _, _, _, h6, _, h8⟩ := P.read hc.env hx
    obtain ⟨_, _, w, _, _, _, _, _, g6, _, g8⟩ := P.read hc.env hy
    cases v <;> simp only [VT] at h8
    cases w <;> simp only [VT] at g8
    simp only [evalStep, h6, g6]
    exact (retP _).ret rfl trivial
  | lt hx hy =>
    obtain ⟨_, _, v, _, _, _, _, _, h6, _, h8⟩ := P.read hc.env hx
    obtain ⟨_, _, w, _, _, _, _, _, g6, _, g8⟩ := P.read hc.env hy
    cases v <;> simp only [VT] at h8
    cases w <;> simp only [VT] at g8
    simp only [evalStep, h6, g6]
    exact (retP _).ret rfl trivial
  | fnref hf => exact (retP _).ret rfl ⟨_, hf, rfl, rfl, fun _ h => h⟩
  | widen hx hes =>
    obtain ⟨_, _, v, _, _, _, _, _, h6, _, h8⟩ := P.read hc.env hx
    simp only [evalStep, h6]
    refine (retP _).ret rfl ?_
    cases v <;> simp only [VT] at h8 ⊢
    obtain ⟨d, q1, q2, q3, q4⟩ := h8
    exact ⟨d, q1, q2, q3, fun _ h => hes (q4 h)⟩
  | lam hb hfc =>
    obtain ⟨q1, q2, _⟩ := ho rfl
    exact (retP _).ret rfl ⟨rfl, rfl, hfc, _, _, q1, q2, hb⟩
  | letE h1 h2 =>
    rename_i e₁ a x body
    have P' : Parts S F t₀ W { s with mode := .eval c e₁, stk := .letF x a body c :: s.stk }
        _ L M L M := ⟨P.T, P.live, .letF P.K h2 hc ho⟩
    exact P'.eval rfl h1 hc fun _ => ⟨hc.env, hc.ev, P.closed⟩
  | assign hx hy hfc =>
    obtain ⟨id, i, v, h1, h2, h3, h4, h5, h6, h7, h8⟩ := P.read hc.env hx
    obtain ⟨_, _, w, _, _, _, _, _, g6, _, g8⟩ := P.read hc.env hy
    simp only [evalStep, h1, h6, g6, h5]
    refine Parts.ret (W := W) (t := .unit) (Lo := Lo) (Mo := Mo) (L := L) (M := M)
      ⟨P.T.set h5 _ ?_, P.live.set h5 w, P.K⟩ rfl trivial
    intro c' v' hc' hv'
    obtain rfl : w = v' := by simpa using hv'
    obtain rfl : i = c' := by simpa [h3] using hc'
    subst h4
    exact g8.anywhere hfc
  | ite hx h1 h2 =>
    obtain ⟨_, _, v, _, _, _, _, _, h6, _, h8⟩ := P.read hc.env hx
    cases v <;> simp only [VT] at h8
    simp only [evalStep, h6]
    refine Parts.eval (W := W) ⟨P.T, P.live, P.K⟩ rfl ?_ hc ho
    split
    · exact h1
    · exact h2
  | addr hx =>
    obtain ⟨id, _, _, h1, _⟩ := P.read hc.env hx
    simp only [evalStep, h1]
    exact (retP _).ret rfl trivial
  | cast hx =>
    obtain ⟨_, _, v, _, _, _, _, _, h6, _, h8⟩ := P.read hc.env hx
    cases v <;> simp only [VT] at h8
    simp only [evalStep, h6]
    exact (retP _).ret rfl trivial
  | load hx hfc =>
    obtain ⟨_, _, v, _, _, _, _, _, h6, _, h8⟩ := P.read hc.env hx
    cases v <;> simp only [VT] at h8
    simp only [evalStep, h6]
    split
    · rename_i tag heap w hw
      split
      · rename_i e; subst e
        obtain ⟨i, hi⟩ := get_of_len P.T.nc.symm hw
        obtain ⟨q1, q2⟩ := P.T.store hw hi
        simp only at q1; subst q1
        exact (retP _).ret rfl ((q2 w rfl).anywhere hfc)
      · trivial
    · trivial
  | store hx hy hfc =>
    obtain ⟨_, _, v, _, _, _, _, _, h6, _, h8⟩ := P.read hc.env hx
    obtain ⟨_, _, w, _, _, _, _, _, g6, _, g8⟩ := P.read hc.env hy
    cases v <;> simp only [VT] at h8
    simp only [evalStep, h6, g6]
    split
    · rename_i tag heap old hw
      split
      · rename_i e; subst e
        refine Parts.ret (W := W) (t := .unit) (Lo := Lo) (Mo := Mo) (L := L) (M := M)
          ⟨P.T.set hw _ ?_, P.live.set hw w, P.K⟩ rfl trivial
        intro c' v' hc' hv'
        obtain rfl : w = v' := by simpa using hv'
        have q1 := (P.T.store hw hc').1
        simp only at q1; subst q1
        exact g8.anywhere hfc
      · trivial
    · trivial
  | new hx hfc =>
    obtain ⟨_, _, v, _, _, _, _, _, h6, _, h8⟩ := P.read hc.env hx
    simp only [evalStep, h6]
    refine Parts.ret (Lo := Lo) (Mo := Mo) (L := L) (M := M) (t := .ptr _)
      ⟨P.T.push_cell (L := []) (M := []) ⟨fun _ h => (by cases h), fun _ h => (by cases h)⟩
        (h8.anywhere hfc) true, P.live.push_heap, P.K.mono World.le_cell⟩ rfl trivial
  | free hx =>
    obtain ⟨_, _, v, _, _, _, _, _, h6, _, h8⟩ := P.read hc.env hx
    cases v <;> simp only [VT] at h8
    simp only [evalStep, h6]
    split
    · rename_i hw
      exact Parts.ret (W := W) ⟨P.T.kill _, P.live.free hw, P.K⟩ rfl trivial
    · trivial
  | callP hf hx hes =>
    obtain ⟨_, _, v, _, _, _, _, _, h6, _, h8⟩ := P.read hc.env hf
    obtain ⟨_, _, w, _, _, _, _, _, g6, _, g8⟩ := P.read hc.env hx
    cases v <;> simp only [VT] at h8
    obtain ⟨d, q1, rfl, rfl, q4⟩ := h8
    simp only [evalStep, h6, g6, q1]
    obtain ⟨r1, r2⟩ := hF.fns _ d q1
    refine (P.enter g8 _ _ _).eval rfl r2 ⟨P.locals (L' := []) (Γ := fun _ => none) (fun _ _ h => by cases h)
      (fun _ h => by cases h), ?_, CurOK.none, LblOK.none⟩ (.fc r1)
    refine EvOK.mono (W := W) (M := M) (fun e he => ?_) World.le_cell (fun _ h => h)
    simp only [ite_eq_left he]
    exact hc.ev e (hes (q4 he))
  | callC hf hx hes =>
    obtain ⟨_, _, v, _, _, _, _, _, h6, _, h8⟩ := P.read hc.env hf
    obtain ⟨_, _, w, _, _, _, _, _, g6, _, g8⟩ := P.read hc.env hx
    cases v <;> simp only [VT] at h8
    rename_i d _
    obtain ⟨rfl, rfl, q3, Γ', D', q4, q5, q6⟩ := h8
    simp only [evalStep, h6, g6]
    refine (P.enter g8 _ _ _).eval rfl q6 ⟨P.locals q4 (fun _ h => h), ?_, CurOK.none, LblOK.none⟩ (.fc q3)
    refine EvOK.mono (W := W) (M := M) ?_ World.le_cell (fun _ h => h)
    intro e he
    simp only
    split
    · rename_i h; exact hc.ev e (hes h)
    · rename_i h; exact q5 e ((List.mem_append.1 he).resolve_left h)
  | perform he hx =>
    obtain ⟨_, _, v, _, _, _, _, _, h6, _, h8⟩ := P.read hc.env hx
    simp only [evalStep, h6]
    exact performOp_ok hF P hc.ev he h8
  | handle hfc h1 h2 h3 h4 =>
    refine handle_ok P hc hfc (fun op => ?_) h4
    cases hk : (S _ op).kind with
    | fn => exact h1 op hk
    | esc => exact h2 op hk
    | ctl => exact h3 op hk
  | loop h1 h2 =>
    exact Parts.eval (W := W) (Lo := []) (Mo := []) ⟨P.T, P.live, .testF P.K h1 h2 hc⟩ rfl h1 hc
      (.fc rfl)
  | label hfc h => exact label_ok P hc hfc h
  | leave hl hx =>
    obtain ⟨_, _, v, _, _, _, _, _, h6, _, h8⟩ := P.read hc.env hx
    obtain ⟨m, h, q1, q2, q3, q4⟩ := hc.lbl _ _ hl
    obtain ⟨_, _, hh, _⟩ := P.handler q2 q3
    simp only [evalStep, q1, h6]
    rw [← q4] at h8
    exact Parts.unw (W := W) ⟨P.T, P.live, P.K⟩ rfl ⟨q2, h, q3, hh.2.1, h8.anywhere hh.2.1⟩
  | defer h1 h2 =>
    exact Parts.eval (W := W)
      ⟨P.T, P.live, .deferF P.K h1 hc.exits⟩ rfl h2 hc ho
  | brk hC hx =>
    obtain ⟨_, _, v, _, _, _, _, _, h6, _, h8⟩ := P.read hc.env hx
    obtain ⟨m, h, q1, q2, q3, q4⟩ := hc.cur _ hC
    obtain ⟨_, _, hh, _⟩ := P.handler q2 q3
    simp only [evalStep, q1, h6]
    rw [← q4] at h8
    exact Parts.unw (W := W) ⟨P.T, P.live, P.K⟩ rfl ⟨q2, h, q3, hh.2.1, h8.anywhere hh.2.1⟩
  | resume hC hctl hk hx hfc =>
    obtain ⟨_, _, v, _, _, _, _, _, h6, _, h8⟩ := P.read hc.env hk
    obtain ⟨_, _, w, _, _, _, _, _, g6, _, g8⟩ := P.read hc.env hx
    obtain ⟨m, h, q1, q2, q3, q4⟩ := hc.cur _ hC
    cases v <;> simp only [VT] at h8
    obtain ⟨i, r1, rfl⟩ := h8
    simp only [evalStep, q1, h6, g6]
    exact Parts.unw (W := W) ⟨P.T, P.live, P.K⟩ rfl ⟨q2, i, r1, hfc, g8.anywhere hfc⟩
  | cancel hC hctl hk =>
    obtain ⟨_, _, v, _, _, _, _, _, h6, _, h8⟩ := P.read hc.env hk
    obtain ⟨m, h, q1, q2, q3, q4⟩ := hc.cur _ hC
    cases v <;> simp only [VT] at h8
    obtain ⟨i, r1, _⟩ := h8
    obtain ⟨x, hx⟩ := get_of_len P.T.nk r1
    obtain ⟨_, _, hh, hl, hM⟩ := P.handler q2 q3
    simp only [evalStep, q1, h6, hx]
    obtain ⟨m', seg⟩ := x
    cases seg with
    | none => trivial
    | some seg =>
      simp only
      split
      · rename_i e; subst e
        obtain ⟨_, _, _, _, _, _, P'⟩ := P.splice hx q3
          (fun _ _ => .baseF P.K q3 hh.2.1 hl hM q2) (fun _ => rfl) (.unw .base)
        exact P'.unw rfl (hasBase_append (by simp [hasBase, Frame.isBase]))
      · trivial
  | trap => trivial

theorem retStep_ok (P : Parts S F t₀ W s t Lo Mo L M) (hv : VT S F W Lo Mo v t) :
    ResOK S F t₀ (retStep s v) := by
  obtain ⟨md, stk, store, hs, ks, nd, nr⟩ := s
  obtain ⟨T, live, K⟩ := P
  simp only at T live K
  cases K with
  | nil hfc => exact ⟨W, hv.anywhere hfc⟩
  | letF K h1 h2 h3 =>
    have P' := Parts.mk (s := ⟨md, _, store, hs, ks, nd, nr⟩) T (by exact live) K
    refine (P'.enter hv _ _ _).eval rfl h1 ⟨P'.locals h2.env (fun _ h => h),
      h2.ev.mono World.le_cell (fun _ h => h), h2.cur.mono World.le_cell (fun _ h => h),
      h2.lbl.mono World.le_cell (fun _ h => h)⟩ ?_
    intro hfc
    obtain ⟨q1, q2, q3⟩ := h3 hfc
    refine ⟨?_, q2.mono World.le_cell (fun _ h => h), q3.mono World.le_cell⟩
    intro y t' hy
    simp only [erase] at hy
    split at hy
    · cases hy
    · rename_i e
      simp only [upd, ite_eq_right e]
      exact q1.mono World.le_cell (fun _ h => h) y t' hy
  | scopeF K h1 h2 h3 =>
    subst h2; subst h3
    exact Parts.ret (W := W) ⟨T.kill _, live.pop, K⟩ rfl hv
  | deferF K h1 h2 =>
    exact Parts.eval (W := W) (Lo := []) (Mo := []) ⟨T, live, .retF K hv⟩ rfl h1 h2 (.fc rfl)
  | retF K h1 => exact Parts.ret (W := W) ⟨T, live, K⟩ rfl h1
  | withF K h1 h2 =>
    simp only [retStep]
    split
    · trivial
    · exact Parts.ret (W := W) ⟨T, live, K⟩ rfl (hv.anywhere h2)
  | testF K h1 h2 h3 =>
    cases v <;> simp only [VT] at hv
    rename_i b
    cases b with
    | true => exact Parts.eval (W := W) (Lo := []) (Mo := []) ⟨T, live, .againF K h1 h2 h3⟩ rfl h2 h3 (.fc rfl)
    | false => exact Parts.ret (W := W) ⟨T, live, K⟩ rfl trivial
  | againF K h1 h2 h3 =>
    exact Parts.eval (W := W) ⟨T, live, K⟩ rfl (HasTy.loop (Γₒ := fun _ => none) h1 h2) h3 (.fc rfl)
  | unwF K h1 => exact Parts.unw (W := W) ⟨T, live, K⟩ rfl h1
  | baseF K h1 h2 h3 h4 h5 => exact Parts.ret (W := W) ⟨T, live, K⟩ rfl trivial

theorem passWith_ok {h : HInfo} (P : Parts S F t₀ W s t Lo Mo L M) (hs : s.stk = .withF n :: k)
    (K : KT S F W (.top t₀) k h.ty Lo' Mo' h.L h.M) (hh : W.hs[n]? = some h)
    (hfc : h.ty.fc = true) (ha : ActOK S F W (n :: h.M) (hasBase k) a)
    (ha' : ActOK S F W h.M (hasBase k) a) : ResOK S F t₀ (passWith s a n k) := by
  unfold passWith
  split
  · rename_i i seg hn
    have hb : hasBase k → hasBase (.withF n :: k) := fun h => hasBase_append (s := [.withF n]) h
    have K' : ∀ Lo Mo, KT S F W (.top t₀) (.baseF n :: .unwF none a :: .withF n :: k)
        h.ty Lo Mo h.L (n :: h.M) := fun _ _ =>
      .baseF (.unwF (.withF (Lₒ' := []) (Mₒ' := []) K hh hfc) (ha.mono .refl (fun _ h => h) hb) (Lₒ' := []) (Mₒ' := []))
        hh hfc (fun _ h => h) (fun _ h => List.mem_cons_of_mem _ h) (List.mem_cons_self ..)
    obtain ⟨_, _, _, _, _, _, P'⟩ := P.splice (newest_some hn) hh K'
      (fun id => by rw [hs]; rfl) (.unw .base)
    exact P'.unw rfl (hasBase_append (by simp [hasBase, Frame.isBase]))
  · refine Parts.unw (W := W) ⟨P.T, ?_, K⟩ rfl ha'
    exact P.live.congr fun id => by rw [hs]; rfl

theorem unwStep_ok (P : Parts S F t₀ W s t Lo Mo L M)
    (ha : ActOK S F W M (hasBase s.stk) a) : ResOK S F t₀ (unwStep s a) := by
  have P0 := P
  obtain ⟨md, stk, store, hs, ks, nd, nr⟩ := s
  obtain ⟨T, live, K⟩ := P
  simp only at T live K ha
  cases K with
  | nil => cases a with
    | exit | resume => cases ha.1
    | base => simp [ActOK, hasBase] at ha
  | letF K h1 h2 h3 | testF K h1 h2 h3 | againF K h1 h2 h3 =>
    exact Parts.unw (W := W) ⟨T, live, K⟩ rfl ha
  | scopeF K h1 h2 h3 =>
    exact Parts.unw (W := W) ⟨T.kill _, live.pop, K⟩ rfl ha
  | deferF K h1 h2 =>
    exact Parts.eval (W := W) (Lo := []) (Mo := []) ⟨T, live, .unwF K ha⟩ rfl h1 h2 (.fc rfl)
  | retF K h1 => trivial
  | unwF K h1 => trivial
  | baseF K h1 h2 h3 h4 h5 =>
    have hsub : ∀ {x}, x ∈ _ :: _ → x ∈ _ := fun {x} hx =>
      (List.mem_cons.1 hx).elim (fun e => e ▸ h5) (fun h => h4 h)
    cases a with
    | base => exact Parts.ret (W := W) ⟨T, live, K⟩ rfl trivial
    | exit m v => exact Parts.unw (W := W) ⟨T, live, K⟩ rfl ⟨hsub ha.1, ha.2⟩
    | resume m k v => exact Parts.unw (W := W) ⟨T, live, K⟩ rfl ⟨hsub ha.1, ha.2⟩
  | withF K h1 h2 =>
    have hb : ∀ {n k}, hasBase (.withF n :: k) → hasBase k := fun h => by
      simpa [hasBase, Frame.isBase] using h
    have ha1 := ha.mono .refl (fun _ h => h) hb
    cases a with
    | base => exact passWith_ok P0 rfl K h1 h2 ha1 (hb ha)
    | exit m v =>
      obtain ⟨q1, i, q2, q3, q4⟩ := ha
      simp only [unwStep]
      split
      · rename_i e; subst e
        obtain rfl := Option.some.inj (h1.symm.trans q2)
        split
        · trivial
        · exact Parts.ret (W := W) ⟨T, live, K⟩ rfl (q4.anywhere h2)
      · rename_i e
        exact passWith_ok P0 rfl K h1 h2 ha1 ⟨(List.mem_cons.1 q1).resolve_left e, i, q2, q3, q4⟩
    | resume m k v =>
      obtain ⟨q1, i, q2, q3, q4⟩ := ha
      simp only [unwStep]
      split
      · rename_i e; subst e
        obtain ⟨⟨m', seg⟩, hx⟩ := get_of_len T.nk q2
        simp only [hx]
        cases seg with
        | none => trivial
        | some seg =>
          simp only
          split
          · rename_i e; subst e
            obtain ⟨x, _, _, _, _, hi, P'⟩ := P0.splice hx h1
              (fun _ _ => .withF K h1 h2) (fun _ => rfl) (.ret v)
            obtain rfl := Option.some.inj (q2.symm.trans hi)
            exact P'.ret rfl (q4.anywhere q3)
          · trivial
      · rename_i e
        exact passWith_ok P0 rfl K h1 h2 ha1 ⟨(List.mem_cons.1 q1).resolve_left e, i, q2, q3, q4⟩

/-- A step from a state with the invariant is not stuck and keeps it. -/
theorem step_ok (hF : ProgOK S F) (h : Inv S F t₀ s) : ResOK S F t₀ (step S F s) := by
  obtain ⟨W, T, live, m⟩ := h
  unfold step
  split <;> rename_i hm <;> rw [hm] at m
  · obtain ⟨_, _, _, _, _, _, _, _, _, K, h1, h2, h3⟩ := m
    exact evalStep_ok hF ⟨T, live, K⟩ hm h1 h2 h3
  · obtain ⟨_, _, _, _, _, K, h1⟩ := m
    exact retStep_ok ⟨T, live, K⟩ h1
  · obtain ⟨_, _, _, _, _, K, h1⟩ := m
    exact unwStep_ok ⟨T, live, K⟩ h1

theorem run_ok (hF : ProgOK S F) : ∀ n s, Inv S F t₀ s → ResOK S F t₀ (run S F n s)
  | 0, _, h => h
  | n + 1, s, h => by
    have h1 := step_ok hF h
    unfold run
    split
    · rename_i s' e
      rw [e] at h1
      exact run_ok hF n s' h1
    · exact h1

theorem init_ok (h : HasTy S F (fun _ => none) (fun _ => none) [] .none e t₀)
    (hfc : t₀.fc = true) : Inv S F t₀ (init e) := by
  refine ⟨⟨[], [], []⟩, ?_, ?_, ?_⟩
  · constructor <;> simp [init]
  · intro id; simp [init, scopes, scopesK]
  · refine ⟨_, _, [], .none, t₀, [], [], [], [], .nil hfc, h, ⟨?_, ?_, CurOK.none, LblOK.none⟩, .fc hfc⟩
    · intro _ _ h; cases h
    · intro _ h; cases h

/-- **Soundness.** A well-typed program with no effects left to handle is never stuck: after
any number of steps it is still running, has trapped, or has finished with a value of its
type. -/
theorem soundness (hF : ProgOK S F) (h : HasTy S F (fun _ => none) (fun _ => none) [] .none e t₀)
    (hfc : t₀.fc = true) (n : Nat) :
    match run S F n (init e) with
    | .next _ => True
    | .trap _ => True
    | .done v => ∃ W, VT S F W [] [] v t₀
    | .stuck _ => False := by
  have := run_ok hF n _ (init_ok h hfc)
  split <;> simp_all [ResOK]

/-- For instance, a program of type `int` that finishes gives an integer. -/
theorem soundness_int (hF : ProgOK S F)
    (h : HasTy S F (fun _ => none) (fun _ => none) [] .none e .int)
    (hr : run S F n (init e) = .done v) : ∃ i, v = .int i := by
  have := soundness hF h rfl n
  rw [hr] at this
  obtain ⟨_, h⟩ := this
  cases v <;> simp only [VT] at h
  exact ⟨_, rfl⟩

/-! The proof uses Lean's three standard axioms and nothing else: a `sorry` anywhere in it
would show here. -/

/-- info: 'GammaCore.soundness' depends on axioms: [propext, Classical.choice, Quot.sound] -/
#guard_msgs in #print axioms soundness

end GammaCore
