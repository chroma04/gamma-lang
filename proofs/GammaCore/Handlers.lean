import GammaCore.Lemmas

/-!
# No handler intercepts an effect by accident

`resolution`: when code performs an effect, the handler that gets it was installed by a `with`
of the same call; or, if the function's type mentions the effect, is the one that its caller had
for it; or else, in a second-class function, is the one that the effect had where the function
was written (§11.6, §12.7). There is no other case.

`no_interception` is the last case by itself: a callback that performs an effect which its type
does not mention never reaches a handler installed by the function that calls it, nor by any
other call that began after the callback was written.

Like cleanup this needs no typing rule. It is about the numbers and contexts that the machine
notes down (`Call`, `Written`), so read `callP` and `callC` in `Machine.lean` with it.
-/

namespace GammaCore

variable {S : Sigs} {F : List FnDef}

/-- The handler `h`, which has mark `m`, is a right one for `e` in a call. -/
def Call.Right (l : Call) (e : Eff) (m : Mark) (h : Handler) : Prop :=
  h.ctx.call.id = l.id ∨ (e ∈ l.es ∧ l.ev e = some m) ∨
    (e ∉ l.es ∧ ∃ w, l.written = some w ∧ w.ev e = some m ∧ h.ctx.call.id < w.before)

/-- A context is right for the handlers `hs`, when the next call is number `n`. -/
def Ctx.Ok (hs : List Handler) (n : Nat) (c : Ctx) : Prop :=
  c.call.id < n ∧ ∀ e m, c.ev e = some m → ∃ h, hs[m]? = some h ∧ h.eff = some e ∧ c.call.Right e m h

def Val.Ok (hs : List Handler) (n : Nat) : Val → Prop
  | .clo _ _ _ _ d w => d.Ok hs n ∧ ∀ e m h, d.ev e = some m → hs[m]? = some h → h.ctx.call.id < w
  | _ => True

def Act.Ok (hs : List Handler) (n : Nat) : Act → Prop
  | .exit _ v | .resume _ _ v => v.Ok hs n
  | .base => True

def Frame.Ok (hs : List Handler) (n : Nat) : Frame → Prop
  | .letF _ _ _ c | .deferF _ _ c | .testF _ _ c | .againF _ _ c => c.Ok hs n
  | .retF _ v => v.Ok hs n
  | .unwF _ a => a.Ok hs n
  | .scopeF _ | .withF _ | .baseF _ => True

def Mode.Ok (hs : List Handler) (n : Nat) : Mode → Prop
  | .eval c _ => c.Ok hs n
  | .ret v => v.Ok hs n
  | .unw a => a.Ok hs n

/-- All of a state but its mode. -/
structure State.Rest (s : State) : Prop where
  stk : ∀ f ∈ s.stk, f.Ok s.hs s.nextCall
  store : ∀ (i : Nat) c v, s.store[i]? = some c → c.val = some v → v.Ok s.hs s.nextCall
  hs : ∀ (i : Nat) h, s.hs[i]? = some h → h.ctx.Ok s.hs s.nextCall
  ks : ∀ (i : Nat) m k, s.ks[i]? = some ⟨m, some k⟩ → ∀ f ∈ k, f.Ok s.hs s.nextCall

def State.Ok (s : State) : Prop := s.Rest ∧ s.mode.Ok s.hs s.nextCall

def Res.Ok : Res → Prop
  | .next s => s.Ok
  | _ => True

/-! ## More handlers and calls -/

