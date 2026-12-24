import GammaCore.Lemmas

/-!
# Cleanup happens exactly once

`cleanup`: when a program finishes, every `defer` that it reached has run to its end, once,
and no fiber is left suspended (§8.8, §14.4). A trap is not finishing: it runs nothing.

The theorem needs no typing rule. It holds of every program that the machine runs, since it is
the checks at the end of a `with` and at the end of a deferred expression that make it true.
-/

namespace GammaCore

variable {S : Sigs} {F : List FnDef}

/-! ## Each `defer` is in one place -/

/-- Whether the frame is of `defer` number `i`: waiting, or running. -/
def Frame.of (i : Nat) : Frame → Nat
  | .deferF n .. | .retF n _ | .unwF (some n) _ => if n = i then 1 else 0
  | _ => 0

def count (i : Nat) : Stack → Nat
  | [] => 0
  | f :: k => f.of i + count i k

def countK (i : Nat) : List Cont → Nat
  | [] => 0
  | c :: r => (match c.seg with | some s => count i s | none => 0) + countK i r

theorem count_append : count i (s ++ k) = count i s + count i k := by
  induction s with
  | nil => simp [count]
  | cons f s ih => simp [count, ih, Nat.add_assoc]

theorem countK_append : countK i (a ++ b) = countK i a + countK i b := by
  induction a with
  | nil => simp [countK]
  | cons c a ih => simp only [List.cons_append, countK, ih]; omega

theorem countK_consume : ∀ (ks : List Cont) (k : Nat), ks[k]? = some ⟨m, some s⟩ →
    countK i ks = count i s + countK i (consume ks k) := by
  intro ks
  induction ks with
  | nil => intro k h; simp at h
  | cons c r ih =>
    intro k h
    cases k with
    | zero =>
      simp only [List.getElem?_cons_zero, Option.some.injEq] at h
      subst h
      simp [consume, countK]
    | succ k =>
      simp only [List.getElem?_cons_succ] at h
      have := ih k h
      simp only [consume, h, List.getElem?_cons_succ, List.set_cons_succ, countK] at this ⊢
      omega

/-! ## A suspended fiber can still be reached

The `with` of a suspended fiber is on the stack, or in a fiber suspended after it. So when the
stack is empty no fiber is: there would be no last one. -/

def Reached (k : Stack) (ks : List Cont) : Prop :=
  ∀ (i : Nat) m s, ks[i]? = some ⟨m, some s⟩ → Frame.withF m ∈ k ∨
    ∃ (j : Nat) (m' : Mark) (s' : Stack), i < j ∧ ks[j]? = some ⟨m', some s'⟩ ∧ Frame.withF m ∈ s'

structure Clean (k : Stack) (ks : List Cont) (defers : Nat) (ran : List Nat) : Prop where
  once : ∀ i, count i k + countK i ks + ran.count i = if i < defers then 1 else 0
  reached : Reached k ks

