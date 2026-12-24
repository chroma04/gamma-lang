import GammaCore.Lemmas

/-!
# A function without effects is pure

`pure`: call a function that declares no effects in two programs, or twice in one, with the
same argument, where the memory that the argument reaches holds the same. Then both calls do
the same, step by step: they return the same value and leave the same in that memory, or both
trap, or both run on. And neither changes any other memory (§12.10). Compile-time evaluation
(§17) rests on it.

"The same" is up to the names of objects, since the second call's locals and allocations are
other objects than the first's: `β` says which object of one stands for which of the other. The
core has nothing that tells one object's name from another's, and there the theorem ends.
Gamma has `p.addr()` and the comparison of pointers into different objects, and a function that
uses them is not pure (§12.10).

The argument may hold a second-class function only if that function reaches no handler: a
callback performs the effects of whoever wrote it (§11.6).
-/

namespace GammaCore

variable {S : Sigs} {F : List FnDef}

/-! ## The same up to names -/

inductive OptR (r : α → β → Prop) : Option α → Option β → Prop
  | none : OptR r none none
  | some : r a b → OptR r (some a) (some b)

/-- Two calls: the handlers and suspended fibers that there were when each began, and the
objects that stand for each other. -/
structure Two where
  H₁ : Nat
  H₂ : Nat
  K₁ : Nat
  K₂ : Nat
  /-- The objects from before the calls that stand for each other: those that the argument
  reaches. -/
  β₀ : Id → Id → Prop
  β : Id → Id → Prop

/-- Handlers installed since the calls began stand for each other in order. Older ones cannot
come up. -/
def Two.Mark (w : Two) (m₁ m₂ : Mark) : Prop := ∃ j, m₁ = w.H₁ + j ∧ m₂ = w.H₂ + j

/-- Likewise fibers. An older continuation may lie in memory, but is of no use to the calls:
consuming it traps. -/
def Two.Fiber (w : Two) (k₁ k₂ : Nat) : Prop :=
  (∃ j, k₁ = w.K₁ + j ∧ k₂ = w.K₂ + j) ∨ (k₁ < w.K₁ ∧ k₂ < w.K₂)

structure CtxR (w : Two) (c₁ c₂ : Ctx) : Prop where
  env : ∀ x, OptR w.β (c₁.env x) (c₂.env x)
  ev : ∀ e, OptR w.Mark (c₁.ev e) (c₂.ev e)
  cur : OptR w.Mark c₁.cur c₂.cur
  lbl : ∀ l, OptR w.Mark (c₁.lbl l) (c₂.lbl l)

inductive ValR (w : Two) : Val → Val → Prop
  | unit : ValR w .unit .unit
  | bool : ValR w (.bool b) (.bool b)
  | int : ValR w (.int n) (.int n)
  | ptr : w.β i j → ValR w (.ptr i) (.ptr j)
  | fnptr : ValR w (.fnptr f) (.fnptr f)
  | clo : CtxR w c₁ c₂ → ValR w (.clo p a es body c₁ n₁) (.clo p a es body c₂ n₂)
  | cont : w.Fiber k₁ k₂ → ValR w (.cont k₁) (.cont k₂)

inductive ActR (w : Two) : Act → Act → Prop
  | exit : w.Mark m₁ m₂ → ValR w v₁ v₂ → ActR w (.exit m₁ v₁) (.exit m₂ v₂)
  | resume : w.Mark m₁ m₂ → w.Fiber k₁ k₂ → ValR w v₁ v₂ →
      ActR w (.resume m₁ k₁ v₁) (.resume m₂ k₂ v₂)
  | base : ActR w .base .base

inductive FrameR (w : Two) : Frame → Frame → Prop
  | letF : CtxR w c₁ c₂ → FrameR w (.letF x t b c₁) (.letF x t b c₂)
  | scopeF : w.β i j → FrameR w (.scopeF i) (.scopeF j)
  | deferF : CtxR w c₁ c₂ → FrameR w (.deferF n₁ d c₁) (.deferF n₂ d c₂)
  | retF : ValR w v₁ v₂ → FrameR w (.retF n₁ v₁) (.retF n₂ v₂)
  | withF : w.Mark m₁ m₂ → FrameR w (.withF m₁) (.withF m₂)
  | testF : CtxR w c₁ c₂ → FrameR w (.testF b e c₁) (.testF b e c₂)
  | againF : CtxR w c₁ c₂ → FrameR w (.againF b e c₁) (.againF b e c₂)
  | unwF : ActR w a₁ a₂ → FrameR w (.unwF n₁ a₁) (.unwF n₂ a₂)
  | baseF : w.Mark m₁ m₂ → FrameR w (.baseF m₁) (.baseF m₂)

inductive StackR (w : Two) : Stack → Stack → Prop
  | nil : StackR w [] []
  | cons : FrameR w f₁ f₂ → StackR w s₁ s₂ → StackR w (f₁ :: s₁) (f₂ :: s₂)

inductive ModeR (w : Two) : Mode → Mode → Prop
  | eval : CtxR w c₁ c₂ → ModeR w (.eval c₁ e) (.eval c₂ e)
  | ret : ValR w v₁ v₂ → ModeR w (.ret v₁) (.ret v₂)
  | unw : ActR w a₁ a₂ → ModeR w (.unw a₁) (.unw a₂)

structure CellR (w : Two) (c₁ c₂ : Cell) : Prop where
  tag : c₁.tag = c₂.tag
  heap : c₁.heap = c₂.heap
  val : OptR (ValR w) c₁.val c₂.val

/-- The memory of two calls that began with `o₁` and `o₂`. -/
structure StoreR (w : Two) (o₁ o₂ st₁ st₂ : List Cell) : Prop where
  cells : ∀ i j, w.β i j → ∃ c₁ c₂, st₁[i]? = some c₁ ∧ st₂[j]? = some c₂ ∧ CellR w c₁ c₂
  left : ∀ i j j', w.β i j → w.β i j' → j = j'
  right : ∀ i i' j, w.β i j → w.β i' j → i = i'
  old : ∀ i j, w.β i j → i < o₁.length ∨ j < o₂.length → w.β₀ i j
  -- What the argument does not reach stays as it was.
  rest₁ : ∀ i, i < o₁.length → (∀ j, ¬ w.β₀ i j) → st₁[i]? = o₁[i]?
  rest₂ : ∀ j, j < o₂.length → (∀ i, ¬ w.β₀ i j) → st₂[j]? = o₂[j]?
  grow₁ : o₁.length ≤ st₁.length
  grow₂ : o₂.length ≤ st₂.length

structure HandlerR (w : Two) (h₁ h₂ : Handler) : Prop where
  p : h₁.p = h₂.p
  k : h₁.k = h₂.k
  clause : h₁.clause = h₂.clause
  ctx : CtxR w h₁.ctx h₂.ctx

structure HandlersR (w : Two) (hs₁ hs₂ : List Handler) : Prop where
  len : ∃ n, hs₁.length = w.H₁ + n ∧ hs₂.length = w.H₂ + n
  get : ∀ j, OptR (HandlerR w) hs₁[w.H₁ + j]? hs₂[w.H₂ + j]?

structure ContR (w : Two) (c₁ c₂ : Cont) : Prop where
  m : w.Mark c₁.m c₂.m
  seg : OptR (StackR w) c₁.seg c₂.seg

structure ContsR (w : Two) (ks₁ ks₂ : List Cont) : Prop where
  len : ∃ n, ks₁.length = w.K₁ + n ∧ ks₂.length = w.K₂ + n
  get : ∀ j, OptR (ContR w) ks₁[w.K₁ + j]? ks₂[w.K₂ + j]?
  old₁ : ∀ (k : Nat) c, k < w.K₁ → ks₁[k]? = some c → c.m < w.H₁
  old₂ : ∀ (k : Nat) c, k < w.K₂ → ks₂[k]? = some c → c.m < w.H₂

/-- What the calls stand on, `k₁` and `k₂`, has older handlers only. -/
def Older (H : Nat) (k : Stack) : Prop := ∀ m, Frame.withF m ∈ k → m < H

/-- What two calls have in common, besides what they are doing and have still to do. -/
structure TablesR (w : Two) (o₁ o₂ : List Cell) (s₁ s₂ : State) : Prop where
  store : StoreR w o₁ o₂ s₁.store s₂.store
  hs : HandlersR w s₁.hs s₂.hs
  ks : ContsR w s₁.ks s₂.ks

/-- The state of two calls that began with the memory `o₁`, `o₂` on the stacks `k₁`, `k₂`. -/
structure StateR (w : Two) (o₁ o₂ : List Cell) (k₁ k₂ : Stack) (s₁ s₂ : State) : Prop where
  tables : TablesR w o₁ o₂ s₁ s₂
  mode : ModeR w s₁.mode s₂.mode
  stk : ∃ t₁ t₂, s₁.stk = t₁ ++ k₁ ∧ s₂.stk = t₂ ++ k₂ ∧ StackR w t₁ t₂