/-- The handlers `hs'` are `hs` and perhaps more. -/
def Extends (hs hs' : List Handler) : Prop := ∀ (i : Nat) h, hs[i]? = some h → hs'[i]? = some h

theorem Ctx.Ok.mono (h : Ctx.Ok hs n c) (hh : Extends hs hs') (hn : n ≤ n') : c.Ok hs' n' :=
  ⟨Nat.lt_of_lt_of_le h.1 hn, fun e m he => by
    obtain ⟨x, h1, h2⟩ := h.2 e m he
    exact ⟨x, hh m x h1, h2⟩⟩

theorem Val.Ok.mono (h : Val.Ok hs n v) (hh : Extends hs hs') (hn : n ≤ n') : v.Ok hs' n' := by
  cases v with
  | clo p a es b d w =>
    refine ⟨h.1.mono hh hn, fun e m x he hx => ?_⟩
    obtain ⟨y, h1, _⟩ := h.1.2 e m he
    obtain rfl : x = y := by simpa [hx] using hh m y h1
    exact h.2 e m x he h1
  | _ => trivial

theorem Act.Ok.mono (h : Act.Ok hs n a) (hh : Extends hs hs') (hn : n ≤ n') : a.Ok hs' n' := by
  cases a with
  | base => trivial
  | _ => exact Val.Ok.mono h hh hn

theorem Frame.Ok.mono (h : Frame.Ok hs n f) (hh : Extends hs hs') (hn : n ≤ n') : f.Ok hs' n' := by
  cases f with
  | letF | deferF | testF | againF => exact Ctx.Ok.mono h hh hn
  | retF => exact Val.Ok.mono h hh hn
  | unwF => exact Act.Ok.mono h hh hn
  | _ => trivial

theorem Extends.refl : Extends hs hs := fun _ _ h => h

theorem Extends.push : Extends hs (hs ++ [h]) := by
  intro i x hi
  rw [List.getElem?_append_left (List.getElem?_eq_some_iff.1 hi).1, hi]

theorem get_push {l : List α} {a x : α} {i : Nat} (h : (l ++ [a])[i]? = some x) : l[i]? = some x ∨ x = a := by
  rw [List.getElem?_append] at h
  split at h
  · exact .inl h
  · cases hd : i - l.length with
    | zero => rw [hd] at h; exact .inr (by simpa using h.symm)
    | succ n => rw [hd] at h; simp at h

/-! ## Steps -/

theorem kill_length : (kill st i).length = st.length := by
  unfold kill; split <;> simp

/-- Other frames, all of them right. -/
theorem State.Rest.restack {s : State} (h : s.Rest) (hk : ∀ f ∈ k, f.Ok s.hs s.nextCall)
    (hx : ∀ (i : Nat) m t, ks'[i]? = some ⟨m, some t⟩ → ∀ f ∈ t, f.Ok s.hs s.nextCall)
    (md : Mode) (d : Nat) (r : List Nat) :
    State.Rest ⟨md, k, s.store, s.hs, ks', d, r⟩ :=
  ⟨hk, h.store, h.hs, hx⟩

theorem State.Rest.set {s : State} (h : s.Rest) (hv : ∀ v, o = some v → v.Ok s.hs s.nextCall)
    (md : Mode) (d : Nat) (r : List Nat) :
    State.Rest ⟨md, s.stk, s.store.set i ⟨tag, heap, o⟩, s.hs, s.ks, d, r⟩ where
  stk := by simpa [State.nextCall] using h.stk
  hs := by simpa [State.nextCall] using h.hs
  ks := by simpa [State.nextCall] using h.ks
  store := by
    intro j c v hj hc
    simp only [State.nextCall, List.length_set]
    rw [List.getElem?_set] at hj
    split at hj
    · split at hj
      · cases hj; exact hv v hc
      · cases hj
    · exact h.store j c v hj hc

theorem State.Rest.kill {s : State} (h : s.Rest) (hk : ∀ f ∈ k, f.Ok s.hs s.nextCall)
    (md : Mode) : State.Rest { s with mode := md, stk := k, store := kill s.store i } := by
  unfold GammaCore.kill
  split
  · exact ⟨hk, h.store, h.hs, h.ks⟩
  · exact State.Rest.set (s := { s with stk := k }) ⟨hk, h.store, h.hs, h.ks⟩
      (fun _ h => by cases h) md _ _

theorem State.Rest.push {s : State} (h : s.Rest) (hv : v.Ok s.hs s.nextCall)
    (hk : ∀ f ∈ k, f.Ok s.hs s.nextCall ∨ ∀ hs n, f.Ok hs n) (md : Mode) :
    State.Rest { s with mode := md, stk := k, store := s.store ++ [⟨t, heap, some v⟩] } where
  stk := fun f hf => (hk f hf).elim (·.mono .refl (by simp [State.nextCall])) (· _ _)
  hs := fun i x hx => (h.hs i x hx).mono .refl (by simp [State.nextCall])
  ks := fun i m k hi f hf => (h.ks i m k hi f hf).mono .refl (by simp [State.nextCall])
  store := by
    intro j c w hj hc
    refine Val.Ok.mono (n := s.nextCall) ?_ .refl (by simp [State.nextCall])
    rcases get_push hj with hj | rfl
    · exact h.store j c w hj hc
    · cases hc; exact hv

theorem State.Rest.enter {s : State} (h : s.Rest) (hv : v.Ok s.hs s.nextCall)
    (hc : Ctx.Ok s.hs (s.nextCall + 1) c) : (GammaCore.enter s c x t v e).Ok := by
  refine ⟨h.push hv (fun f hf => (List.mem_cons.1 hf).elim (fun e => by subst e; exact .inr fun _ _ => trivial)
    (fun hf => .inl (h.stk f hf))) _, ?_⟩
  have : (GammaCore.enter s c x t v e).nextCall = s.nextCall + 1 := by simp [GammaCore.enter, State.nextCall]
  rw [this]
  exact ⟨hc.1, hc.2⟩

theorem State.Rest.consume {s : State} (h : s.Rest) : ∀ (i : Nat) m t,
    (consume s.ks j)[i]? = some ⟨m, some t⟩ → ∀ f ∈ t, f.Ok s.hs s.nextCall := by
  intro i m t hi
  unfold GammaCore.consume at hi
  split at hi
  · exact h.ks i m t hi
  · rw [List.getElem?_set] at hi
    split at hi
    · split at hi <;> simp at hi
    · exact h.ks i m t hi

theorem State.Rest.read {s : State} (h : s.Rest) (hr : read s.store c x = some v) :
    v.Ok s.hs s.nextCall := by
  unfold GammaCore.read at hr
  split at hr
  · cases hr
  · split at hr
    · cases hr
    · rename_i hc; exact h.store _ _ _ hc hr

theorem Val.Ok.triv (h : ∀ p a es b d w, v ≠ .clo p a es b d w) : Val.Ok hs n v := by
  cases v <;> first | trivial | exact absurd rfl (h _ _ _ _ _ _)

/-- A handler joins the table: that of a `with`, or a `label`. -/
theorem State.Rest.install {s : State} (h : s.Rest) (hr : r.ctx.Ok s.hs s.nextCall) (md : Mode)
    (d : Nat) (ran : List Nat) :
    State.Rest ⟨md, .withF s.hs.length :: s.stk, s.store, s.hs ++ [r], s.ks, d, ran⟩ where
  stk := fun f hf => (List.mem_cons.1 hf).elim (fun e => by subst e; trivial)
    (fun hf => (h.stk f hf).mono .push (Nat.le_refl _))
  store := fun i c v hi hc => (h.store i c v hi hc).mono .push (Nat.le_refl _)
  hs := by
    intro i x hx
    rcases get_push hx with hx | rfl
    · exact (h.hs i x hx).mono .push (Nat.le_refl _)
    · exact hr.mono .push (Nat.le_refl _)
  ks := fun i m k hi f hf => (h.ks i m k hi f hf).mono .push (Nat.le_refl _)

theorem performOp_res {s : State} (h : s.Rest) (hc : c.Ok s.hs s.nextCall)
    (hv : v.Ok s.hs s.nextCall) : (performOp S s c e op v).Ok := by
  have up : ∀ {c : Ctx}, c.Ok s.hs s.nextCall → c.Ok s.hs (s.nextCall + 1) :=
    fun h => h.mono .refl (Nat.le_succ _)
  unfold performOp
  split
  · trivial
  rename_i m _
  split
  · trivial
  rename_i r hr
  have hh := h.hs _ _ hr
  split
  · split
    · trivial
    · rename_i seg k hs
      split
      · trivial
      split
      · trivial
      obtain ⟨k', rfl, hk⟩ := split_eq hs
      have hstk := h.stk
      rw [hk] at hstk
      have h1 := h.restack (ks' := s.ks ++ [⟨m, some seg⟩]) (k := .withF m :: k')
        (fun f hf => hstk f (List.mem_append.2 (.inr hf)))
        (fun i m t hi => (get_push hi).elim (h.ks i m t) (fun e => by
          cases e; exact fun f hf => hstk f (List.mem_append.2 (.inl hf)))) s.mode s.defers s.ran
      have h2 := h1.enter (x := r.p) (t := (S e op).arg) (e := r.clause op)
        (c := { r.ctx with cur := some m }) hv (up hh)
      refine h2.1.enter trivial ?_
      exact Ctx.Ok.mono (n := s.nextCall) hh .refl (by simp [enter, State.nextCall])
  · exact h.enter hv (up hh)

theorem evalStep_res {s : State} (h : s.Rest) (hc : c.Ok s.hs s.nextCall) :
    (evalStep S F s c e).Ok := by
  have more : ∀ {f : Frame}, f.Ok s.hs s.nextCall → ∀ g ∈ f :: s.stk, g.Ok s.hs s.nextCall :=
    fun hf g hg => (List.mem_cons.1 hg).elim (fun e => e ▸ hf) (h.stk g)
  have same : ∀ md, State.Rest { s with mode := md } := fun md => ⟨h.stk, h.store, h.hs, h.ks⟩
  cases e with
  | perform e op x =>
    simp only [evalStep]
    split
    · rename_i hr; exact performOp_res h hc (h.read hr)
    · trivial
  | lam p a es body =>
    refine ⟨same _, hc, fun e m x he hx => ?_⟩
    exact (h.hs m x hx).1
  | callP f x =>
    simp only [evalStep]
    split
    · rename_i hr
      split
      · refine h.enter (h.read hr) ⟨Nat.lt_succ_self _, fun e m he => ?_⟩
        simp only at he
        split at he
        · rename_i hes
          obtain ⟨y, h1, h2, _⟩ := hc.2 e m he
          exact ⟨y, h1, h2, .inr (.inl ⟨hes, he⟩)⟩
        · cases he
      · trivial
    · trivial
  | callC f x =>
    simp only [evalStep]
    split
    · rename_i hf hr
      have hd := h.read hf
      refine h.enter (h.read hr) ⟨Nat.lt_succ_self _, fun e m he => ?_⟩
      simp only at he
      split at he
      · rename_i hes
        obtain ⟨y, h1, h2, _⟩ := hc.2 e m he
        exact ⟨y, h1, h2, .inr (.inl ⟨hes, he⟩)⟩
      · rename_i hes
        obtain ⟨y, h1, h2, _⟩ := hd.1.2 e m he
        exact ⟨y, h1, h2, .inr (.inr ⟨hes, _, rfl, he, hd.2 e m y he h1⟩)⟩
    · trivial
  | handle e t p k clause body =>
    refine ⟨h.install hc _ _ _, hc.1, fun e' m he => ?_⟩
    simp only [upd] at he
    split at he
    · rename_i q
      cases he
      exact ⟨_, by simp; rfl, by simp [q], .inl rfl⟩
    · obtain ⟨y, h1, h2⟩ := hc.2 e' m he
      exact ⟨y, Extends.push m y h1, h2⟩
  | label l t body => exact ⟨h.install hc _ _ _, hc.mono .push (Nat.le_refl _)⟩
  | cancel k =>
    simp only [evalStep]
    split
    · split
      · rename_i hk
        split
        · refine ⟨h.restack (fun f hf => ?_) h.consume _ _ _, trivial⟩
          rcases List.mem_append.1 hf with hf | hf
          · exact h.ks _ _ _ hk f hf
          · exact more (f := .baseF _) trivial f hf
        · trivial
      · trivial
      · trivial
    · trivial
  | new t x =>
    simp only [evalStep]
    split
    · rename_i hr; exact ⟨h.push (h.read hr) (fun f hf => .inl (h.stk f hf)) _, trivial⟩
    · trivial
  | free x =>
    simp only [evalStep]
    split
    · split
      · exact ⟨h.kill h.stk _, trivial⟩
      · trivial
    · trivial
  | assign x y =>
    simp only [evalStep]
    split
    · rename_i hr
      split
      · exact ⟨h.set (fun v e => by cases e; exact h.read hr) _ _ _, trivial⟩
      · trivial
    · trivial
  | store t x y =>
    simp only [evalStep]
    split
    · rename_i hr
      split
      · split
        · exact ⟨h.set (fun v e => by cases e; exact h.read hr) _ _ _, trivial⟩
        · trivial
      · trivial
    · trivial
  | load t x =>
    simp only [evalStep]
    split
    · split
      · rename_i hg
        split
        · exact ⟨same _, h.store _ _ _ hg rfl⟩
        · trivial
      · trivial
    · trivial
  | _ =>
    simp only [evalStep]
    repeat' split
    all_goals first
      | trivial
      | exact ⟨same _, trivial⟩
      | exact ⟨same _, hc⟩
      | exact ⟨same _, h.read ‹_›⟩
      | exact ⟨h.restack (more (f := .letF _ _ _ c) hc) h.ks _ _ _, hc⟩
      | exact ⟨h.restack (more (f := .testF _ _ c) hc) h.ks _ _ _, hc⟩
      | exact ⟨h.restack (more (f := .deferF _ _ c) hc) h.ks _ _ _, hc⟩

theorem retStep_res {s : State} (h : s.Rest) (hv : v.Ok s.hs s.nextCall) : (retStep s v).Ok := by
  have hs := h.stk
  unfold retStep
  split <;> rename_i hk <;> (try rw [hk] at hs)
  · trivial
  · have h' : State.Rest { s with stk := _ } := h.restack (fun f hf => hs f (List.mem_cons_of_mem _ hf)) h.ks s.mode _ _
    exact h'.enter hv ((hs _ (List.mem_cons_self ..)).mono .refl (Nat.le_succ _))
  · exact ⟨h.kill (fun f hf => hs f (List.mem_cons_of_mem _ hf)) _, by simpa [Mode.Ok, State.nextCall, kill_length] using hv⟩
  · exact ⟨h.restack (fun f hf => (List.mem_cons.1 hf).elim (fun e => by subst e; exact hv) (fun hf => hs f (List.mem_cons_of_mem _ hf))) h.ks _ _ _,
      hs _ (List.mem_cons_self ..)⟩
  · exact ⟨h.restack (fun f hf => hs f (List.mem_cons_of_mem _ hf)) h.ks _ _ _, hs _ (List.mem_cons_self ..)⟩
  · split
    · trivial
    · exact ⟨h.restack (fun f hf => hs f (List.mem_cons_of_mem _ hf)) h.ks _ _ _, hv⟩
  · have hc := hs _ (List.mem_cons_self ..)
    split
    · exact ⟨h.restack (fun f hf => (List.mem_cons.1 hf).elim (fun e => by subst e; exact hc) (fun hf => hs f (List.mem_cons_of_mem _ hf))) h.ks _ _ _, hc⟩
    · exact ⟨h.restack (fun f hf => hs f (List.mem_cons_of_mem _ hf)) h.ks _ _ _, trivial⟩
    · trivial
  · exact ⟨h.restack (fun f hf => hs f (List.mem_cons_of_mem _ hf)) h.ks _ _ _, hs _ (List.mem_cons_self ..)⟩
  · exact ⟨h.restack (fun f hf => hs f (List.mem_cons_of_mem _ hf)) h.ks _ _ _, hs _ (List.mem_cons_self ..)⟩
  · exact ⟨h.restack (fun f hf => hs f (List.mem_cons_of_mem _ hf)) h.ks _ _ _, trivial⟩

theorem passWith_res {s : State} (h : s.Rest) (hk : ∀ f ∈ k, f.Ok s.hs s.nextCall)
    (ha : a.Ok s.hs s.nextCall) : (passWith s a n k).Ok := by
  unfold passWith
  split
  · rename_i hn
    refine ⟨h.restack (fun f hf => ?_) h.consume _ _ _, trivial⟩
    rcases List.mem_append.1 hf with hf | hf
    · exact h.ks _ _ _ (newest_some hn) f hf
    · simp only [List.mem_cons] at hf
      rcases hf with rfl | rfl | rfl | hf
      · trivial
      · exact ha
      · trivial
      · exact hk f hf
  · exact ⟨h.restack hk h.ks _ _ _, ha⟩

theorem unwStep_res {s : State} (h : s.Rest) (ha : a.Ok s.hs s.nextCall) : (unwStep s a).Ok := by
  have hs := h.stk
  unfold unwStep
  split <;> rename_i hk <;> (try rw [hk] at hs)
  case h_1 | h_5 | h_6 => trivial
  all_goals have ht := fun f hf => hs f (List.mem_cons_of_mem _ hf)
  case h_7 => exact ⟨h.kill ht _, by simpa [Mode.Ok, State.nextCall, kill_length] using ha⟩
  case h_8 =>
    exact ⟨h.restack (fun f hf => (List.mem_cons.1 hf).elim (fun e => by subst e; exact ha) (ht f)) h.ks _ _ _,
      hs _ (List.mem_cons_self ..)⟩
  case h_9 =>
    split
    · exact ⟨h.restack ht h.ks _ _ _, trivial⟩
    · exact ⟨h.restack ht h.ks _ _ _, ha⟩
  case h_10 =>
    split
    · split
      · split
        · trivial
        · exact ⟨h.restack ht h.ks _ _ _, ha⟩
      · exact passWith_res h ht ha
    · split
      · split
        · rename_i hi
          split
          · exact ⟨h.restack (fun f hf => (List.mem_append.1 hf).elim (h.ks _ _ _ hi f) (hs f)) h.consume _ _ _, ha⟩
          · trivial
        · trivial
        · trivial
      · exact passWith_res h ht ha
    · exact passWith_res h ht ha
  all_goals exact ⟨h.restack ht h.ks _ _ _, ha⟩

theorem step_res {s : State} (h : s.Ok) : (step S F s).Ok := by
  obtain ⟨h, hm⟩ := h
  unfold step
  split <;> rename_i e <;> rw [e] at hm
  · exact evalStep_res h hm
  · exact retStep_res h hm
  · exact unwStep_res h hm

theorem run_res : ∀ n s, State.Ok s → (run S F n s).Ok
  | 0, _, h => h
  | n + 1, s, h => by
    have h1 := step_res (S := S) (F := F) h
    unfold run
    split
    · rename_i s' e
      rw [e] at h1
      exact run_res n s' h1
    · exact h1

theorem init_res : (init e).Ok :=
  ⟨⟨by simp [init], by simp [init], by simp [init], by simp [init]⟩, by simp [init, State.nextCall],
    fun e m h => by simp at h⟩

/-- **Which handler gets an effect.** Suppose that a program comes to perform `op` of `e`, in a
context `c`, which has a handler for it. That handler is of `e`, and was installed by a `with`
of the running call; or `e` is in the function's type, and it is the caller's; or the function
is second-class and it is the one that `e` had where the function was written. -/
theorem resolution (hr : run S F n (init p) = .next s) (hm : s.mode = .eval c (.perform e op x))
    (he : c.ev e = some m) : ∃ h, s.hs[m]? = some h ∧ h.eff = some e ∧ c.call.Right e m h := by
  have h := run_res (S := S) (F := F) n (init p) init_res
  rw [hr] at h
  have := h.2
  rw [hm] at this
  exact this.2 e m he

/-- **No interception.** A second-class function, written at `w`, performs an effect `e` that its
type does not mention and that it does not handle itself. Then the handler that gets it is the
one that `e` had at `w`; and it is of a call that began before the function was written, so not
of the function that calls it now (nor of any that this one called). -/
theorem no_interception (hr : run S F n (init p) = .next s)
    (hm : s.mode = .eval c (.perform e op x)) (he : c.ev e = some m)
    (hw : c.call.written = some w) (hes : e ∉ c.call.es) :
    ∃ h, s.hs[m]? = some h ∧
      (h.ctx.call.id = c.call.id ∨ (w.ev e = some m ∧ h.ctx.call.id < w.before)) := by
  obtain ⟨h, h1, _, h2⟩ := resolution hr hm he
  refine ⟨h, h1, h2.imp id fun h2 => ?_⟩
  rcases h2 with h2 | ⟨_, w', h3, h4, h5⟩
  · exact absurd h2.1 hes
  · rw [hw] at h3; cases h3; exact ⟨h4, h5⟩

/-- info: 'GammaCore.no_interception' depends on axioms: [propext, Classical.choice, Quot.sound] -/
#guard_msgs in #print axioms no_interception

end GammaCore