theorem Reached.weaken (h : Reached k ks) (hk : ∀ m, Frame.withF m ∈ k → Frame.withF m ∈ k') :
    Reached k' ks := fun i m s hi => (h i m s hi).imp (hk m) id

theorem newest_none {n : Mark} : ∀ (ks : List Cont) (j : Nat), newest.go n ks j = none →
    ∀ (i : Nat) (s : Stack), ks[i]? ≠ some ⟨n, some s⟩ := by
  intro ks
  induction ks with
  | nil => intro j _ i s; simp
  | cons c r ih =>
    intro j h i s
    simp only [newest.go] at h
    split at h
    · cases h
    · rename_i hr
      cases i with
      | zero =>
        intro hc
        simp only [List.getElem?_cons_zero, Option.some.injEq] at hc
        subst hc
        simp at h
      | succ i => simpa using ih _ hr i s

theorem consume_get {i j : Nat} (h : (consume ks i)[j]? = some ⟨m, some s⟩) :
    j ≠ i ∧ ks[j]? = some ⟨m, some s⟩ := by
  unfold consume at h
  split at h
  · rename_i hn
    refine ⟨fun e => ?_, h⟩
    rw [e, hn] at h; cases h
  · rename_i c hc
    rw [List.getElem?_set] at h
    split at h
    · split at h <;> simp at h
    · rename_i hne; exact ⟨fun e => hne e.symm, h⟩

/-- The frames of a suspended fiber go back on the stack. -/
theorem Reached.splice (h : Reached k ks) (hi : ks[i]? = some ⟨m, some s⟩)
    (hs : ∀ x, Frame.withF x ∈ s → Frame.withF x ∈ k') (hk : ∀ x, Frame.withF x ∈ k → Frame.withF x ∈ k') :
    Reached k' (consume ks i) := by
  intro j x t hj
  obtain ⟨_, hj⟩ := consume_get hj
  rcases h j x t hj with h | ⟨l, m', s', h1, h2, h3⟩
  · exact .inl (hk _ h)
  · by_cases e : l = i
    · subst e
      rw [hi] at h2
      cases h2
      exact .inl (hs _ h3)
    · refine .inr ⟨l, m', s', h1, ?_, h3⟩
      unfold consume
      rw [hi]
      simp only
      rw [List.getElem?_set_ne (fun h => e h.symm)]
      exact h2

theorem Clean.splice (h : Clean k ks d r) (hi : ks[i]? = some ⟨m, some s⟩)
    (hc : ∀ i, count i k' = count i s + count i k)
    (hs : ∀ x, Frame.withF x ∈ s → Frame.withF x ∈ k') (hk : ∀ x, Frame.withF x ∈ k → Frame.withF x ∈ k') :
    Clean k' (consume ks i) d r where
  once := by
    intro j
    have h1 := h.once j
    rw [countK_consume ks i hi] at h1
    rw [hc j]; omega
  reached := h.reached.splice hi hs hk

/-- The frames above a `with` are suspended. -/
theorem Clean.suspend (h : Clean (s ++ .withF m :: k) ks d r) :
    Clean (.withF m :: k) (ks ++ [⟨m, some s⟩]) d r where
  once := by
    intro j
    have := h.once j
    simp only [count_append, countK_append, countK] at this ⊢
    omega
  reached := by
    intro i x t hi
    rw [List.getElem?_append] at hi
    split at hi
    · rename_i hl
      rcases h.reached i x t hi with h | ⟨j, m', s', h1, h2, h3⟩
      · rcases List.mem_append.1 h with h | h
        · exact .inr ⟨ks.length, m, s, hl, by simp, h⟩
        · exact .inl h
      · refine .inr ⟨j, m', s', h1, ?_, h3⟩
        rw [List.getElem?_append_left (List.getElem?_eq_some_iff.1 h2).1, h2]
    · cases hd : i - ks.length with
      | zero => rw [hd] at hi; cases hi; exact .inl (List.mem_cons_self ..)
      | succ n => rw [hd] at hi; simp at hi

/-- Frames come and go that are of no `defer`, and no `with` goes. -/
theorem Clean.frames (h : Clean k ks d r) (hc : ∀ i, count i k' = count i k)
    (hk : ∀ x, Frame.withF x ∈ k → Frame.withF x ∈ k') : Clean k' ks d r :=
  ⟨fun i => by rw [hc i]; exact h.once i, h.reached.weaken hk⟩

/-- A `with` of which no fiber is suspended ends. -/
theorem Clean.pop (h : Clean (.withF n :: k) ks d r) (hn : newest n ks = none) : Clean k ks d r where
  once := fun i => by have := h.once i; simpa [count, Frame.of] using this
  reached := by
    intro i m s hi
    refine (h.reached i m s hi).imp (fun hm => ?_) id
    rcases List.mem_cons.1 hm with e | hm
    · cases e; exact absurd hi (newest_none ks 0 hn i s)
    · exact hm

/-! ## Steps -/

def State.Clean (s : State) : Prop := GammaCore.Clean s.stk s.ks s.defers s.ran

def Res.Clean : Res → Prop
  | .next s => s.Clean
  | _ => True

theorem performOp_clean {s : State} (h : s.Clean) : (performOp S s c e op v).Clean := by
  unfold performOp
  split
  · trivial
  split
  · trivial
  split
  · split
    · trivial
    · rename_i hs
      split
      · trivial
      split
      · trivial
      obtain ⟨k', rfl, hk⟩ := split_eq hs
      unfold State.Clean at h
      rw [hk] at h
      exact h.suspend.frames (fun i => by simp [enter, count, Frame.of])
        (fun x hx => by simpa [enter] using hx)
  · exact h.frames (fun i => by simp [enter, count, Frame.of]) (fun x hx => by simpa [enter] using hx)

theorem evalStep_clean {s : State} (h : s.Clean) : (evalStep S F s c e).Clean := by
  have same : ∀ {md st hs f}, (∀ i, Frame.of i f = 0) →
      GammaCore.Clean (f :: s.stk) s.ks s.defers s.ran ∧ (State.mk md s.stk st hs s.ks s.defers s.ran).Clean :=
    fun hf => ⟨h.frames (fun i => by simp [count, hf]) (fun _ h => List.mem_cons_of_mem _ h), h⟩
  cases e with
  | perform e op x =>
    simp only [evalStep]
    split
    · exact performOp_clean h
    · trivial
  | defer d body =>
    refine ⟨fun i => ?_, h.reached.weaken fun _ h => List.mem_cons_of_mem _ h⟩
    have := h.once i
    simp only [count, Frame.of]
    by_cases e : s.defers = i
    · subst e
      simp only [Nat.lt_irrefl, ite_false] at this
      simp; omega
    · simp only [ite_eq_right e]
      split at this <;> split <;> omega
  | cancel k =>
    simp only [evalStep]
    split
    · split
      · rename_i hk
        split
        · rename_i e; subst e
          exact h.splice hk (fun i => by simp [count_append, count, Frame.of])
            (fun x hx => by simp [hx]) (fun x hx => by simp [hx])
        · trivial
      · trivial
      · trivial
    · trivial
  | _ =>
    simp only [evalStep]
    repeat' split
    all_goals first
      | trivial
      | exact h
      | exact h.frames (fun i => by simp [enter, count, Frame.of]) (fun x hx => by simp [enter, hx])

theorem retStep_clean {s : State} (h : s.Clean) : (retStep s v).Clean := by
  unfold State.Clean at h
  unfold retStep
  split <;> rename_i hk <;> (try rw [hk] at h)
  · trivial
  · exact h.frames (fun i => by simp [enter, count, Frame.of]) (fun x hx => by simpa [enter] using hx)
  · exact h.frames (fun i => by simp [count, Frame.of]) (fun x hx => by simpa using hx)
  · exact h.frames (fun i => by simp [count, Frame.of]) (fun x hx => by simpa using hx)
  · refine ⟨fun i => ?_, h.reached.weaken fun x hx => by simpa using hx⟩
    have := h.once i
    simp only [count, Frame.of] at this
    simp only [List.count_cons, beq_iff_eq]
    omega
  · split
    · trivial
    · rename_i hn; exact h.pop hn
  · split
    · exact h.frames (fun i => by simp [count, Frame.of]) (fun x hx => by simpa using hx)
    · exact h.frames (fun i => by simp [count, Frame.of]) (fun x hx => by simpa using hx)
    · trivial
  · exact h.frames (fun i => by simp [count, Frame.of]) (fun x hx => by simpa using hx)
  · rename_i n _ _
    refine ⟨fun i => ?_, h.reached.weaken fun x hx => by simpa using hx⟩
    have := h.once i
    cases n with
    | none => simpa [count, Frame.of] using this
    | some n =>
      simp only [count, Frame.of] at this
      simp only [Option.toList, List.cons_append, List.nil_append, List.count_cons, beq_iff_eq]
      omega
  · exact h.frames (fun i => by simp [count, Frame.of]) (fun x hx => by simpa using hx)

theorem passWith_clean {s : State} (h : GammaCore.Clean (.withF n :: k) s.ks s.defers s.ran) :
    (passWith s a n k).Clean := by
  unfold passWith
  split
  · rename_i hn
    exact h.splice (newest_some hn) (fun i => by simp [count_append, count, Frame.of])
      (fun x hx => by simp [hx]) (fun x hx => by simp only [List.mem_append]; exact .inr (by simpa using hx))
  · rename_i hn; exact h.pop hn

theorem unwStep_clean {s : State} (h : s.Clean) : (unwStep s a).Clean := by
  unfold State.Clean at h
  unfold unwStep
  split <;> rename_i hk <;> (try rw [hk] at h)
  case h_1 | h_5 | h_6 => trivial
  case h_10 =>
    split
    · split
      · rename_i e; subst e
        split
        · trivial
        · rename_i hn; exact h.pop hn
      · exact passWith_clean h
    · split
      · rename_i e; subst e
        split
        · rename_i hi
          split
          · exact h.splice hi (fun i => by simp [count_append]) (fun x hx => by simp [hx])
              (fun x hx => by simp only [List.mem_append]; exact .inr hx)
          · trivial
        · trivial
        · trivial
      · exact passWith_clean h
    · exact passWith_clean h
  all_goals (try split)
  all_goals exact h.frames (fun i => by simp [count, Frame.of]) (fun x hx => by simpa using hx)

theorem step_clean {s : State} (h : s.Clean) : (step S F s).Clean := by
  unfold step
  split
  · exact evalStep_clean h
  · exact retStep_clean h
  · exact unwStep_clean h

theorem run_clean : ∀ n s, State.Clean s → (run S F n s).Clean
  | 0, _, h => h
  | n + 1, s, h => by
    have h1 := step_clean (S := S) (F := F) h
    unfold run
    split
    · rename_i s' e
      rw [e] at h1
      exact run_clean n s' h1
    · exact h1

/-- What `State.Clean` says of an empty stack. -/
theorem Clean.empty (h : Clean [] ks d r) :
    (∀ i, r.count i = if i < d then 1 else 0) ∧ ∀ c ∈ ks, c.seg = none := by
  have none : ∀ (n i : Nat) (m : Mark) (s : Stack), ks.length - i ≤ n → ks[i]? ≠ some ⟨m, some s⟩ := by
    intro n
    induction n with
    | zero =>
      intro i m s hn hi
      have := (List.getElem?_eq_some_iff.1 hi).1; omega
    | succ n ih =>
      intro i m s hn hi
      rcases h.reached i m s hi with h | ⟨j, m', s', h1, h2, _⟩
      · cases h
      · exact ih j m' s' (by omega) h2
  have all : ∀ c ∈ ks, c.seg = .none := by
    intro c hc
    obtain ⟨i, hi⟩ := List.getElem?_of_mem hc
    obtain ⟨m, seg⟩ := c
    cases seg with
    | none => rfl
    | some s => exact absurd hi (none _ i m s (Nat.le_refl _))
  refine ⟨fun i => ?_, all⟩
  have zero : ∀ l : List Cont, (∀ c ∈ l, c.seg = .none) → countK i l = 0 := by
    intro l
    induction l with
    | nil => intro _; rfl
    | cons c l ih =>
      intro hl
      simp [countK, hl c (List.mem_cons_self ..), ih fun c hc => hl c (List.mem_cons_of_mem _ hc)]
  have := h.once i
  simpa [count, zero ks all] using this

/-- **Cleanup happens exactly once.** When a program finishes, in the state `s`, each of the
`s.defers` deferred expressions that it registered has run to its end exactly once, nothing
else has, and every fiber that was suspended has been resumed or cancelled. -/
theorem cleanup (hr : run S F n (init e) = .next s) (hd : step S F s = .done v) :
    (∀ i, s.ran.count i = if i < s.defers then 1 else 0) ∧ ∀ c ∈ s.ks, c.seg = none := by
  have h : State.Clean s := by
    have := run_clean (S := S) (F := F) n (init e) ⟨fun i => by simp [init, count, countK, List.count_nil],
      fun i m s h => by simp [init] at h⟩
    rwa [hr] at this
  have hk : s.stk = [] := by
    unfold step at hd
    split at hd
    · rename_i c e _
      cases e <;> simp only [evalStep, performOp] at hd <;> (repeat' split at hd) <;> cases hd
    · unfold retStep at hd
      split at hd
      · assumption
      all_goals (repeat' split at hd) <;> cases hd
    · unfold unwStep passWith at hd
      (repeat' split at hd) <;> cases hd
  unfold State.Clean at h
  rw [hk] at h
  exact h.empty

/-- info: 'GammaCore.cleanup' depends on axioms: [propext, Classical.choice, Quot.sound] -/
#guard_msgs in #print axioms cleanup

end GammaCore