/-- `w'` is `w` with more objects. -/
structure Two.Le (w w' : Two) : Prop where
  H₁ : w'.H₁ = w.H₁
  H₂ : w'.H₂ = w.H₂
  K₁ : w'.K₁ = w.K₁
  K₂ : w'.K₂ = w.K₂
  β₀ : w'.β₀ = w.β₀
  β : ∀ i j, w.β i j → w'.β i j

/-- Two outcomes are the same. (The reasons of traps may differ: one continuation may have been
consumed, and the other be of another `with`.) `old` is what the calls began with. -/
inductive ResR (w : Two) (o₁ o₂ : List Cell) (k₁ k₂ : Stack) : Res → Res → Prop
  | next : w.Le w' → StateR w' o₁ o₂ k₁ k₂ s₁ s₂ → ResR w o₁ o₂ k₁ k₂ (.next s₁) (.next s₂)
  | trap : ResR w o₁ o₂ k₁ k₂ (.trap a) (.trap b)
  | stuck : ResR w o₁ o₂ k₁ k₂ (.stuck a) (.stuck b)

/-! ## More objects -/

theorem Two.Le.refl : Two.Le w w := ⟨rfl, rfl, rfl, rfl, rfl, fun _ _ h => h⟩
theorem Two.Le.trans (h : Two.Le w w') (h' : Two.Le w' w'') : Two.Le w w'' :=
  ⟨h'.H₁.trans h.H₁, h'.H₂.trans h.H₂, h'.K₁.trans h.K₁, h'.K₂.trans h.K₂, h'.β₀.trans h.β₀,
    fun i j x => h'.β i j (h.β i j x)⟩

theorem OptR.mono {r r' : α → β → Prop} (h : OptR r a b) (hr : ∀ a b, r a b → r' a b) : OptR r' a b := by
  cases h with
  | none => exact .none
  | some h => exact .some (hr _ _ h)

theorem Two.Mark.mono (h : Two.Mark w a b) (hw : w.Le w') : w'.Mark a b := by
  obtain ⟨j, h1, h2⟩ := h; exact ⟨j, by rw [hw.H₁, h1], by rw [hw.H₂, h2]⟩

theorem Two.Fiber.mono (h : Two.Fiber w a b) (hw : w.Le w') : w'.Fiber a b := by
  unfold Two.Fiber at *; rw [hw.K₁, hw.K₂]; exact h

theorem CtxR.mono (h : CtxR w c₁ c₂) (hw : w.Le w') : CtxR w' c₁ c₂ :=
  ⟨fun x => (h.env x).mono hw.β, fun x => (h.ev x).mono fun _ _ h => h.mono hw,
    h.cur.mono fun _ _ h => h.mono hw, fun x => (h.lbl x).mono fun _ _ h => h.mono hw⟩

theorem ValR.mono (h : ValR w a b) (hw : w.Le w') : ValR w' a b := by
  cases h with
  | ptr h => exact .ptr (hw.β _ _ h)
  | clo h => exact .clo (h.mono hw)
  | cont h => exact .cont (h.mono hw)
  | _ => constructor

theorem ActR.mono (h : ActR w a b) (hw : w.Le w') : ActR w' a b := by
  cases h with
  | exit h1 h2 => exact .exit (h1.mono hw) (h2.mono hw)
  | resume h1 h2 h3 => exact .resume (h1.mono hw) (h2.mono hw) (h3.mono hw)
  | base => exact .base

theorem FrameR.mono (h : FrameR w a b) (hw : w.Le w') : FrameR w' a b := by
  cases h with
  | letF h => exact .letF (h.mono hw)
  | scopeF h => exact .scopeF (hw.β _ _ h)
  | deferF h => exact .deferF (h.mono hw)
  | retF h => exact .retF (h.mono hw)
  | withF h => exact .withF (h.mono hw)
  | testF h => exact .testF (h.mono hw)
  | againF h => exact .againF (h.mono hw)
  | unwF h => exact .unwF (h.mono hw)
  | baseF h => exact .baseF (h.mono hw)

theorem StackR.mono (h : StackR w a b) (hw : w.Le w') : StackR w' a b := by
  induction h with
  | nil => exact .nil
  | cons h _ ih => exact .cons (h.mono hw) ih

theorem StackR.append (h : StackR w a b) (h' : StackR w c d) : StackR w (a ++ c) (b ++ d) := by
  induction h with
  | nil => exact h'
  | cons h _ ih => exact .cons h ih

theorem CellR.mono (h : CellR w a b) (hw : w.Le w') : CellR w' a b :=
  ⟨h.tag, h.heap, h.val.mono fun _ _ h => h.mono hw⟩

theorem HandlersR.mono (h : HandlersR w a b) (hw : w.Le w') : HandlersR w' a b := by
  refine ⟨by rw [hw.H₁, hw.H₂]; exact h.len, fun j => ?_⟩
  rw [hw.H₁, hw.H₂]
  exact (h.get j).mono fun _ _ h => ⟨h.p, h.k, h.clause, h.ctx.mono hw⟩

theorem ContsR.mono (h : ContsR w a b) (hw : w.Le w') : ContsR w' a b := by
  refine ⟨by rw [hw.K₁, hw.K₂]; exact h.len, fun j => ?_, ?_, ?_⟩
  · rw [hw.K₁, hw.K₂]
    exact (h.get j).mono fun _ _ h => ⟨h.m.mono hw, h.seg.mono fun _ _ h => h.mono hw⟩
  · rw [hw.K₁, hw.H₁]; exact h.old₁
  · rw [hw.K₂, hw.H₂]; exact h.old₂

/-! ## Marks -/

theorem Two.Mark.iff {w : Two} (h : w.Mark a b) (h' : w.Mark a' b') : a = a' ↔ b = b' := by
  obtain ⟨j, rfl, rfl⟩ := h
  obtain ⟨j', rfl, rfl⟩ := h'
  exact ⟨fun h => by rw [Nat.add_left_cancel h], fun h => by rw [Nat.add_left_cancel h]⟩

theorem Two.Mark.ge₁ {w : Two} (h : w.Mark a b) : w.H₁ ≤ a := by obtain ⟨j, rfl, _⟩ := h; omega
theorem Two.Mark.ge₂ {w : Two} (h : w.Mark a b) : w.H₂ ≤ b := by obtain ⟨j, _, rfl⟩ := h; omega

theorem split_old (h : Older H k) (hm : H ≤ m) : split m k = none := by
  induction k with
  | nil => rfl
  | cons f k ih =>
    have ih := ih fun m hm => h m (List.mem_cons_of_mem _ hm)
    cases f with
    | withF n =>
      have := h n (List.mem_cons_self ..)
      simp only [split, ih, Option.map_none]
      rw [ite_eq_right fun e : _ = m => absurd (e ▸ this) (Nat.not_lt.2 hm)]
    | _ => simp [split, ih]

/-- Splitting two calls' stacks at the same `with`. -/
theorem StackR.split (h : StackR w t₁ t₂) (hm : w.Mark m₁ m₂) (h₁ : Older w.H₁ k₁) (h₂ : Older w.H₂ k₂) :
    (split m₁ (t₁ ++ k₁) = none ∧ split m₂ (t₂ ++ k₂) = none) ∨
    ∃ a₁ a₂ b₁ b₂, GammaCore.split m₁ (t₁ ++ k₁) = some (a₁, b₁ ++ k₁) ∧
      GammaCore.split m₂ (t₂ ++ k₂) = some (a₂, b₂ ++ k₂) ∧ StackR w a₁ a₂ ∧ StackR w b₁ b₂ := by
  induction h with
  | nil => exact .inl ⟨split_old h₁ hm.ge₁, split_old h₂ hm.ge₂⟩
  | cons hf ht ih =>
    rename_i f₁ f₂ s₁ s₂
    have go : ∀ (_ : GammaCore.split m₁ (f₁ :: (s₁ ++ k₁)) = (GammaCore.split m₁ (s₁ ++ k₁)).map fun (a, b) => (f₁ :: a, b))
        (_ : GammaCore.split m₂ (f₂ :: (s₂ ++ k₂)) = (GammaCore.split m₂ (s₂ ++ k₂)).map fun (a, b) => (f₂ :: a, b)),
        (GammaCore.split m₁ (f₁ :: s₁ ++ k₁) = none ∧ GammaCore.split m₂ (f₂ :: s₂ ++ k₂) = none) ∨
        ∃ a₁ a₂ b₁ b₂, GammaCore.split m₁ (f₁ :: s₁ ++ k₁) = some (a₁, b₁ ++ k₁) ∧
          GammaCore.split m₂ (f₂ :: s₂ ++ k₂) = some (a₂, b₂ ++ k₂) ∧ StackR w a₁ a₂ ∧ StackR w b₁ b₂ := by
      intro e₁ e₂
      rw [List.cons_append, List.cons_append, e₁, e₂]
      rcases ih with ⟨h1, h2⟩ | ⟨a₁, a₂, b₁, b₂, h1, h2, h3, h4⟩
      · exact .inl ⟨by simp [h1], by simp [h2]⟩
      · exact .inr ⟨_, _, b₁, b₂, by simp [h1], by simp [h2], .cons hf h3, h4⟩
    cases hf with
    | withF hn =>
      rename_i n₁ n₂
      by_cases e : n₁ = m₁
      · have e' := (hn.iff hm).1 e
        subst e; subst e'
        exact .inr ⟨[], [], .withF n₁ :: s₁, .withF n₂ :: s₂, by simp [GammaCore.split],
          by simp [GammaCore.split], .nil, .cons (.withF hn) ht⟩
      · have e' : n₂ ≠ m₂ := fun h => e ((hn.iff hm).2 h)
        exact go (by simp [GammaCore.split, e]) (by simp [GammaCore.split, e'])
    | _ => exact go rfl rfl

theorem StackR.discarding (h : StackR w t₁ t₂) (hm : w.Mark m₁ m₂) :
    discarding m₁ t₁ = discarding m₂ t₂ := by
  induction h with
  | nil => rfl
  | cons hf _ ih =>
    unfold GammaCore.discarding at *
    rw [List.any_cons, List.any_cons, ih]
    cases hf with
    | baseF hn => congr 1; have := hn.iff hm; rw [Bool.eq_iff_iff]; simpa using this
    | _ => rfl

theorem StackR.hasBase (h : StackR w t₁ t₂) : t₁.any Frame.isBase = t₂.any Frame.isBase := by
  induction h with
  | nil => rfl
  | cons hf _ ih => rw [List.any_cons, List.any_cons, ih]; cases hf <;> rfl

theorem StackR.dangling (h : StackR w t₁ t₂) : dangling t₁ = dangling t₂ := by
  induction h with
  | nil => rfl
  | cons hf ht ih =>
    cases hf with
    | unwF ha => cases ha with
      | base => simp only [GammaCore.dangling, ih, ht.hasBase]
      | _ => exact ih
    | _ => exact ih

/-! ## Suspended fibers -/

theorem newest_go_old {H : Nat} : ∀ (ks : List Cont) (i : Nat), (∀ c ∈ ks, c.m < H) → H ≤ m →
    newest.go m ks i = none := by
  intro ks
  induction ks with
  | nil => intros; rfl
  | cons c r ih =>
    intro i h hm
    have := h c (List.mem_cons_self ..)
    simp only [newest.go, ih (i + 1) (fun c hc => h c (List.mem_cons_of_mem _ hc)) hm]
    rw [ite_eq_right fun e : _ = m => absurd (e ▸ this) (Nat.not_lt.2 hm)]

theorem newest_go_append (a b : List Cont) (i : Nat) (h : ∀ i, newest.go m a i = none) :
    newest.go m (a ++ b) i = newest.go m b (i + a.length) := by
  induction a generalizing i with
  | nil => rfl
  | cons c r ih =>
    have hr : ∀ i, newest.go m r i = none := by
      intro j
      have := h (j - 1)
      cases j with
      | zero =>
        cases hn : newest.go m r 0 with
        | none => rfl
        | some x =>
          have := h 0
          simp only [newest.go] at this
          exact absurd hn (by
            intro hn
            have h2 : ∀ (ks : List Cont) i j, newest.go m ks i = none → newest.go m ks j = none := by
              intro ks
              induction ks with
              | nil => intros; rfl
              | cons c r ih =>
                intro i j h
                simp only [newest.go] at h ⊢
                split at h
                · cases h
                · rename_i hq
                  rw [ih _ (j + 1) hq]
                  split at h
                  · simp only [Option.map_eq_none_iff] at h; simp [h]
                  · rename_i hne; simp [hne]
            split at this
            · cases this
            · rename_i hq; rw [h2 r _ 0 hq] at hn; cases hn)
      | succ j =>
        simp only [Nat.add_sub_cancel, newest.go] at this
        split at this
        · cases this
        · assumption
    have h0 := h i
    simp only [newest.go, hr] at h0
    simp only [List.cons_append, newest.go, ih _ hr, List.length_cons]
    rw [show i + 1 + r.length = i + (r.length + 1) by omega]
    split
    · rename_i hn; exact hn.symm
    · rename_i hn; rw [hn]; exact h0

theorem newest_go_two {w : Two} (hm : w.Mark m₁ m₂) : ∀ (a b : List Cont) (i j : Nat),
    a.length = b.length → (∀ n : Nat, OptR (ContR w) a[n]? b[n]?) →
    OptR (fun x y => (∃ n, x.1 = i + n ∧ y.1 = j + n) ∧ StackR w x.2 y.2)
      (newest.go m₁ a i) (newest.go m₂ b j) := by
  intro a
  induction a with
  | nil => intro b i j hl _; cases b with
    | nil => exact .none
    | cons => simp at hl
  | cons c r ih =>
    intro b i j hl h
    cases b with
    | nil => simp at hl
    | cons d q =>
      have h1 := ih q (i + 1) (j + 1) (by simpa using hl) fun n => by simpa using h (n + 1)
      have h0 := h 0
      simp only [List.getElem?_cons_zero] at h0
      obtain ⟨h0, h2⟩ : ContR w c d := by cases h0; assumption
      simp only [newest.go]
      generalize newest.go m₁ r (i + 1) = x at h1
      generalize newest.go m₂ q (j + 1) = y at h1
      cases h1 with
      | some h1 =>
        obtain ⟨⟨n, e1, e2⟩, h3⟩ := h1
        exact .some ⟨⟨n + 1, by omega, by omega⟩, h3⟩
      | none =>
        have := h0.iff hm
        by_cases e : c.m = m₁
        · simp only [e, this.1 e, ite_true]
          generalize c.seg = x at h2
          generalize d.seg = y at h2
          cases h2 with
          | none => exact .none
          | some h2 => exact .some ⟨⟨0, rfl, rfl⟩, h2⟩
        · simp only [ite_eq_right e, ite_eq_right fun h => e (this.2 h)]
          exact .none

theorem ContsR.newest {w : Two} (h : ContsR w ks₁ ks₂) (hm : w.Mark m₁ m₂) :
    OptR (fun x y => w.Fiber x.1 y.1 ∧ StackR w x.2 y.2) (newest m₁ ks₁) (newest m₂ ks₂) := by
  obtain ⟨n, l₁, l₂⟩ := h.len
  have part : ∀ {ks : List Cont} {K H m : Nat}, K ≤ ks.length → H ≤ m →
      (∀ (k : Nat) c, k < K → ks[k]? = some c → c.m < H) →
      GammaCore.newest m ks = newest.go m (ks.drop K) K := by
    intro ks K H m hl hm ho
    have := newest_go_append (m := m) (ks.take K) (ks.drop K) 0 fun i =>
      newest_go_old _ i (fun c hc => by
        obtain ⟨k, hk⟩ := List.getElem?_of_mem hc
        have hlt := (List.getElem?_eq_some_iff.1 hk).1
        rw [List.length_take] at hlt
        rw [List.getElem?_take_of_lt (by omega)] at hk
        exact ho k c (by omega) hk) hm
    rw [List.take_append_drop, List.length_take, Nat.min_eq_left hl, Nat.zero_add] at this
    exact this
  rw [part (by omega) hm.ge₁ h.old₁, part (by omega) hm.ge₂ h.old₂]
  refine (newest_go_two hm _ _ _ _ (by simp [l₁, l₂]) fun j => ?_).mono fun _ _ h => ⟨.inl h.1, h.2⟩
  rw [List.getElem?_drop, List.getElem?_drop]
  exact h.get j

theorem consume_get? (ks : List Cont) (i j : Nat) :
    (consume ks i)[j]? = if i = j then ks[j]?.map fun c => { c with seg := none } else ks[j]? := by
  unfold consume
  split
  · rename_i h
    split
    · rename_i e; subst e; simp [h]
    · rfl
  · rename_i c h
    rw [List.getElem?_set]
    split
    · rename_i e; subst e
      rw [ite_eq_left (List.getElem?_eq_some_iff.1 h).1, h]; rfl
    · rfl

theorem consume_length : (consume ks i).length = ks.length := by unfold consume; split <;> simp

theorem ContsR.consume {w : Two} (h : ContsR w ks₁ ks₂) (hk : w.Fiber k₁ k₂) :
    ContsR w (consume ks₁ k₁) (consume ks₂ k₂) where
  len := by simpa [consume_length] using h.len
  get := by
    intro j
    have hj := h.get j
    rw [consume_get?, consume_get?]
    have e : (k₁ = w.K₁ + j ↔ k₂ = w.K₂ + j) := by
      rcases hk with ⟨i, rfl, rfl⟩ | ⟨h1, h2⟩ <;> constructor <;> intro <;> omega
    by_cases q : k₁ = w.K₁ + j
    · simp only [ite_eq_left q, ite_eq_left (e.1 q)]
      generalize ks₁[w.K₁ + j]? = x at hj
      generalize ks₂[w.K₂ + j]? = y at hj
      cases hj with
      | none => exact .none
      | some h => exact .some ⟨h.m, .none⟩
    · simp only [ite_eq_right q, ite_eq_right fun h => q (e.2 h)]; exact hj
  old₁ := by
    intro k c hl hc
    rw [consume_get?] at hc
    split at hc
    · simp only [Option.map_eq_some_iff] at hc
      obtain ⟨d, hd, rfl⟩ := hc
      exact h.old₁ k d hl hd
    · exact h.old₁ k c hl hc
  old₂ := by
    intro k c hl hc
    rw [consume_get?] at hc
    split at hc
    · simp only [Option.map_eq_some_iff] at hc
      obtain ⟨d, hd, rfl⟩ := hc
      exact h.old₂ k d hl hd
    · exact h.old₂ k c hl hc

theorem HandlersR.push {w : Two} (h : HandlersR w hs₁ hs₂) (hh : HandlerR w h₁ h₂) :
    HandlersR w (hs₁ ++ [h₁]) (hs₂ ++ [h₂]) := by
  obtain ⟨n, l₁, l₂⟩ := h.len
  refine ⟨⟨n + 1, by simp [l₁]; omega, by simp [l₂]; omega⟩, fun j => ?_⟩
  rcases Nat.lt_trichotomy j n with q | q | q
  · rw [List.getElem?_append_left (by omega), List.getElem?_append_left (by omega)]; exact h.get j
  · subst q; rw [← l₁, ← l₂]; simpa using OptR.some hh
  · rw [List.getElem?_eq_none (by simp; omega), List.getElem?_eq_none (by simp; omega)]; exact .none

theorem HandlersR.mark {w : Two} (h : HandlersR w hs₁ hs₂) : w.Mark hs₁.length hs₂.length := h.len

theorem HandlersR.at {w : Two} (h : HandlersR w hs₁ hs₂) (hm : w.Mark m₁ m₂) :
    OptR (HandlerR w) hs₁[(m₁ : Nat)]? hs₂[(m₂ : Nat)]? := by
  obtain ⟨j, rfl, rfl⟩ := hm; exact h.get j

theorem ContsR.push {w : Two} (h : ContsR w ks₁ ks₂) (hc : ContR w c₁ c₂) :
    ContsR w (ks₁ ++ [c₁]) (ks₂ ++ [c₂]) := by
  obtain ⟨n, l₁, l₂⟩ := h.len
  refine ⟨⟨n + 1, by simp [l₁]; omega, by simp [l₂]; omega⟩, fun j => ?_, ?_, ?_⟩
  · rcases Nat.lt_trichotomy j n with q | q | q
    · rw [List.getElem?_append_left (by omega), List.getElem?_append_left (by omega)]; exact h.get j
    · subst q; rw [← l₁, ← l₂]; simpa using OptR.some hc
    · rw [List.getElem?_eq_none (by simp; omega), List.getElem?_eq_none (by simp; omega)]; exact .none
  · intro k c hk hc; rw [List.getElem?_append_left (by omega)] at hc; exact h.old₁ k c hk hc
  · intro k c hk hc; rw [List.getElem?_append_left (by omega)] at hc; exact h.old₂ k c hk hc

theorem ContsR.fiber {w : Two} (h : ContsR w ks₁ ks₂) : w.Fiber ks₁.length ks₂.length := .inl h.len

/-! ## Memory -/

/-- `w`, and the new objects `i` and `j`, which stand for each other. -/
def Two.new (w : Two) (i j : Id) : Two := { w with β := fun a b => w.β a b ∨ (a = i ∧ b = j) }

theorem Two.le_new {w : Two} : Two.Le w (w.new i j) := ⟨rfl, rfl, rfl, rfl, rfl, fun _ _ h => .inl h⟩
theorem Two.new_new {w : Two} : (w.new i j).β i j := .inr ⟨rfl, rfl⟩

theorem StoreR.lt₁ (h : StoreR w o₁ o₂ st₁ st₂) (hb : w.β i j) : i < st₁.length := by
  obtain ⟨_, _, h1, _, _⟩ := h.cells i j hb; exact (List.getElem?_eq_some_iff.1 h1).1
theorem StoreR.lt₂ (h : StoreR w o₁ o₂ st₁ st₂) (hb : w.β i j) : j < st₂.length := by
  obtain ⟨_, _, _, h1, _⟩ := h.cells i j hb; exact (List.getElem?_eq_some_iff.1 h1).1

theorem StoreR.push (h : StoreR w o₁ o₂ st₁ st₂) (hc : CellR w c₁ c₂) :
    StoreR (w.new st₁.length st₂.length) o₁ o₂ (st₁ ++ [c₁]) (st₂ ++ [c₂]) where
  cells := by
    rintro i j (hb | ⟨rfl, rfl⟩)
    · obtain ⟨a, b, h1, h2, h3⟩ := h.cells i j hb
      exact ⟨a, b, by rw [List.getElem?_append_left (h.lt₁ hb), h1],
        by rw [List.getElem?_append_left (h.lt₂ hb), h2], h3.mono Two.le_new⟩
    · exact ⟨c₁, c₂, by simp, by simp, hc.mono Two.le_new⟩
  left := by
    rintro i j j' (h1 | ⟨h1, h2⟩) (h3 | ⟨h3, h4⟩)
    · exact h.left i j j' h1 h3
    · exact absurd (h.lt₁ h1) (by rw [h3]; exact Nat.lt_irrefl _)
    · exact absurd (h.lt₁ h3) (by rw [h1]; exact Nat.lt_irrefl _)
    · rw [h2, h4]
  right := by
    rintro i i' j (h1 | ⟨h1, h2⟩) (h3 | ⟨h3, h4⟩)
    · exact h.right i i' j h1 h3
    · exact absurd (h.lt₂ h1) (by rw [h4]; exact Nat.lt_irrefl _)
    · exact absurd (h.lt₂ h3) (by rw [h2]; exact Nat.lt_irrefl _)
    · rw [h1, h3]
  old := by
    rintro i j (hb | ⟨rfl, rfl⟩) h'
    · exact h.old i j hb h'
    · exact h'.elim (absurd · (Nat.not_lt.2 h.grow₁)) (absurd · (Nat.not_lt.2 h.grow₂))
  rest₁ := by
    intro i hi hb
    rw [List.getElem?_append_left (Nat.lt_of_lt_of_le hi h.grow₁)]
    exact h.rest₁ i hi hb
  rest₂ := by
    intro i hi hb
    rw [List.getElem?_append_left (Nat.lt_of_lt_of_le hi h.grow₂)]
    exact h.rest₂ i hi hb
  grow₁ := by have := h.grow₁; simp; omega
  grow₂ := by have := h.grow₂; simp; omega

theorem StoreR.set (h : StoreR w o₁ o₂ st₁ st₂) (hb : w.β i j) (hc : CellR w c₁ c₂) :
    StoreR w o₁ o₂ (st₁.set i c₁) (st₂.set j c₂) where
  cells := by
    intro i' j' hb'
    by_cases q : i = i'
    · subst q
      have := h.left i j j' hb hb'
      subst this
      exact ⟨c₁, c₂, by simp [h.lt₁ hb], by simp [h.lt₂ hb], hc⟩
    · have q' : j ≠ j' := fun e => q (h.right i i' j hb (e ▸ hb'))
      rw [List.getElem?_set_ne q, List.getElem?_set_ne q']
      exact h.cells i' j' hb'
  left := h.left
  right := h.right
  old := h.old
  rest₁ := by
    intro i' hi hn
    rw [List.getElem?_set_ne fun e : i = i' => hn j (h.old _ _ (e ▸ hb) (.inl hi))]; exact h.rest₁ i' hi hn
  rest₂ := by
    intro i' hi hn
    rw [List.getElem?_set_ne fun e : j = i' => hn i (h.old _ _ (e ▸ hb) (.inr hi))]; exact h.rest₂ i' hi hn
  grow₁ := by simpa using h.grow₁
  grow₂ := by simpa using h.grow₂

theorem StoreR.kill (h : StoreR w o₁ o₂ st₁ st₂) (hb : w.β i j) :
    StoreR w o₁ o₂ (kill st₁ i) (kill st₂ j) := by
  obtain ⟨a, b, h1, h2, h3⟩ := h.cells i j hb
  simp only [GammaCore.kill, h1, h2]
  exact h.set hb ⟨h3.tag, h3.heap, .none⟩

theorem StoreR.read (h : StoreR w o₁ o₂ st₁ st₂) (hc : CtxR w c₁ c₂) (x : Name) :
    OptR (ValR w) (read st₁ c₁ x) (read st₂ c₂ x) := by
  have := hc.env x
  unfold GammaCore.read
  generalize c₁.env x = a at this
  generalize c₂.env x = b at this
  cases this with
  | none => exact .none
  | some hb =>
    obtain ⟨a, b, h1, h2, h3⟩ := h.cells _ _ hb
    simp only [h1, h2]; exact h3.val

theorem TablesR.mono (h : TablesR w o₁ o₂ s₁ s₂) (hs : StoreR w' o₁ o₂ s₁.store s₂.store)
    (hw : w.Le w') : TablesR w' o₁ o₂ s₁ s₂ := ⟨hs, h.hs.mono hw, h.ks.mono hw⟩

theorem CtxR.upd (h : CtxR w c₁ c₂) (hb : w.β i j) :
    CtxR w { c₁ with env := GammaCore.upd c₁.env x i } { c₂ with env := GammaCore.upd c₂.env x j } := by
  refine ⟨fun y => ?_, h.ev, h.cur, h.lbl⟩
  by_cases q : y = x
  · simp only [GammaCore.upd, q, ite_true]; exact .some hb
  · simp only [GammaCore.upd, q, ite_false]; exact h.env y

/-- A new local in each. -/
theorem enter_two (ht : TablesR w o₁ o₂ s₁ s₂) (hk : ∃ t₁ t₂, s₁.stk = t₁ ++ k₁ ∧ s₂.stk = t₂ ++ k₂ ∧ StackR w t₁ t₂)
    (hc : CtxR w c₁ c₂) (hv : ValR w v₁ v₂) :
    StateR (w.new s₁.store.length s₂.store.length) o₁ o₂ k₁ k₂ (enter s₁ c₁ x t v₁ e) (enter s₂ c₂ x t v₂ e) := by
  obtain ⟨t₁, t₂, e₁, e₂, hk⟩ := hk
  refine ⟨⟨ht.store.push ⟨rfl, rfl, .some hv⟩, ht.hs.mono Two.le_new, ht.ks.mono Two.le_new⟩,
    .eval ((hc.mono Two.le_new).upd Two.new_new), .scopeF s₁.store.length :: t₁,
    .scopeF s₂.store.length :: t₂, ?_, ?_, .cons (.scopeF Two.new_new) (hk.mono Two.le_new)⟩
  · simp [enter, e₁]
  · simp [enter, e₂]

/-- Consuming a fiber for the `with` of `m`: possible in both calls, or it traps in both, or
there is no such fiber in either. -/
theorem ContsR.at {w : Two} (h : ContsR w ks₁ ks₂) (hk : w.Fiber k₁ k₂) (hm : w.Mark m₁ m₂) :
    (∃ a₁ a₂, ks₁[k₁]? = some ⟨m₁, some a₁⟩ ∧ ks₂[k₂]? = some ⟨m₂, some a₂⟩ ∧ StackR w a₁ a₂) ∨
    (∃ c₁ c₂, ks₁[k₁]? = some c₁ ∧ ks₂[k₂]? = some c₂ ∧ (c₁.seg = none ∨ c₁.m ≠ m₁) ∧
      (c₂.seg = none ∨ c₂.m ≠ m₂)) ∨
    (ks₁[k₁]? = none ∧ ks₂[k₂]? = none) := by
  rcases hk with ⟨j, rfl, rfl⟩ | ⟨h1, h2⟩
  · have hj := h.get j
    generalize ks₁[w.K₁ + j]? = x at hj
    generalize ks₂[w.K₂ + j]? = y at hj
    cases hj with
    | none => exact .inr (.inr ⟨rfl, rfl⟩)
    | some hj =>
      rename_i c₁ c₂
      obtain ⟨n₁, g₁⟩ := c₁
      obtain ⟨n₂, g₂⟩ := c₂
      obtain ⟨h1, h2⟩ := hj
      dsimp only at h1 h2
      by_cases q : n₁ = m₁
      · have q' := (h1.iff hm).1 q
        subst q; subst q'
        cases h2 with
        | none => exact .inr (.inl ⟨_, _, rfl, rfl, .inl rfl, .inl rfl⟩)
        | some h2 => exact .inl ⟨_, _, rfl, rfl, h2⟩
      · exact .inr (.inl ⟨_, _, rfl, rfl, .inr q, .inr fun e => q ((h1.iff hm).2 e)⟩)
  · obtain ⟨n, l₁, l₂⟩ := h.len
    have e₁ : ks₁[k₁]? = some ks₁[k₁] := List.getElem?_eq_getElem (by omega)
    have e₂ : ks₂[k₂]? = some ks₂[k₂] := List.getElem?_eq_getElem (by omega)
    exact .inr (.inl ⟨_, _, e₁, e₂,
      .inr (Nat.ne_of_lt (Nat.lt_of_lt_of_le (h.old₁ _ _ h1 e₁) hm.ge₁)),
      .inr (Nat.ne_of_lt (Nat.lt_of_lt_of_le (h.old₂ _ _ h2 e₂) hm.ge₂))⟩)

/-! ## A step -/

theorem perform_two (H : Older w.H₁ k₁) (H' : Older w.H₂ k₂) (ht : TablesR w o₁ o₂ s₁ s₂)
    (hk : ∃ t₁ t₂, s₁.stk = t₁ ++ k₁ ∧ s₂.stk = t₂ ++ k₂ ∧ StackR w t₁ t₂)
    (hc : CtxR w c₁ c₂) (hv : ValR w v₁ v₂) :
    ResR w o₁ o₂ k₁ k₂ (performOp S s₁ c₁ e op v₁) (performOp S s₂ c₂ e op v₂) := by
  have he := hc.ev e
  unfold performOp
  generalize c₁.ev e = a at he
  generalize c₂.ev e = b at he
  cases he with
  | none => exact .stuck
  | some hm =>
    rename_i m₁ m₂
    have hh := ht.hs.at hm
    dsimp only
    generalize s₁.hs[(m₁ : Nat)]? = a at hh
    generalize s₂.hs[(m₂ : Nat)]? = b at hh
    cases hh with
    | none => exact .stuck
    | some hh =>
      rename_i h₁ h₂
      have hx : CtxR w { h₁.ctx with cur := some m₁ } { h₂.ctx with cur := some m₂ } :=
        ⟨hh.ctx.env, hh.ctx.ev, .some hm, hh.ctx.lbl⟩
      dsimp only
      split
      · obtain ⟨t₁, t₂, e₁, e₂, hk⟩ := hk
        rcases hk.split hm H H' with ⟨h1, h2⟩ | ⟨a₁, a₂, b₁, b₂, h1, h2, h3, h4⟩
        · rw [e₁, e₂, h1, h2]; exact .stuck
        · rw [e₁, e₂, h1, h2]
          dsimp only
          rw [h3.discarding hm, h3.dangling]
          split
          · exact .trap
          split
          · exact .trap
          have ht' : TablesR w o₁ o₂ { s₁ with stk := b₁ ++ k₁, ks := s₁.ks ++ [⟨m₁, some a₁⟩] }
              { s₂ with stk := b₂ ++ k₂, ks := s₂.ks ++ [⟨m₂, some a₂⟩] } :=
            ⟨ht.store, ht.hs, ht.ks.push ⟨hm, .some h3⟩⟩
          have hs := enter_two (x := h₁.p) (t := (S e op).arg) (e := h₁.clause op) ht' ⟨b₁, b₂, rfl, rfl, h4⟩ hx hv
          have hx' := (hx.mono (Two.le_new (i := s₁.store.length) (j := s₂.store.length))).upd (x := h₁.p) Two.new_new
          rw [← hh.p, ← hh.k, ← hh.clause]
          exact .next (Two.Le.trans Two.le_new Two.le_new)
            (enter_two hs.tables hs.stk hx' (.cont (ht.ks.fiber.mono Two.le_new)))
      · rw [← hh.p, ← hh.clause]
        exact .next Two.le_new (enter_two ht hk hx hv)

theorem eval_two (H : Older w.H₁ k₁) (H' : Older w.H₂ k₂) (ht : TablesR w o₁ o₂ s₁ s₂)
    (hk : ∃ t₁ t₂, s₁.stk = t₁ ++ k₁ ∧ s₂.stk = t₂ ++ k₂ ∧ StackR w t₁ t₂)
    (hc : CtxR w c₁ c₂) (e : Exp) :
    ResR w o₁ o₂ k₁ k₂ (evalStep S F s₁ c₁ e) (evalStep S F s₂ c₂ e) := by
  have rd := ht.store.read hc
  have ret : ∀ {v₁ v₂}, ValR w v₁ v₂ →
      ResR w o₁ o₂ k₁ k₂ (.next { s₁ with mode := .ret v₁ }) (.next { s₂ with mode := .ret v₂ }) :=
    fun hv => .next .refl ⟨⟨ht.store, ht.hs, ht.ks⟩, .ret hv, hk⟩
  have unw : ∀ {v₁ v₂}, ActR w v₁ v₂ →
      ResR w o₁ o₂ k₁ k₂ (.next { s₁ with mode := .unw v₁ }) (.next { s₂ with mode := .unw v₂ }) :=
    fun hv => .next .refl ⟨⟨ht.store, ht.hs, ht.ks⟩, .unw hv, hk⟩
  have push : ∀ {f₁ f₂ : Frame} {e : Exp} {d₁ d₂ : Nat}, FrameR w f₁ f₂ →
      ResR w o₁ o₂ k₁ k₂ (.next { s₁ with mode := .eval c₁ e, stk := f₁ :: s₁.stk, defers := d₁ })
        (.next { s₂ with mode := .eval c₂ e, stk := f₂ :: s₂.stk, defers := d₂ }) := by
    intro f₁ f₂ e d₁ d₂ hf
    obtain ⟨t₁, t₂, e₁, e₂, hk⟩ := hk
    exact .next .refl ⟨⟨ht.store, ht.hs, ht.ks⟩, .eval hc, f₁ :: t₁, f₂ :: t₂, by simp [e₁], by simp [e₂], .cons hf hk⟩
  cases e with
  | unit => exact ret .unit
  | bool => exact ret .bool
  | int => exact ret .int
  | var x | widen x _ | cast x _ =>
    have h := rd x
    simp only [evalStep]
    generalize read s₁.store c₁ x = a at h
    generalize read s₂.store c₂ x = b at h
    cases h with
    | none => exact .stuck
    | some h => exact ret h
  | add x y | lt x y =>
    have h := rd x
    have h' := rd y
    simp only [evalStep]
    generalize read s₁.store c₁ x = a at h
    generalize read s₂.store c₂ x = b at h
    generalize read s₁.store c₁ y = a' at h'
    generalize read s₂.store c₂ y = b' at h'
    cases h with
    | none => exact .stuck
    | some h => cases h' with
      | none => cases h <;> exact .stuck
      | some h' => cases h <;> cases h' <;> first | exact .stuck | exact ret .int | exact ret .bool
  | fnref => exact ret .fnptr
  | lam => exact ret (.clo hc)
  | letE => exact push (.letF hc)
  | loop => exact push (.testF hc)
  | defer => exact push (.deferF hc)
  | trap => exact .trap
  | assign x y =>
    have h := hc.env x
    have hx := rd x
    have hy := rd y
    simp only [evalStep]
    generalize read s₁.store c₁ x = a at hx
    generalize read s₂.store c₂ x = b at hx
    generalize read s₁.store c₁ y = a' at hy
    generalize read s₂.store c₂ y = b' at hy
    generalize c₁.env x = i at h
    generalize c₂.env x = j at h
    cases h with
    | none => exact .stuck
    | some h => cases hx with
      | none => exact .stuck
      | some hx => cases hy with
        | none => exact .stuck
        | some hy =>
          obtain ⟨a, b, h1, h2, h3⟩ := ht.store.cells _ _ h
          simp only [h1, h2]
          exact .next .refl ⟨⟨ht.store.set h ⟨h3.tag, h3.heap, .some hy⟩, ht.hs, ht.ks⟩, .ret .unit, hk⟩
  | ite x a b =>
    have h := rd x
    simp only [evalStep]
    generalize read s₁.store c₁ x = a at h
    generalize read s₂.store c₂ x = b at h
    cases h with
    | none => exact .stuck
    | some h => cases h with
      | bool => exact .next .refl ⟨⟨ht.store, ht.hs, ht.ks⟩, .eval hc, hk⟩
      | _ => exact .stuck
  | addr x =>
    have h := hc.env x
    simp only [evalStep]
    generalize c₁.env x = i at h
    generalize c₂.env x = j at h
    cases h with
    | none => exact .stuck
    | some h => exact ret (.ptr h)
  | load t x =>
    have h := rd x
    simp only [evalStep]
    generalize read s₁.store c₁ x = a at h
    generalize read s₂.store c₂ x = b at h
    cases h with
    | none => exact .stuck
    | some h => cases h with
      | ptr h =>
        obtain ⟨⟨t₁, p₁, u₁⟩, ⟨t₂, p₂, u₂⟩, h1, h2, h3, h4, h5⟩ := ht.store.cells _ _ h
        cases h3; cases h4
        simp only [h1, h2]
        cases h5 with
        | none => exact .trap
        | some h5 =>
          dsimp only
          split
          · exact ret h5
          · exact .trap
      | _ => exact .stuck
  | store t x y =>
    have h := rd x
    have h' := rd y
    simp only [evalStep]
    generalize read s₁.store c₁ x = a at h
    generalize read s₂.store c₂ x = b at h
    generalize read s₁.store c₁ y = a' at h'
    generalize read s₂.store c₂ y = b' at h'
    cases h with
    | none => exact .stuck
    | some h => cases h' with
      | none => cases h <;> exact .stuck
      | some h' => cases h with
        | ptr h =>
          obtain ⟨⟨t₁, p₁, u₁⟩, ⟨t₂, p₂, u₂⟩, h1, h2, h3, h4, h5⟩ := ht.store.cells _ _ h
          cases h3; cases h4
          simp only [h1, h2]
          cases h5 with
          | none => exact .trap
          | some h5 =>
            dsimp only
            split
            · exact .next .refl ⟨⟨ht.store.set h ⟨rfl, rfl, .some h'⟩, ht.hs, ht.ks⟩, .ret .unit, hk⟩
            · exact .trap
        | _ => exact .stuck
  | new t x =>
    have h := rd x
    simp only [evalStep]
    generalize read s₁.store c₁ x = a at h
    generalize read s₂.store c₂ x = b at h
    cases h with
    | none => exact .stuck
    | some h =>
      obtain ⟨t₁, t₂, e₁, e₂, hk⟩ := hk
      exact .next Two.le_new ⟨⟨ht.store.push ⟨rfl, rfl, .some h⟩, ht.hs.mono Two.le_new, ht.ks.mono Two.le_new⟩,
        .ret (.ptr Two.new_new), t₁, t₂, e₁, e₂, hk.mono Two.le_new⟩
  | free x =>
    have h := rd x
    simp only [evalStep]
    generalize read s₁.store c₁ x = a at h
    generalize read s₂.store c₂ x = b at h
    cases h with
    | none => exact .stuck
    | some h => cases h with
      | ptr h =>
        obtain ⟨⟨t₁, p₁, u₁⟩, ⟨t₂, p₂, u₂⟩, h1, h2, h3, h4, h5⟩ := ht.store.cells _ _ h
        cases h3; cases h4
        simp only [h1, h2]
        cases h5 with
        | none => cases p₁ <;> exact .trap
        | some h5 => cases p₁ with
          | false => exact .trap
          | true => exact .next .refl ⟨⟨ht.store.kill h, ht.hs, ht.ks⟩, .ret .unit, hk⟩
      | _ => exact .stuck
  | callP f x =>
    have h := rd f
    have h' := rd x
    simp only [evalStep]
    generalize read s₁.store c₁ f = a at h
    generalize read s₂.store c₂ f = b at h
    generalize read s₁.store c₁ x = a' at h'
    generalize read s₂.store c₂ x = b' at h'
    cases h with
    | none => exact .stuck
    | some h => cases h' with
      | none => cases h <;> exact .stuck
      | some h' => cases h with
        | fnptr =>
          dsimp only
          split
          · refine .next Two.le_new (enter_two ht hk ⟨fun _ => .none, fun e => ?_, .none, fun _ => .none⟩ h')
            dsimp only
            split
            · exact hc.ev e
            · exact .none
          · exact .stuck
        | _ => exact .stuck
  | callC f x =>
    have h := rd f
    have h' := rd x
    simp only [evalStep]
    generalize read s₁.store c₁ f = a at h
    generalize read s₂.store c₂ f = b at h
    generalize read s₁.store c₁ x = a' at h'
    generalize read s₂.store c₂ x = b' at h'
    cases h with
    | none => exact .stuck
    | some h => cases h' with
      | none => cases h <;> exact .stuck
      | some h' => cases h with
        | clo hd =>
          refine .next Two.le_new (enter_two ht hk ⟨hd.env, fun e => ?_, .none, fun _ => .none⟩ h')
          dsimp only
          split
          · exact hc.ev e
          · exact hd.ev e
        | _ => exact .stuck
  | perform e op x =>
    have h := rd x
    simp only [evalStep]
    generalize read s₁.store c₁ x = a at h
    generalize read s₂.store c₂ x = b at h
    cases h with
    | none => exact .stuck
    | some h => exact perform_two H H' ht hk hc h
  | handle e t p k clause body =>
    obtain ⟨t₁, t₂, e₁, e₂, hk⟩ := hk
    refine .next .refl ⟨⟨ht.store, ht.hs.push ⟨rfl, rfl, rfl, hc⟩, ht.ks⟩, .eval ⟨hc.env, fun e' => ?_, hc.cur, hc.lbl⟩,
      _ :: t₁, _ :: t₂, by simp only [e₁]; rfl, by simp only [e₂]; rfl, .cons (.withF ht.hs.mark) hk⟩
    by_cases q : e' = e
    · simp only [GammaCore.upd, q, ite_true]; exact .some ht.hs.mark
    · simp only [GammaCore.upd, q, ite_false]; exact hc.ev e'
  | label l t body =>
    obtain ⟨t₁, t₂, e₁, e₂, hk⟩ := hk
    refine .next .refl ⟨⟨ht.store, ht.hs.push ⟨rfl, rfl, rfl, hc⟩, ht.ks⟩, .eval ⟨hc.env, hc.ev, hc.cur, fun e' => ?_⟩,
      _ :: t₁, _ :: t₂, by simp only [e₁]; rfl, by simp only [e₂]; rfl, .cons (.withF ht.hs.mark) hk⟩
    by_cases q : e' = l
    · simp only [GammaCore.upd, q, ite_true]; exact .some ht.hs.mark
    · simp only [GammaCore.upd, q, ite_false]; exact hc.lbl e'
  | leave l x =>
    have h := hc.lbl l
    have h' := rd x
    simp only [evalStep]
    generalize c₁.lbl l = a at h
    generalize c₂.lbl l = b at h
    generalize read s₁.store c₁ x = a' at h'
    generalize read s₂.store c₂ x = b' at h'
    cases h <;> cases h' <;> first | exact .stuck | exact unw (.exit ‹_› ‹_›)
  | brk x =>
    have h := hc.cur
    have h' := rd x
    simp only [evalStep]
    generalize c₁.cur = a at h
    generalize c₂.cur = b at h
    generalize read s₁.store c₁ x = a' at h'
    generalize read s₂.store c₂ x = b' at h'
    cases h <;> cases h' <;> first | exact .stuck | exact unw (.exit ‹_› ‹_›)
  | resume k x =>
    have h := hc.cur
    have h' := rd k
    have h'' := rd x
    simp only [evalStep]
    generalize c₁.cur = a at h
    generalize c₂.cur = b at h
    generalize read s₁.store c₁ k = a' at h'
    generalize read s₂.store c₂ k = b' at h'
    generalize read s₁.store c₁ x = a'' at h''
    generalize read s₂.store c₂ x = b'' at h''
    cases h with
    | none => exact .stuck
    | some h => cases h' with
      | none => exact .stuck
      | some h' => cases h'' with
        | none => cases h' <;> exact .stuck
        | some h'' => cases h' <;> first | exact .stuck | exact unw (.resume h ‹_› h'')
  | cancel k =>
    have h := hc.cur
    have h' := rd k
    simp only [evalStep]
    generalize c₁.cur = a at h
    generalize c₂.cur = b at h
    generalize read s₁.store c₁ k = a' at h'
    generalize read s₂.store c₂ k = b' at h'
    cases h with
    | none => exact .stuck
    | some h => cases h' with
      | none => exact .stuck
      | some h' => cases h' with
        | cont hf =>
          rcases ht.ks.at hf h with ⟨a₁, a₂, h1, h2, h3⟩ | ⟨⟨n₁, g₁⟩, ⟨n₂, g₂⟩, h1, h2, h3, h4⟩ | ⟨h1, h2⟩
          · simp only [h1, h2, ite_true]
            obtain ⟨t₁, t₂, e₁, e₂, hk⟩ := hk
            exact .next .refl ⟨⟨ht.store, ht.hs, ht.ks.consume hf⟩, .unw .base, a₁ ++ .baseF _ :: t₁,
              a₂ ++ .baseF _ :: t₂, by simp [e₁], by simp [e₂], h3.append (.cons (.baseF h) hk)⟩
          · simp only [h1, h2]
            dsimp only at h3 h4
            cases g₁ <;> cases g₂ <;> simp_all <;> exact .trap
          · simp only [h1, h2]; exact .stuck
        | _ => exact .stuck

theorem ret_two (ht : TablesR w o₁ o₂ s₁ s₂)
    (e₁ : s₁.stk = f₁ :: t₁ ++ k₁) (e₂ : s₂.stk = f₂ :: t₂ ++ k₂) (hf : FrameR w f₁ f₂)
    (hk : StackR w t₁ t₂) (hv : ValR w v₁ v₂) :
    ResR w o₁ o₂ k₁ k₂ (retStep s₁ v₁) (retStep s₂ v₂) := by
  simp only [retStep, e₁, e₂, List.cons_append]
  have go : ∀ {m₁ m₂ : Mode} {r₁ r₂}, ModeR w m₁ m₂ →
      ResR w o₁ o₂ k₁ k₂ (.next { s₁ with mode := m₁, stk := t₁ ++ k₁, ran := r₁ })
        (.next { s₂ with mode := m₂, stk := t₂ ++ k₂, ran := r₂ }) :=
    fun h => .next .refl ⟨⟨ht.store, ht.hs, ht.ks⟩, h, t₁, t₂, rfl, rfl, hk⟩
  cases hf with
  | letF hc => exact .next Two.le_new (enter_two (s₁ := { s₁ with stk := t₁ ++ k₁ })
      (s₂ := { s₂ with stk := t₂ ++ k₂ }) ⟨ht.store, ht.hs, ht.ks⟩ ⟨t₁, t₂, rfl, rfl, hk⟩ hc hv)
  | scopeF hb => exact .next .refl ⟨⟨ht.store.kill hb, ht.hs, ht.ks⟩, .ret hv, t₁, t₂, rfl, rfl, hk⟩
  | deferF hc => exact .next .refl ⟨⟨ht.store, ht.hs, ht.ks⟩, .eval hc, _ :: t₁, _ :: t₂, rfl, rfl,
      .cons (.retF hv) hk⟩
  | retF hw => exact go (.ret hw)
  | withF hm =>
    have hn := ht.ks.newest hm
    dsimp only
    generalize newest _ s₁.ks = a at hn
    generalize newest _ s₂.ks = b at hn
    cases hn with
    | none => exact go (.ret hv)
    | some => exact .trap
  | testF hc =>
    cases hv with
    | bool =>
      rename_i b
      cases b with
      | true => exact .next .refl ⟨⟨ht.store, ht.hs, ht.ks⟩, .eval hc, _ :: t₁, _ :: t₂, rfl, rfl,
          .cons (.againF hc) hk⟩
      | false => exact go (.ret .unit)
    | _ => exact .stuck
  | againF hc => exact go (.eval hc)
  | unwF ha => exact go (.unw ha)
  | baseF => exact go (.ret .unit)

theorem pass_two (ht : TablesR w o₁ o₂ s₁ s₂) (hk : StackR w t₁ t₂) (ha : ActR w a₁ a₂)
    (hm : w.Mark n₁ n₂) :
    ResR w o₁ o₂ k₁ k₂ (passWith s₁ a₁ n₁ (t₁ ++ k₁)) (passWith s₂ a₂ n₂ (t₂ ++ k₂)) := by
  have hn := ht.ks.newest hm
  unfold passWith
  generalize newest n₁ s₁.ks = a at hn
  generalize newest n₂ s₂.ks = b at hn
  cases hn with
  | none => exact .next .refl ⟨⟨ht.store, ht.hs, ht.ks⟩, .unw ha, t₁, t₂, rfl, rfl, hk⟩
  | some hn =>
    rename_i x y
    obtain ⟨i₁, g₁⟩ := x
    obtain ⟨i₂, g₂⟩ := y
    exact .next .refl ⟨⟨ht.store, ht.hs, ht.ks.consume hn.1⟩, .unw .base,
      g₁ ++ .baseF n₁ :: .unwF none a₁ :: .withF n₁ :: t₁,
      g₂ ++ .baseF n₂ :: .unwF none a₂ :: .withF n₂ :: t₂, by simp, by simp,
      hn.2.append (.cons (.baseF hm) (.cons (.unwF ha) (.cons (.withF hm) hk)))⟩

theorem unw_two (ht : TablesR w o₁ o₂ s₁ s₂)
    (e₁ : s₁.stk = f₁ :: t₁ ++ k₁) (e₂ : s₂.stk = f₂ :: t₂ ++ k₂) (hf : FrameR w f₁ f₂)
    (hk : StackR w t₁ t₂) (ha : ActR w a₁ a₂) :
    ResR w o₁ o₂ k₁ k₂ (unwStep s₁ a₁) (unwStep s₂ a₂) := by
  simp only [unwStep, e₁, e₂, List.cons_append]
  have go : ∀ {m₁ m₂ : Mode}, ModeR w m₁ m₂ →
      ResR w o₁ o₂ k₁ k₂ (.next { s₁ with mode := m₁, stk := t₁ ++ k₁ })
        (.next { s₂ with mode := m₂, stk := t₂ ++ k₂ }) :=
    fun h => .next .refl ⟨⟨ht.store, ht.hs, ht.ks⟩, h, t₁, t₂, rfl, rfl, hk⟩
  cases hf with
  | letF | testF | againF => exact go (.unw ha)
  | retF | unwF => exact .trap
  | scopeF hb => exact .next .refl ⟨⟨ht.store.kill hb, ht.hs, ht.ks⟩, .unw ha, t₁, t₂, rfl, rfl, hk⟩
  | deferF hc => exact .next .refl ⟨⟨ht.store, ht.hs, ht.ks⟩, .eval hc, _ :: t₁, _ :: t₂, rfl, rfl,
      .cons (.unwF ha) hk⟩
  | baseF => cases ha with
    | base => exact go (.ret .unit)
    | exit h1 h2 => exact go (.unw (.exit h1 h2))
    | resume h1 h2 h3 => exact go (.unw (.resume h1 h2 h3))
  | withF hm =>
    rename_i n₁ n₂
    cases ha with
    | base => exact pass_two ht hk .base hm
    | exit h1 h2 =>
      rename_i m₁ m₂ _ _
      by_cases q : m₁ = n₁
      · have q' := (h1.iff hm).1 q
        subst q; subst q'
        have hn := ht.ks.newest hm
        simp only [ite_true]
        generalize newest _ s₁.ks = a at hn
        generalize newest _ s₂.ks = b at hn
        cases hn with
        | none => exact go (.ret h2)
        | some => exact .trap
      · simp only [ite_eq_right q, ite_eq_right fun e => q ((h1.iff hm).2 e)]
        exact pass_two ht hk (.exit h1 h2) hm
    | resume h1 h2 h3 =>
      rename_i m₁ m₂ i₁ i₂ _ _
      by_cases q : m₁ = n₁
      · have q' := (h1.iff hm).1 q
        subst q; subst q'
        simp only [ite_true]
        rcases ht.ks.at h2 h1 with ⟨a₁, a₂, g1, g2, g3⟩ | ⟨⟨n₁, g₁⟩, ⟨n₂, g₂⟩, g1, g2, g3, g4⟩ | ⟨g1, g2⟩
        · simp only [g1, g2, ite_true]
          exact .next .refl ⟨⟨ht.store, ht.hs, ht.ks.consume h2⟩, .ret h3, a₁ ++ .withF _ :: t₁,
            a₂ ++ .withF _ :: t₂, by simp, by simp, g3.append (.cons (.withF hm) hk)⟩
        · simp only [g1, g2]
          dsimp only at g3 g4
          cases g₁ <;> cases g₂ <;> simp_all <;> exact .trap
        · simp only [g1, g2]; exact .stuck
      · simp only [ite_eq_right q, ite_eq_right fun e => q ((h1.iff hm).2 e)]
        exact pass_two ht hk (.resume h1 h2 h3) hm

/-! ## A call -/

/-- Whether the call that began on a stack of `n` frames is over in `s`. -/
def State.over (n : Nat) (s : State) : Bool :=
  s.stk.length == n && match s.mode with | .eval .. => false | _ => true

/-- At most `n` steps of a call that began on a stack of `base` frames; it stops at the end of
the call. -/
def runCall (S : Sigs) (F : List FnDef) (base : Nat) : Nat → State → Res
  | 0, s => .next s
  | n + 1, s => if s.over base then .next s else match step S F s with
    | .next s' => runCall S F base n s'
    | r => r

theorem State.over_cons {s : State} {f : Frame} {t k : Stack} (h : s.stk = f :: t ++ k) : s.over k.length = false := by
  have : (s.stk.length == k.length) = false := by rw [h]; simp; omega
  simp [State.over, this]

theorem step_two (H : Older w.H₁ k₁) (H' : Older w.H₂ k₂) (h : StateR w o₁ o₂ k₁ k₂ s₁ s₂) :
    s₁.over k₁.length = s₂.over k₂.length ∧
    (s₁.over k₁.length = false → ResR w o₁ o₂ k₁ k₂ (step S F s₁) (step S F s₂)) := by
  obtain ⟨m₁, st₁, _, _, _, _, _⟩ := s₁
  obtain ⟨m₂, st₂, _, _, _, _, _⟩ := s₂
  obtain ⟨ht, hm, t₁, t₂, e₁, e₂, hk⟩ := h
  dsimp only at hm e₁ e₂
  cases hm with
  | eval hc =>
    exact ⟨by simp [State.over], fun _ => eval_two H H' ht ⟨t₁, t₂, e₁, e₂, hk⟩ hc _⟩
  | ret hv =>
    cases hk with
    | nil => subst e₁; subst e₂; simp [State.over]
    | cons hf hk =>
      subst e₁; subst e₂
      exact ⟨by rw [State.over_cons rfl, State.over_cons rfl], fun _ => ret_two ht rfl rfl hf hk hv⟩
  | unw ha =>
    cases hk with
    | nil => subst e₁; subst e₂; simp [State.over]
    | cons hf hk =>
      subst e₁; subst e₂
      exact ⟨by rw [State.over_cons rfl, State.over_cons rfl], fun _ => unw_two ht rfl rfl hf hk ha⟩

theorem ResR.widen (hw : w.Le w') (h : ResR w' o₁ o₂ k₁ k₂ a b) : ResR w o₁ o₂ k₁ k₂ a b := by
  cases h with
  | next h h' => exact .next (hw.trans h) h'
  | trap => exact .trap
  | stuck => exact .stuck

theorem run_two (n : Nat) : ∀ {w s₁ s₂}, Older w.H₁ k₁ → Older w.H₂ k₂ → StateR w o₁ o₂ k₁ k₂ s₁ s₂ →
    ResR w o₁ o₂ k₁ k₂ (runCall S F k₁.length n s₁) (runCall S F k₂.length n s₂) := by
  induction n with
  | zero => intro w s₁ s₂ _ _ h; exact .next .refl h
  | succ n ih =>
    intro w s₁ s₂ H H' h
    obtain ⟨h1, h2⟩ := step_two (S := S) (F := F) H H' h
    unfold runCall
    rw [← h1]
    split
    · exact .next .refl h
    · rename_i q
      have h2 := h2 (by simpa using q)
      generalize step S F s₁ = a at h2
      generalize step S F s₂ = b at h2
      cases h2 with
      | next hw h => exact (ih (hw.H₁ ▸ H) (hw.H₂ ▸ H') h).widen hw
      | trap => exact .trap
      | stuck => exact .stuck

/-- `s`, about to run the body of `d` with argument `v`. -/
def State.called (s : State) (c : Ctx) (d : FnDef) (v : Val) : State :=
  enter s ⟨fun _ => none, fun e => if e ∈ d.es then c.ev e else none, none, fun _ => none,
    ⟨s.nextCall, d.es, c.ev, none⟩⟩ d.param d.arg v d.body

theorem called_step (hf : read s.store c f = some (.fnptr n)) (hd : F[n]? = some d)
    (hx : read s.store c x = some v) : evalStep S F s c (.callP f x) = .next (s.called c d v) := by
  simp [evalStep, hf, hx, hd, State.called]

/-- The tables of `s` are in order: no fiber and no `with` is of a handler yet to come. -/
structure State.Tidy (s : State) : Prop where
  ks : ∀ (k : Nat) c, s.ks[k]? = some c → c.m < s.hs.length
  stk : Older s.hs.length s.stk

/-- Two calls that begin in `s₁` and `s₂`, where `β` says which objects stand for each other. -/
def Two.start (s₁ s₂ : State) (β : Id → Id → Prop) : Two :=
  ⟨s₁.hs.length, s₂.hs.length, s₁.ks.length, s₂.ks.length, β, β⟩

/-- **A function without effects is pure.** Call `d`, which declares no effects, in `s₁` and in
`s₂`, where `β` pairs the objects that the arguments reach, one to one, and those hold the
same. After any number of steps the calls are at the same point: both still run, or both have
returned the same value, or both have trapped. The paired objects hold the same then too, and
every other object from before the calls is unchanged (`StoreR`). -/
theorem pure (hd : d.es = []) (T₁ : s₁.Tidy) (T₂ : s₂.Tidy)
    (cells : ∀ i j, β i j → ∃ a b, s₁.store[i]? = some a ∧ s₂.store[j]? = some b ∧
      CellR (.start s₁ s₂ β) a b)
    (left : ∀ i j j', β i j → β i j' → j = j') (right : ∀ i i' j, β i j → β i' j → i = i')
    (hv : ValR (.start s₁ s₂ β) v₁ v₂) (n : Nat) :
    ResR (.start s₁ s₂ β) s₁.store s₂.store s₁.stk s₂.stk
      (runCall S F s₁.stk.length n (s₁.called c₁ d v₁))
      (runCall S F s₂.stk.length n (s₂.called c₂ d v₂)) := by
  have ht : TablesR (.start s₁ s₂ β) s₁.store s₂.store s₁ s₂ :=
    ⟨⟨cells, left, right, fun _ _ h _ => h, fun _ _ _ => rfl, fun _ _ _ => rfl, Nat.le_refl _, Nat.le_refl _⟩,
      ⟨⟨0, rfl, rfl⟩, fun j => by simp [Two.start]; exact .none⟩,
      ⟨⟨0, rfl, rfl⟩, fun j => by simp [Two.start]; exact .none,
        fun k c _ h => T₁.ks k c h, fun k c _ h => T₂.ks k c h⟩⟩
  have := enter_two (e := d.body) (x := d.param) (t := d.arg) (k₁ := s₁.stk) (k₂ := s₂.stk) ht
    ⟨[], [], rfl, rfl, .nil⟩
    (c₁ := ⟨fun _ => none, fun e => if e ∈ d.es then c₁.ev e else none, none, fun _ => none, ⟨s₁.nextCall, d.es, c₁.ev, none⟩⟩)
    (c₂ := ⟨fun _ => none, fun e => if e ∈ d.es then c₂.ev e else none, none, fun _ => none, ⟨s₂.nextCall, d.es, c₂.ev, none⟩⟩)
    ⟨fun _ => .none, fun e => by simp [hd]; exact .none, .none, fun _ => .none⟩ hv
  exact (run_two n T₁.stk T₂.stk this).widen Two.le_new

/-- And it changes only what its argument reaches: `R` holds of the objects that `v` leads to. -/
theorem changes_only (hd : d.es = []) (T : s.Tidy) {R : Id → Prop}
    (cells : ∀ i, R i → ∃ a, s.store[i]? = some a ∧ CellR (.start s s fun i j => i = j ∧ R i) a a)
    (hv : ValR (.start s s fun i j => i = j ∧ R i) v v)
    (h : runCall S F s.stk.length n (s.called c d v) = .next s') (i : Id) (hi : i < s.store.length)
    (hr : ¬ R i) : s'.store[i]? = s.store[i]? := by
  have := pure (S := S) (F := F) (c₁ := c) (c₂ := c) hd T T (β := fun i j => i = j ∧ R i)
    (by rintro i _ ⟨rfl, h⟩; obtain ⟨a, h1, h2⟩ := cells i h; exact ⟨a, a, h1, h1, h2⟩)
    (by rintro i j j' ⟨rfl, _⟩ ⟨rfl, _⟩; rfl) (by rintro i i' j ⟨rfl, _⟩ ⟨rfl, _⟩; rfl) hv n
  rw [h] at this
  cases this with
  | next hw h => exact h.tables.store.rest₁ i hi fun j hj => hr (by rw [hw.β₀] at hj; exact hj.2)

/-- info: 'GammaCore.pure' depends on axioms: [propext, Classical.choice, Quot.sound] -/
#guard_msgs in #print axioms pure

end GammaCore
