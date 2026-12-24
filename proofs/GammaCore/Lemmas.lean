import GammaCore.Invariant

namespace GammaCore

variable {S : Sigs} {F : List FnDef} {W W' : World}

/-! ## Growing worlds and sets -/

theorem World.Le.refl : W.Le W := ⟨id, id, id⟩

theorem EnvOK.mono (h : EnvOK W L env Γ) (hw : W.Le W') (hl : L ⊆ L') : EnvOK W' L' env Γ := by
  intro x t hx
  obtain ⟨i, c, h1, h2, h3, h4⟩ := h x t hx
  exact ⟨i, c, h1, hl h2, hw.cells h3, h4⟩

theorem EvOK.mono (h : EvOK W M ev D) (hw : W.Le W') (hm : M ⊆ M') : EvOK W' M' ev D := by
  intro e he
  obtain ⟨m, i, h1, h2, h3, h4⟩ := h e he
  exact ⟨m, i, h1, hm h2, hw.hs h3, h4⟩

theorem CurOK.mono (h : CurOK W M cur C) (hw : W.Le W') (hm : M ⊆ M') : CurOK W' M' cur C := by
  intro c hc
  obtain ⟨m, i, h1, h2, h3, h4⟩ := h c hc
  exact ⟨m, i, h1, hm h2, hw.hs h3, h4⟩

theorem LblOK.mono (h : LblOK W M lbl Λ) (hw : W.Le W') (hm : M ⊆ M') : LblOK W' M' lbl Λ := by
  intro l t hl
  obtain ⟨m, i, h1, h2, h3, h4⟩ := h l t hl
  exact ⟨m, i, h1, hm h2, hw.hs h3, h4⟩

theorem CtxOK.mono (h : CtxOK W L M c Γ D C) (hw : W.Le W') (hl : L ⊆ L') (hm : M ⊆ M') :
    CtxOK W' L' M' c Γ D C :=
  ⟨h.env.mono hw hl, h.ev.mono hw hm, h.cur.mono hw hm, h.lbl.mono hw hm⟩

theorem Closed.mono (h : Closed W L M) (hw : W.Le W') : Closed W' L M := by
  constructor
  · intro i hi
    obtain ⟨c, h1, h2⟩ := h.cells i hi
    exact ⟨c, hw.cells h1, h2⟩
  · intro i hi
    obtain ⟨c, h1, h2⟩ := h.hs i hi
    exact ⟨c, hw.hs h1, h2⟩

theorem HoleOK.mono (h : HoleOK W L M c Γ D t) (hw : W.Le W') : HoleOK W' L M c Γ D t := by
  intro ht
  obtain ⟨h1, h2, h3⟩ := h ht
  exact ⟨h1.mono hw (fun _ h => h), h2.mono hw (fun _ h => h), h3.mono hw⟩

theorem VT.mono (h : VT S F W L M v t) (hw : W.Le W') (hl : L ⊆ L') (hm : M ⊆ M') :
    VT S F W' L' M' v t := by
  cases v <;> cases t <;> simp only [VT] at h ⊢ <;> try exact h
  · obtain ⟨h1, h2, h3, Γ, D, h4, h5, h6⟩ := h
    exact ⟨h1, h2, h3, Γ, D, h4.mono hw hl, h5.mono hw hm, h6⟩
  · obtain ⟨i, h1, h2⟩ := h
    exact ⟨i, hw.ks h1, h2⟩

/-- A first-class value is valid anywhere. -/
theorem VT.anywhere (h : VT S F W L M v t) (ht : t.fc = true) : VT S F W L' M' v t := by
  cases v <;> cases t <;> simp only [VT] at h ⊢ <;> try exact h
  simp [Ty.fc] at ht

theorem ActOK.mono (h : ActOK S F W M b a) (hw : W.Le W') (hm : M ⊆ M') (hb : b → b') :
    ActOK S F W' M' b' a := by
  cases a with
  | exit m v =>
    obtain ⟨h1, i, h2, h3, h4⟩ := h
    exact ⟨hm h1, i, hw.hs h2, h3, h4.mono hw (fun _ h => h) (fun _ h => h)⟩
  | resume m k v =>
    obtain ⟨h1, i, h2, h3, h4⟩ := h
    exact ⟨hm h1, i, hw.ks h2, h3, h4.mono hw (fun _ h => h) (fun _ h => h)⟩
  | base => exact hb h

theorem KT.mono (h : KT S F W b k t Lo Mo L M) (hw : W.Le W') : KT S F W' b k t Lo Mo L M := by
  induction h with
  | nil h => exact .nil h
  | letF _ h1 h2 h3 ih => exact .letF ih h1 (h2.mono hw (fun _ h => h) (fun _ h => h)) (h3.mono hw)
  | scopeF _ h1 h2 h3 ih => exact .scopeF ih (hw.cells h1) h2 h3
  | deferF _ h1 h2 ih => exact .deferF ih h1 (h2.mono hw (fun _ h => h) (fun _ h => h))
  | retF _ h1 ih => exact .retF ih (h1.mono hw (fun _ h => h) (fun _ h => h))
  | withF _ h1 h2 ih => exact .withF ih (hw.hs h1) h2
  | testF _ h1 h2 h3 ih => exact .testF ih h1 h2 (h3.mono hw (fun _ h => h) (fun _ h => h))
  | againF _ h1 h2 h3 ih => exact .againF ih h1 h2 (h3.mono hw (fun _ h => h) (fun _ h => h))
  | unwF _ h1 ih => exact .unwF ih (h1.mono hw (fun _ h => h) id)
  | baseF _ h1 h2 h3 h4 h5 ih => exact .baseF ih (hw.hs h1) h2 h3 h4 h5

theorem HandlerOK.mono (h : HandlerOK S F W r i) (hw : W.Le W') : HandlerOK S F W' r i := by
  obtain ⟨h1, h2, h⟩ := h
  refine ⟨h1, h2, fun e he => ?_⟩
  obtain ⟨Γ, D, Λ, h3, h4, h5, h6⟩ := h e he
  exact ⟨Γ, D, Λ, h3.mono hw (fun _ h => h), h4.mono hw (fun _ h => h), h5.mono hw (fun _ h => h), h6⟩

theorem ContOK.mono (h : ContOK S F W r i) (hw : W.Le W') : ContOK S F W' r i := by
  refine ⟨h.1, fun seg hs => ?_⟩
  obtain ⟨x, Lo, Mo, L, M, h1, h2, h3⟩ := h.2 seg hs
  exact ⟨x, Lo, Mo, L, M, hw.hs h1, h2, h3.mono hw⟩

/-! ## Stacks -/

theorem hasBase_append {s k : Stack} (h : hasBase k) : hasBase (s ++ k) := by
  unfold hasBase at *
  rw [List.any_append, h, Bool.or_true]

theorem hasBase_left {s k : Stack} (h : hasBase s) : hasBase (s ++ k) := by
  unfold hasBase at *
  rw [List.any_append, h, Bool.true_or]

theorem KT.closed (h : KT S F W b k t Lo Mo L M)
    (hh : ∀ {i : Nat} {h}, W.hs[i]? = some h → Closed W h.L h.M) (hb : Closed W b.L b.M) :
    Closed W L M := by
  have ext : ∀ {m : Mark} {x : HInfo}, W.hs[m]? = some x → Closed W x.L (m :: x.M) := by
    intro m x hx
    refine ⟨fun i hi => ?_, fun n hn => ?_⟩
    · obtain ⟨c, h1, h2, h3⟩ := (hh hx).cells i hi
      exact ⟨c, h1, h2, fun _ h => List.mem_cons_of_mem _ (h3 h)⟩
    · rcases List.mem_cons.1 hn with rfl | hn
      · exact ⟨x, hx, fun _ h => h, fun _ h => List.mem_cons_of_mem _ h⟩
      · obtain ⟨c, h1, h2, h3⟩ := (hh hx).hs n hn
        exact ⟨c, h1, h2, fun _ h => List.mem_cons_of_mem _ (h3 h)⟩
  induction h with
  | nil => exact hb
  | letF _ _ _ _ ih | deferF _ _ _ ih | retF _ _ ih | unwF _ _ ih | testF _ _ _ _ ih
  | againF _ _ _ _ ih => exact ih
  | scopeF _ h1 h2 h3 ih =>
    subst h2; subst h3
    refine ⟨fun i hi => ?_, fun n hn => ?_⟩
    · rcases List.mem_cons.1 hi with rfl | hi
      · exact ⟨_, h1, fun _ h => List.mem_cons_of_mem _ h, fun _ h => h⟩
      · obtain ⟨c, h1, h2, h3⟩ := ih.cells i hi
        exact ⟨c, h1, fun _ h => List.mem_cons_of_mem _ (h2 h), h3⟩
    · obtain ⟨c, h1, h2, h3⟩ := ih.hs n hn
      exact ⟨c, h1, fun _ h => List.mem_cons_of_mem _ (h2 h), h3⟩
  | withF _ h1 _ _ => exact ext h1
  | baseF _ h1 _ _ _ _ _ => exact ext h1

/-- The frames `s`, which stand on `b`, can stand on any stack that gives what `b` says. -/
theorem KT.append (h : KT S F W b s t Lo Mo L M)
    (hk : ∀ Lo Mo, KT S F W b' k b.ty Lo Mo b.L b.M) : KT S F W b' (s ++ k) t Lo Mo L M := by
  induction h with
  | nil => exact hk _ _
  | letF _ h1 h2 h3 ih => exact .letF ih h1 h2 h3
  | scopeF _ h1 h2 h3 ih => exact .scopeF ih h1 h2 h3
  | deferF _ h1 h2 ih => exact .deferF ih h1 h2
  | retF _ h1 ih => exact .retF ih h1
  | withF _ h1 h2 ih => exact .withF ih h1 h2
  | testF _ h1 h2 h3 ih => exact .testF ih h1 h2 h3
  | againF _ h1 h2 h3 ih => exact .againF ih h1 h2 h3
  | unwF _ h1 ih =>
    exact .unwF ih (h1.mono .refl (fun _ h => h) hasBase_left)
  | baseF _ h1 h2 h3 h4 h5 ih => exact .baseF ih h1 h2 h3 h4 h5

theorem dangling_tail (h : dangling (.unwF n a :: s) = false) : dangling s = false := by
  cases a with
  | base => simp only [dangling, Bool.or_eq_false_iff] at h; exact h.2
  | exit | resume => exact h

theorem ActOK.undangle (h : ActOK S F W M b a) (hd : dangling (.unwF n a :: s) = false) :
    ActOK S F W M (hasBase s) a := by
  cases a with
  | base =>
    simp only [dangling, Bool.or_eq_false_iff, Bool.not_eq_false'] at hd
    exact hd.1
  | exit | resume => exact h

/-- The frames above a `with` stand on what the world says of its handler. -/
theorem KT.split (h : KT S F W b k t Lo Mo L M) :
    ∀ s k', k = s ++ .withF m :: k' → dangling s = false →
    ∃ i Lo' Mo', W.hs[m]? = some i ∧ i.ty.fc = true ∧ KT S F W b k' i.ty Lo' Mo' i.L i.M ∧
      KT S F W (i.on m) s t Lo Mo L M := by
  induction h with
  | nil => intro s k' h; simp at h
  | letF _ h1 h2 h3 ih =>
    intro s k' hs hu
    cases s with
    | nil => simp at hs
    | cons f s =>
      injection hs with e1 e2; subst e1
      obtain ⟨i, a, b, p, q, r, u⟩ := ih s k' e2 hu
      exact ⟨i, a, b, p, q, r, .letF u h1 h2 h3⟩
  | scopeF _ h1 h2 h3 ih =>
    intro s k' hs hu
    cases s with
    | nil => simp at hs
    | cons f s =>
      injection hs with e1 e2; subst e1
      obtain ⟨i, a, b, p, q, r, u⟩ := ih s k' e2 hu
      exact ⟨i, a, b, p, q, r, .scopeF u h1 h2 h3⟩
  | deferF _ h1 h2 ih =>
    intro s k' hs hu
    cases s with
    | nil => simp at hs
    | cons f s =>
      injection hs with e1 e2; subst e1
      obtain ⟨i, a, b, p, q, r, u⟩ := ih s k' e2 hu
      exact ⟨i, a, b, p, q, r, .deferF u h1 h2⟩
  | retF _ h1 ih =>
    intro s k' hs hu
    cases s with
    | nil => simp at hs
    | cons f s =>
      injection hs with e1 e2; subst e1
      obtain ⟨i, a, b, p, q, r, u⟩ := ih s k' e2 hu
      exact ⟨i, a, b, p, q, r, .retF u h1⟩
  | testF _ h1 h2 h3 ih =>
    intro s k' hs hu
    cases s with
    | nil => simp at hs
    | cons f s =>
      injection hs with e1 e2; subst e1
      obtain ⟨i, a, b, p, q, r, u⟩ := ih s k' e2 hu
      exact ⟨i, a, b, p, q, r, .testF u h1 h2 h3⟩
  | againF _ h1 h2 h3 ih =>
    intro s k' hs hu
    cases s with
    | nil => simp at hs
    | cons f s =>
      injection hs with e1 e2; subst e1
      obtain ⟨i, a, b, p, q, r, u⟩ := ih s k' e2 hu
      exact ⟨i, a, b, p, q, r, .againF u h1 h2 h3⟩
  | withF h0 h1 h2 ih =>
    intro s k' hs hu
    cases s with
    | nil =>
      simp only [List.nil_append, List.cons.injEq, Frame.withF.injEq] at hs
      obtain ⟨rfl, rfl⟩ := hs
      exact ⟨_, _, _, h1, h2, h0, .nil h2⟩
    | cons f s =>
      injection hs with e1 e2; subst e1
      obtain ⟨i, a, b, p, q, r, u⟩ := ih s k' e2 hu
      exact ⟨i, a, b, p, q, r, .withF u h1 h2⟩
  | unwF _ h1 ih =>
    intro s k' hs hu
    cases s with
    | nil => simp at hs
    | cons f s =>
      injection hs with e1 e2; subst e1
      obtain ⟨i, a, b, p, q, r, u⟩ := ih s k' e2 (dangling_tail hu)
      exact ⟨i, a, b, p, q, r, .unwF u (h1.undangle hu)⟩
  | baseF _ h1 h2 h3 h4 h5 ih =>
    intro s k' hs hu
    cases s with
    | nil => simp at hs
    | cons f s =>
      injection hs with e1 e2; subst e1
      obtain ⟨i, a, b, p, q, r, u⟩ := ih s k' e2 hu
      exact ⟨i, a, b, p, q, r, .baseF u h1 h2 h3 h4 h5⟩

theorem split_eq : ∀ {k : Stack} {s r}, split m k = some (s, r) →
    ∃ k', r = .withF m :: k' ∧ k = s ++ r := by
  intro k
  induction k with
  | nil => intro s r h; simp [GammaCore.split] at h
  | cons f k ih =>
    intro s r h
    cases f with
    | withF n =>
      simp only [GammaCore.split] at h
      split at h
      · rename_i e; subst e
        simp only [Option.some.injEq, Prod.mk.injEq] at h
        obtain ⟨rfl, rfl⟩ := h
        exact ⟨k, rfl, rfl⟩
      · simp only [Option.map_eq_some_iff, Prod.mk.injEq, Prod.exists] at h
        obtain ⟨a, b, h1, rfl, rfl⟩ := h
        obtain ⟨k', h2, h3⟩ := ih h1
        exact ⟨k', h2, by simp [h3]⟩
    | _ =>
      simp only [GammaCore.split, Option.map_eq_some_iff, Prod.mk.injEq, Prod.exists] at h
      obtain ⟨a, b, h1, rfl, rfl⟩ := h
      obtain ⟨k', h2, h3⟩ := ih h1
      exact ⟨k', h2, by simp [h3]⟩

/-- A handler that is available is on the stack. -/
theorem KT.split_some (h : KT S F W b k t Lo Mo L M) (hb : b.M = []) (hm : m ∈ M) :
    ∃ x, GammaCore.split m k = some x := by
  induction h with
  | nil => rw [hb] at hm; cases hm
  | letF _ _ _ _ ih | scopeF _ _ _ _ ih | deferF _ _ _ ih | retF _ _ ih | unwF _ _ ih
  | testF _ _ _ _ ih | againF _ _ _ _ ih =>
    obtain ⟨x, hx⟩ := ih hm
    simp [GammaCore.split, hx]
  | withF _ _ _ ih =>
    rename_i n _ _ _
    simp only [GammaCore.split]
    split
    · simp
    · rename_i hne
      rcases List.mem_cons.1 hm with rfl | hm
      · exact absurd rfl hne
      · obtain ⟨x, hx⟩ := ih hm
        simp [hx]
  | baseF _ _ _ _ h4 h5 ih =>
    obtain ⟨x, hx⟩ := ih (by rcases List.mem_cons.1 hm with rfl | hm; exact h5; exact h4 hm)
    simp [GammaCore.split, hx]

/-! ## Scopes and lifetimes -/

theorem scopes_append (id : Id) (s k : Stack) : scopes id (s ++ k) = scopes id s + scopes id k := by
  induction s with
  | nil => simp [scopes]
  | cons f s ih => cases f <;> simp [scopes, ih, Nat.add_assoc]

/-- The cells in sight have their scopes open. -/
theorem KT.open {id : Id} (h : KT S F W b k t Lo Mo L M) (hb : b.L = []) (hi : id ∈ L) : 0 < scopes id k := by
  induction h with
  | nil => rw [hb] at hi; cases hi
  | letF _ _ _ _ ih | deferF _ _ _ ih | retF _ _ ih | unwF _ _ ih | withF _ _ _ ih
  | testF _ _ _ _ ih | againF _ _ _ _ ih => exact ih hi
  | scopeF _ _ _ _ ih =>
    simp only [scopes]
    rcases List.mem_cons.1 hi with rfl | hi
    · simp; omega
    · have := ih hi; omega
  | baseF _ _ _ h3 _ _ ih => exact ih (h3 hi)

theorem scopesK_append (id : Id) (a b : List Cont) :
    scopesK id (a ++ b) = scopesK id a + scopesK id b := by
  induction a with
  | nil => simp [scopesK]
  | cons c a ih => simp only [List.cons_append, scopesK, ih]; omega

theorem scopesK_consume (id : Id) : ∀ (ks : List Cont) (i : Nat) (m : Mark) (s : Stack),
    ks[i]? = some ⟨m, some s⟩ → scopesK id ks = scopes id s + scopesK id (consume ks i) := by
  intro ks
  induction ks with
  | nil => intro i m s h; simp at h
  | cons c r ih =>
    intro i m s h
    cases i with
    | zero =>
      simp only [List.getElem?_cons_zero, Option.some.injEq] at h
      subst h
      simp [consume, scopesK]
    | succ i =>
      simp only [List.getElem?_cons_succ] at h
      have := ih i m s h
      simp only [consume, h, List.getElem?_cons_succ, List.set_cons_succ, scopesK] at this ⊢
      omega

theorem newest_go {n : Mark} : ∀ (ks : List Cont) (j i : Nat) (s : Stack),
    newest.go n ks j = some (i, s) → ∃ d, i = j + d ∧ ks[d]? = some ⟨n, some s⟩ := by
  intro ks
  induction ks with
  | nil => intro j i s h; simp [newest.go] at h
  | cons c r ih =>
    intro j i s h
    simp only [newest.go] at h
    split at h
    · rename_i x hx
      obtain rfl : x = (i, s) := by simpa using h
      obtain ⟨d, h1, h2⟩ := ih _ _ _ hx
      exact ⟨d + 1, by omega, by simpa using h2⟩
    · split at h
      · rename_i e
        simp only [Option.map_eq_some_iff, Prod.mk.injEq] at h
        obtain ⟨s', h1, h2, h3⟩ := h
        refine ⟨0, by omega, ?_⟩
        cases c; simp_all
      · simp at h

theorem newest_some {n : Mark} (h : newest n ks = some (i, s)) : ks[i]? = some ⟨n, some s⟩ := by
  obtain ⟨d, h1, h2⟩ := newest_go ks 0 i s h
  simp only [Nat.zero_add] at h1
  rwa [h1]

end GammaCore
