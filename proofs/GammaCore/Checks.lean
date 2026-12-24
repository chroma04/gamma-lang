/-!
# Removing bounds checks

The compiler removes the bounds checks that the comparisons before them prove
(`elide_checks`, `compiler/lir/checks.gm`). `elide_same`: the program without them does the
same as with them: it returns the same, traps in the same place, or runs on, in the same state.

The language here is the compiler's LIR as far as that analysis tells instructions apart.
Everything else is `other`, an instruction of which nothing is known but what the analysis
assumes: it writes its own temporary and leaves the locals alone that are *followed*, those
that nothing reaches but the stores of this body. `elide` is a transcription of the analysis,
function by function; `Ok` is what the compiler's `verify` checks (`compiler/lir/verify.gm`):
each temporary is written by one instruction, and read only after it, in its list or in one
nested in it.
-/

namespace GammaCore.Checks

abbrev Ty := Nat

/-- What a local or a temporary holds: a number for each offset in it and type to load there. -/
abbrev V := Nat → Ty → Nat

def V.const (c : Nat) : V := fun o _ => if o = 0 then c else 0
/-- The part at offset `o`. -/
def V.part (v : V) (o : Nat) : V := fun o' => v (o + o')

/-- `World` is all other state: memory, input and output, the locals of other functions. -/
structure St (World : Type) where
  tmp : Nat → V
  loc : Nat → V
  world : World

/-- How a list of instructions ends. -/
inductive Out
  | norm
  /-- A branch to the end of a block, or an exit through it. -/
  | br (l : Nat)
  | ret (v : V)
  | trap (why : String)
  /-- A loop went round more often than `exec` was told to follow it. -/
  | long

inductive Arg
  | tmp (t : Nat)
  /-- An integer constant. -/
  | word (c : Nat)

inductive CmpOp
  | lt | le | gt | ge

/-- A list of instructions: each has the rest of the list as its last field. -/
inductive Code (World : Type)
  | done
  | move (d : Nat) (v : Arg) (k : Code World)
  /-- Loads the part of local `l` at offset `o`. -/
  | load (d l o : Nat) (k : Code World)
  /-- A comparison of unsigned integers. -/
  | cmp (d : Nat) (op : CmpOp) (a b : Arg) (k : Code World)
  | store (l : Nat) (v : Arg) (k : Code World)
  /-- Stores to the `n` offsets from `o` of local `l`. -/
  | storePart (l o n : Nat) (v : Arg) (k : Code World)
  /-- Any other instruction, writing temporary `d` if it is one that gives a value. -/
  | other (d : Option Nat) (f : St World → Out × St World) (k : Code World)
  /-- An instruction that is not lowered, and may write any local. -/
  | tir (f : St World → Out × St World) (k : Code World)
  /-- Traps unless `i < n`; both are unsigned. -/
  | bounds (i n : Arg) (k : Code World)
  /-- Traps unless `lo..hi` (or `lo..=hi`) is a range within `len`. -/
  | range (lo hi : Arg) (len : Option Arg) (incl : Bool) (k : Code World)
  /-- Branches to `l` unless `c` is `neg`. -/
  | brIf (c : Arg) (neg : Bool) (l : Nat) (k : Code World)
  /-- An instruction that never goes on: a return, a branch, a trap. -/
  | leave (f : St World → Out) (k : Code World)
  | ite (c : Arg) (a b k : Code World)
  | block (l : Nat) (body k : Code World)
  | loop (body k : Code World)
  /-- Runs `body` when the list ends in a way that `w` holds of. -/
  | defer (w : Out → Bool) (body k : Code World)
  /-- A `with`: the installing of its handlers, then its body. -/
  | within (l : Nat) (install body k : Code World)

section
variable {World : Type} (F : Nat → Bool) (T : Nat → Ty)

/-! ## Running -/

/-- The number that `a` is; `T` gives the types of temporaries. -/
def num (s : St World) : Arg → Nat
  | .tmp t => s.tmp t 0 (T t)
  | .word c => c

def value (s : St World) : Arg → V
  | .tmp t => s.tmp t
  | .word c => .const c

def set (f : Nat → α) (i : Nat) (a : α) : Nat → α := fun j => if j = i then a else f j

def truth (s : St World) (c : Arg) : Bool := num T s c != 0

def CmpOp.eval : CmpOp → Nat → Nat → Bool
  | .lt, a, b => a < b
  | .le, a, b => a ≤ b
  | .gt, a, b => b < a
  | .ge, a, b => b ≤ a

/-- What an `other` can do to the state. -/
def St.limit (d : Option Nat) (s s' : St World) : St World where
  tmp := fun t => if d = some t then s'.tmp t else s.tmp t
  loc := fun l => if F l then s.loc l else s'.loc l
  world := s'.world

/-- Goes on with `k` if the outcome so far is `norm`. -/
def andThen (r : Out × St World) (k : St World → Out × St World) : Out × St World :=
  match r with
  | (.norm, s) => k s
  | r => r

/-- The end of block `l`. -/
def catchBr (l : Nat) : Out × St World → Out × St World
  | (.br l', s) => if l' = l then (.norm, s) else (.br l', s)
  | r => r

def loopN (body : St World → Out × St World) : Nat → St World → Out × St World
  | 0, s => (.long, s)
  | n + 1, s => andThen (body s) (loopN body n)

/-- Runs the deferred `body` after a list that ended as `r`. -/
def finish (w : Out → Bool) (body : St World → Out × St World) (r : Out × St World) : Out × St World :=
  match r with
  | (.trap m, s) => (.trap m, s)
  | (.long, s) => (.long, s)
  | (o, s) => if w o then (match body s with | (.norm, s') => (o, s') | r => r) else (o, s)

def inRange (lo hi : Nat) (len : Option Nat) (incl : Bool) : Bool :=
  (if incl then decide (lo ≤ hi + 1) else decide (lo ≤ hi)) &&
  match len with | none => true | some n => if incl then decide (hi < n) else decide (hi ≤ n)

/-- Runs a list, following each loop for at most `n` rounds. -/
def exec (n : Nat) : Code World → St World → Out × St World
  | .done, s => (.norm, s)
  | .move d v k, s => exec n k { s with tmp := set s.tmp d (value s v) }
  | .load d l o k, s => exec n k { s with tmp := set s.tmp d ((s.loc l).part o) }
  | .cmp d op a b k, s =>
    exec n k { s with tmp := set s.tmp d (fun _ _ => if op.eval (num T s a) (num T s b) then 1 else 0) }
  | .store l v k, s => exec n k { s with loc := set s.loc l (value s v) }
  | .storePart l o m v k, s => exec n k { s with loc := set s.loc l (fun o' =>
      if o ≤ o' ∧ o' < o + m then value s v (o' - o) else s.loc l o') }
  | .other d f k, s => andThen ((f s).1, s.limit F d (f s).2) (exec n k)
  | .tir f k, s => andThen ((f s).1, { (f s).2 with tmp := s.tmp }) (exec n k)
  | .bounds i m k, s => if num T s i < num T s m then (exec n k s) else (.trap "index", s)
  | .range lo hi len incl k, s =>
    if inRange (num T s lo) (num T s hi) (len.map (num T s)) incl then exec n k s else (.trap "range", s)
  | .brIf c neg l k, s => if truth T s c = neg then exec n k s else (.br l, s)
  | .leave f _, s => (match f s with | .norm => .trap "" | o => o, s)
  | .ite c a b k, s => andThen (if truth T s c then exec n a s else exec n b s) (exec n k)
  | .block l body k, s => andThen (catchBr l (exec n body s)) (exec n k)
  | .loop body k, s => andThen (loopN (exec n body) n s) (exec n k)
  | .defer w body k, s => finish w (exec n body) (exec n k s)
  | .within l a b k, s => andThen (catchBr l (andThen (exec n a s) (exec n b))) (exec n k)

/-! ## The analysis -/

/-- What a value is known to be: `part l g o t` is what local `l` holds at offset `o` for type
`t`, in *generation* `g` of `l`. -/
inductive Sym
  | none
  | const (c : Nat)
  | part (l g o : Nat) (t : Ty)
  deriving DecidableEq

/-- `a < b` (`strict`) or `a ≤ b`. -/
structure Fact where
  a : Sym
  b : Sym
  strict : Bool

structure Elider where
  val : Nat → Sym
  /-- The comparison that a temporary holds the result of. -/
  cmps : Nat → Option Fact
  gen : Nat → Nat
  copy : Nat → Sym
  facts : List Fact
  /-- The locals stored to in the list being looked at and those nested in it. -/
  log : List Nat
  next : Nat

def same (a b : Sym) : Bool := a != .none && a == b

def Elider.havoc (e : Elider) (l : Nat) : Elider :=
  { e with gen := set e.gen l e.next, copy := set e.copy l .none, next := e.next + 1 }

/-- A new generation of every local. (The compiler numbers them one by one.) -/
def Elider.havocAll (e : Elider) : Elider :=
  { e with gen := fun _ => e.next, copy := fun _ => .none, next := e.next + 1 }

def Elider.sym (e : Elider) : Arg → Sym
  | .tmp t => e.val t
  | .word c => .const c

/-- What loading offset `o` of `l` as type `t` gives. `o` may be 0 for a part too, of which the
compiler knows less than here. -/
def Elider.loadSym (e : Elider) (l o : Nat) (t : Ty) : Sym :=
  if F l then
    match e.copy l with
    | .const c => if o = 0 then .const c else .none
    | .part l' g' o' _ => .part l' g' (o' + o) t
    | .none => .part l (e.gen l) o t
  else .none

def comparison (op : CmpOp) (a b : Sym) : Fact :=
  match op with
  | .lt => ⟨a, b, true⟩
  | .le => ⟨a, b, false⟩
  | .gt => ⟨b, a, true⟩
  | .ge => ⟨b, a, false⟩

/-- Learns that `c` is `truth`. -/
def Elider.learn (e : Elider) (c : Arg) (truth : Bool) : Elider :=
  match c with
  | .word _ => e
  | .tmp t => match e.cmps t with
    | none => e
    | some f => { e with facts := (if truth then f else ⟨f.b, f.a, !f.strict⟩) :: e.facts }

def plain (a b : Sym) (strict : Bool) : Bool :=
  match a, b with
  | .const x, .const y => if strict then x < y else x ≤ y
  | a, b => if !strict && a == .const 0 && b != .none then true else !strict && same a b

def Elider.holds (e : Elider) (a b : Sym) (strict : Bool) : Bool :=
  plain a b strict || e.facts.any fun f => same f.a a &&
    (plain f.b b (strict && !f.strict) ||
      e.facts.any fun g => same g.a f.b && plain g.b b (strict && !f.strict && !g.strict))

def Elider.proven (e : Elider) (i n : Arg) : Bool :=
  let a := e.sym i
  let b := e.sym n
  a != .none && b != .none && e.holds a b true

def Elider.rangeProven (e : Elider) (lo hi : Arg) (len : Option Arg) (incl : Bool) : Bool :=
  let a := e.sym lo
  let b := e.sym hi
  a != .none && b != .none && e.holds a b false &&
    match len with | none => true | some n => e.sym n != .none && e.holds b (e.sym n) incl

def Elider.stored (e : Elider) (l : Nat) (v : Sym) : Elider :=
  if F l then { e.havoc l with copy := set e.copy l v, log := l :: e.log } else e

/-- Records the stores of a list, with new generations; true if it may store to any local. -/
def note : Code World → Elider → Elider × Bool
  | .done, e => (e, false)
  | .move _ _ k, e | .load _ _ _ k, e | .cmp _ _ _ _ k, e | .other _ _ k, e | .bounds _ _ k, e
  | .range _ _ _ _ k, e | .brIf _ _ _ k, e | .leave _ k, e => note k e
  | .store l _ k, e | .storePart l _ _ _ k, e => note k (e.stored F l .none)
  | .tir _ k, e => ((note k e).1, true)
  | .ite _ a b k, e | .within _ a b k, e =>
    let (e₁, x) := note a e
    let (e₂, y) := note b e₁
    let (e₃, z) := note k e₂
    (e₃, x || y || z)
  | .block _ a k, e | .loop a k, e | .defer _ a k, e =>
    let (e₁, x) := note a e
    let (e₂, y) := note k e₁
    (e₂, x || y)

/-- `note`, and new generations of all if the list may store to any. -/
def noteAll (c : Code World) (e : Elider) : Elider :=
  let (e₁, x) := note F c e
  if x then e₁.havocAll else e₁

def forget (e : Elider) : List Nat → Elider
  | [] => e
  | l :: r => forget (e.havoc l) r

/-- Whether the last instruction of the list never goes on. -/
def leaves : Code World → Bool
  | .done => false
  | .leave _ .done => true
  | .move _ _ k | .load _ _ _ k | .cmp _ _ _ _ k | .other _ _ k | .bounds _ _ k
  | .range _ _ _ _ k | .brIf _ _ _ k | .leave _ k | .store _ _ k | .storePart _ _ _ _ k | .tir _ k
  | .ite _ _ _ k | .within _ _ _ k | .block _ _ k | .loop _ k | .defer _ _ k => leaves k

/-- After a nested list was looked at from `e` with the outcome `e₁`: forgets what it stored
and the facts learnt in it. (Its log began empty; the compiler keeps one log and its length.) -/
def leaveNested (e e₁ : Elider) : Elider :=
  { forget e₁ e₁.log with facts := e.facts, log := e₁.log ++ e.log }

/-- Looks through a list in order; gives it without the checks that are proven, and what is
known at its end. -/
def elide : Code World → Elider → Code World × Elider
  | .done, e => (.done, e)
  | .move d v k, e =>
    let r := elide k { e with val := set e.val d (e.sym v) }
    (.move d v r.1, r.2)
  | .load d l o k, e =>
    let r := elide k { e with val := set e.val d (e.loadSym F l o (T d)) }
    (.load d l o r.1, r.2)
  | .cmp d op a b k, e =>
    let x := e.sym a
    let y := e.sym b
    let r := elide k (if x != .none && y != .none then
      { e with cmps := set e.cmps d (some (comparison op x y)) } else e)
    (.cmp d op a b r.1, r.2)
  | .store l v k, e =>
    let r := elide k (e.stored F l (e.sym v))
    (.store l v r.1, r.2)
  | .storePart l o n v k, e =>
    let r := elide k (e.stored F l .none)
    (.storePart l o n v r.1, r.2)
  | .other d f k, e =>
    let r := elide k e
    (.other d f r.1, r.2)
  | .tir f k, e =>
    let r := elide k e.havocAll
    (.tir f r.1, r.2)
  | .bounds i n k, e =>
    let r := elide k e
    (if e.proven i n then r.1 else .bounds i n r.1, r.2)
  | .range lo hi len incl k, e =>
    let r := elide k e
    (if e.rangeProven lo hi len incl then r.1 else .range lo hi len incl r.1, r.2)
  | .brIf c neg l k, e =>
    let r := elide k (e.learn c neg)
    (.brIf c neg l r.1, r.2)
  | .leave f k, e =>
    let r := elide k e
    (.leave f r.1, r.2)
  | .ite c a b k, e =>
    let a' := elide a { e.learn c true with log := [] }
    let e₁ := leaveNested e a'.2
    let b' := elide b { e₁.learn c false with log := [] }
    let e₂ := leaveNested e₁ b'.2
    let e₃ := if leaves a'.1 && !leaves b'.1 then e₂.learn c false else e₂
    let e₄ := if leaves b'.1 && !leaves a'.1 then e₃.learn c true else e₃
    let r := elide k e₄
    (.ite c a'.1 b'.1 r.1, r.2)
  | .block l body k, e =>
    let a' := elide body { e with log := [] }
    let r := elide k (leaveNested e a'.2)
    (.block l a'.1 r.1, r.2)
  | .loop body k, e =>
    let e₀ := noteAll F body { e with log := [] }
    let a' := elide body { e₀ with log := [] }
    let e₁ := leaveNested e₀ a'.2
    let r := elide k { leaveNested e e₁ with facts := e.facts }
    (.loop a'.1 r.1, r.2)
  | .defer w body k, e =>
    let r := elide k (noteAll F body e)
    (.defer w body r.1, r.2)
  | .within l a b k, e =>
    let a' := elide a { e with log := [] }
    let e₁ := leaveNested e a'.2
    let b' := elide b { e₁ with log := [] }
    let r := elide k (leaveNested e₁ b'.2)
    (.within l a'.1 b'.1 r.1, r.2)

/-- What is known before the first instruction. -/
def start : Elider := ⟨fun _ => .none, fun _ => none, fun _ => 0, fun _ => .none, [], [], 1⟩

/-! ## Well-formed lists -/

/-- The temporaries that a list writes. -/
def writes : Code World → Nat → Prop
  | .done, _ => False
  | .move d _ k, t | .load d _ _ k, t | .cmp d _ _ _ k, t => t = d ∨ writes k t
  | .other d _ k, t => d = some t ∨ writes k t
  | .store _ _ k, t | .storePart _ _ _ _ k, t | .tir _ k, t | .bounds _ _ k, t
  | .range _ _ _ _ k, t | .brIf _ _ _ k, t | .leave _ k, t => writes k t
  | .ite _ a b k, t | .within _ a b k, t => writes a t ∨ writes b t ∨ writes k t
  | .block _ a k, t | .loop a k, t | .defer _ a k, t => writes a t ∨ writes k t

/-- The locals that a list may store to. -/
def touches : Code World → Nat → Prop
  | .done, _ => False
  | .store l' _ k, l | .storePart l' _ _ _ k, l => l = l' ∨ touches k l
  | .tir _ _, _ => True
  | .move _ _ k, l | .load _ _ _ k, l | .cmp _ _ _ _ k, l | .other _ _ k, l | .bounds _ _ k, l
  | .range _ _ _ _ k, l | .brIf _ _ _ k, l | .leave _ k, l => touches k l
  | .ite _ a b k, l | .within _ a b k, l => touches a l ∨ touches b l ∨ touches k l
  | .block _ a k, l | .loop a k, l | .defer _ a k, l => touches a l ∨ touches k l

def Reads (vis : Nat → Prop) : Arg → Prop
  | .tmp t => vis t
  | .word _ => True

/-- What `verify` checks, where the temporaries `W` are written before and `vis` may be read. -/
def Ok : (W vis : Nat → Prop) → Code World → Prop
  | _, _, .done => True
  | W, vis, .move d v k => ¬ W d ∧ Reads vis v ∧ (∀ t, v = .tmp t → T d = T t) ∧
      Ok (fun t => W t ∨ t = d) (fun t => vis t ∨ t = d) k
  | W, vis, .load d _ _ k => ¬ W d ∧ Ok (fun t => W t ∨ t = d) (fun t => vis t ∨ t = d) k
  | W, vis, .cmp d _ a b k => ¬ W d ∧ Reads vis a ∧ Reads vis b ∧
      Ok (fun t => W t ∨ t = d) (fun t => vis t ∨ t = d) k
  | W, vis, .other d _ k => (∀ t, d = some t → ¬ W t) ∧
      Ok (fun t => W t ∨ d = some t) (fun t => vis t ∨ d = some t) k
  | W, vis, .store _ v k | W, vis, .storePart _ _ _ v k => Reads vis v ∧ Ok W vis k
  | W, vis, .tir _ k | W, vis, .leave _ k => Ok W vis k
  | W, vis, .bounds i n k => Reads vis i ∧ Reads vis n ∧ Ok W vis k
  | W, vis, .range lo hi len _ k => Reads vis lo ∧ Reads vis hi ∧ (∀ n, len = some n → Reads vis n) ∧ Ok W vis k
  | W, vis, .brIf c _ _ k => Reads vis c ∧ Ok W vis k
  | W, vis, .ite c a b k => Reads vis c ∧ Ok W vis a ∧ Ok (fun t => W t ∨ writes a t) vis b ∧
      Ok (fun t => (W t ∨ writes a t) ∨ writes b t) vis k
  | W, vis, .within _ a b k => Ok W vis a ∧ Ok (fun t => W t ∨ writes a t) vis b ∧
      Ok (fun t => (W t ∨ writes a t) ∨ writes b t) vis k
  | W, vis, .block _ a k | W, vis, .loop a k | W, vis, .defer _ a k =>
      Ok W vis a ∧ Ok (fun t => W t ∨ writes a t) vis k

/-! ## What a run leaves alone -/

/-- `s'` is `s` but for the locals `A` and the temporaries `B`. -/
structure Fr (A B : Nat → Prop) (s s' : St World) : Prop where
  loc : ∀ l, F l = true → ¬ A l → s'.loc l = s.loc l
  tmp : ∀ d, ¬ B d → s'.tmp d = s.tmp d

variable {F T}

theorem Fr.refl {s : St World} : Fr F A B s s := ⟨fun _ _ _ => rfl, fun _ _ => rfl⟩
theorem Fr.trans {s s' s'' : St World} (h : Fr F A B s s') (h' : Fr F A B s' s'') : Fr F A B s s'' :=
  ⟨fun l h1 h2 => (h'.loc l h1 h2).trans (h.loc l h1 h2), fun d h1 => (h'.tmp d h1).trans (h.tmp d h1)⟩
theorem Fr.mono {s s' : St World} (h : Fr F A B s s') (hA : ∀ l, A l → A' l) (hB : ∀ l, B l → B' l) :
    Fr F A' B' s s' :=
  ⟨fun l h1 h2 => h.loc l h1 fun h => h2 (hA l h), fun d h1 => h.tmp d fun h => h1 (hB d h)⟩

theorem andThen_fr {s : St World} {r : Out × St World} (h : Fr F A B s r.2)
    (hk : ∀ s', Fr F A B s' (k s').2) : Fr F A B s (andThen r k).2 := by
  obtain ⟨o, s'⟩ := r
  cases o <;> first | exact h | exact h.trans (hk _)

theorem catchBr_fr {s : St World} {r : Out × St World} (h : Fr F A B s r.2) : Fr F A B s (catchBr l r).2 := by
  obtain ⟨o, s'⟩ := r
  cases o <;> simp only [catchBr] <;> try exact h
  split <;> exact h

theorem loopN_fr (hk : ∀ s', Fr F A B s' (body s').2) (n : Nat) :
    ∀ s : St World, Fr F A B s (loopN body n s).2 := by
  induction n with
  | zero => intro s; exact .refl
  | succ n ih => intro s; exact andThen_fr (hk s) ih

theorem finish_fr {s : St World} {r : Out × St World} (h : Fr F A B s r.2)
    (hk : ∀ s', Fr F A B s' (body s').2) : Fr F A B s (finish w body r).2 := by
  obtain ⟨o, s'⟩ := r
  have := hk s'
  generalize e : body s' = x at this
  obtain ⟨o', s''⟩ := x
  cases o <;> simp only [finish] <;> try exact h
  all_goals
    split
    · rw [e]; cases o' <;> exact h.trans this
    · exact h

theorem exec_fr (n : Nat) (c : Code World) : ∀ s, Fr F (touches c) (writes c) s (exec F T n c s).2 := by
  have one : ∀ {A : Nat → Prop} {B : Nat → Prop} {s : St World} {d v}, B d →
      Fr F A B s { s with tmp := set s.tmp d v } := fun hB =>
    ⟨fun _ _ _ => rfl, fun t ht => by simp only [set]; exact ite_eq_right fun h => ht (by rw [h]; exact hB)⟩
  have onel : ∀ {A : Nat → Prop} {B : Nat → Prop} {s : St World} {l v}, A l →
      Fr F A B s { s with loc := set s.loc l v } := fun hA =>
    ⟨fun t _ ht => by simp only [set]; exact ite_eq_right fun h => ht (by rw [h]; exact hA), fun _ _ => rfl⟩
  induction c with
  | done => intro s; exact .refl
  | move d v k ih | load d l o k ih | cmp d op a b k ih =>
    intro s
    exact (one (.inl rfl)).trans ((ih _).mono (fun _ h => h) fun _ h => .inr h)
  | store l v k ih | storePart l o n v k ih =>
    intro s
    exact (onel (.inl rfl)).trans ((ih _).mono (fun _ h => .inr h) fun _ h => h)
  | other d f k ih =>
    intro s
    refine andThen_fr ⟨fun l h _ => by simp [St.limit, h], fun t ht => ?_⟩
      fun s' => (ih s').mono (fun _ h => h) fun _ h => .inr h
    simp only [St.limit]; rw [ite_eq_right fun h => ht (.inl h)]
  | tir f k ih =>
    intro s
    exact andThen_fr ⟨fun _ _ h => absurd trivial h, fun _ _ => rfl⟩
      fun s' => (ih s').mono (fun _ _ => trivial) fun _ h => h
  | bounds | range | brIf =>
    rename_i k ih
    intro s; simp only [exec]; split
    · exact ih s
    · exact .refl
  | leave => intro s; exact .refl
  | ite c a b k iha ihb ihk =>
    intro s
    refine andThen_fr ?_ fun s' => (ihk s').mono (fun _ h => .inr (.inr h)) fun _ h => .inr (.inr h)
    split
    · exact (iha s).mono (fun _ h => .inl h) fun _ h => .inl h
    · exact (ihb s).mono (fun _ h => .inr (.inl h)) fun _ h => .inr (.inl h)
  | within l a b k iha ihb ihk =>
    intro s
    refine andThen_fr (catchBr_fr (andThen_fr ?_ fun s' => ?_)) fun s' =>
      (ihk s').mono (fun _ h => .inr (.inr h)) fun _ h => .inr (.inr h)
    · exact (iha s).mono (fun _ h => .inl h) fun _ h => .inl h
    · exact (ihb s').mono (fun _ h => .inr (.inl h)) fun _ h => .inr (.inl h)
  | block l a k iha ihk =>
    intro s
    exact andThen_fr (catchBr_fr ((iha s).mono (fun _ h => .inl h) fun _ h => .inl h)) fun s' =>
      (ihk s').mono (fun _ h => .inr h) fun _ h => .inr h
  | loop a k iha ihk =>
    intro s
    exact andThen_fr (loopN_fr (fun s => (iha s).mono (fun _ h => .inl h) fun _ h => .inl h) n s) fun s' =>
      (ihk s').mono (fun _ h => .inr h) fun _ h => .inr h
  | defer w a k iha ihk =>
    intro s
    exact finish_fr ((ihk s).mono (fun _ h => .inr h) fun _ h => .inr h) fun s' =>
      (iha s').mono (fun _ h => .inl h) fun _ h => .inl h

theorem andThen_norm {r : Out × St World} (h : (andThen r k).1 = .norm) : r.1 = .norm := by
  obtain ⟨o, s⟩ := r; cases o <;> simp_all [andThen]

theorem leaves_ends (n : Nat) (c : Code World) : leaves c = true → ∀ s, (exec F T n c s).1 ≠ .norm := by
  have after : ∀ {r : Out × St World} {k}, (∀ s, (k s).1 ≠ .norm) → (andThen r k).1 ≠ .norm := by
    intro r k hk h
    obtain ⟨o, s⟩ := r
    cases o <;> simp_all [andThen]
  induction c with
  | done => intro h; cases h
  | leave f k => intro _ s; simp only [exec]; split <;> simp_all
  | move _ _ k ih | load _ _ _ k ih | cmp _ _ _ _ k ih | store _ _ k ih | storePart _ _ _ _ k ih =>
    intro h s; exact ih h _
  | bounds | range | brIf =>
    rename_i ih
    intro h s; simp only [exec]; split
    · exact ih h _
    · simp
  | other _ _ k ih | tir _ k ih => intro h s; exact after (ih h)
  | block _ _ k _ ih | loop _ k _ ih => intro h s; exact after (ih h)
  | ite _ _ _ k _ _ ih | within _ _ _ k _ _ ih => intro h s; exact after (ih h)
  | defer w a k _ ih =>
    intro h s
    have := ih h s
    simp only [exec]
    generalize exec F T n k s = r at this
    obtain ⟨o, s'⟩ := r
    cases o <;> simp only [finish] <;> (try split) <;> (try split) <;> simp_all <;>
      (rename_i x; exact fun h => x _ (Prod.ext h rfl))

/-! ## What the analysis knows is so -/

/-- `ρ l g` is what local `l` held in generation `g`. -/
def Den (ρ : Nat → Nat → V) (v : V) : Sym → Prop
  | .none => True
  | .const c => v = .const c
  | .part l g o _ => v = (ρ l g).part o

def Sym.num (ρ : Nat → Nat → V) : Sym → Nat
  | .none => 0
  | .const c => c
  | .part l g o t => ρ l g o t

def rel (strict : Bool) (a b : Nat) : Prop := if strict then a < b else a ≤ b

def Fact.Holds (ρ : Nat → Nat → V) (f : Fact) : Prop := rel f.strict (f.a.num ρ) (f.b.num ρ)

/-- `s` is of generations before `n`. -/
def Sym.Below (n : Nat) : Sym → Prop
  | .part _ g _ _ => g < n
  | _ => True

def Fact.Below (n : Nat) (f : Fact) : Prop := f.a.Below n ∧ f.b.Below n

variable (F T) in
structure Inv (vis : Nat → Prop) (e : Elider) (s : St World) (ρ : Nat → Nat → V) : Prop where
  loc : ∀ l, F l = true → s.loc l = ρ l (e.gen l)
  copy : ∀ l, F l = true → Den ρ (s.loc l) (e.copy l)
  val : ∀ d, vis d → Den ρ (s.tmp d) (e.val d)
  cmps : ∀ d, vis d → ∀ f, e.cmps d = some f → (s.tmp d 0 (T d) ≠ 0 ↔ f.Holds ρ)
  facts : ∀ f ∈ e.facts, f.Holds ρ

variable (T) in
/-- `e` is as the analysis makes it: `W` are the temporaries written so far. -/
structure Wf (W : Nat → Prop) (e : Elider) : Prop where
  gen : ∀ l, e.gen l < e.next
  copy : ∀ l, (e.copy l).Below e.next
  val : ∀ d, (e.val d).Below e.next
  cmps : ∀ d f, e.cmps d = some f → f.Below e.next
  facts : ∀ f ∈ e.facts, f.Below e.next
  ty : ∀ d l g o t, e.val d = .part l g o t → t = T d
  fresh : ∀ d, ¬ W d → e.val d = .none ∧ e.cmps d = none

theorem Sym.Below.mono {s : Sym} (h : s.Below n) (hn : n ≤ m) : s.Below m := by
  cases s <;> simp_all [Sym.Below]; omega
theorem Fact.Below.mono {f : Fact} (h : f.Below n) (hn : n ≤ m) : f.Below m := ⟨h.1.mono hn, h.2.mono hn⟩

theorem Den.agree {s : Sym} (h : Den ρ v s) (hb : s.Below n) (ha : ∀ l g, g < n → ρ' l g = ρ l g) : Den ρ' v s := by
  cases s <;> simp_all [Den, Sym.Below]
theorem Sym.num_agree {s : Sym} (hb : s.Below n) (ha : ∀ l g, g < n → ρ' l g = ρ l g) : s.num ρ' = s.num ρ := by
  cases s <;> simp_all [Sym.num, Sym.Below]
theorem Fact.holds_agree {f : Fact} (hb : f.Below n) (ha : ∀ l g, g < n → ρ' l g = ρ l g) :
    f.Holds ρ' ↔ f.Holds ρ := by
  simp only [Fact.Holds, Sym.num_agree hb.1 ha, Sym.num_agree hb.2 ha]

/-- How `e₁` may differ from `e` once a nested list is behind that stores to `A` and writes `B`. -/
structure Ext (F : Nat → Bool) (A B : Nat → Prop) (e e₁ : Elider) : Prop where
  facts : e₁.facts = e.facts
  next : e.next ≤ e₁.next
  val : ∀ d, ¬ B d → e₁.val d = e.val d ∧ e₁.cmps d = e.cmps d
  loc : ∀ l, F l = true → (e₁.gen l = e.gen l ∧ e₁.copy l = e.copy l ∧ ¬ A l) ∨
    (e.next ≤ e₁.gen l ∧ e₁.copy l = .none)

theorem Ext.inv {s s' : St World} (h : Ext F A B e e₁) (hw : Wf T W e) (hi : Inv F T vis e s ρ)
    (hf : Fr F A B s s') (hv : ∀ d, vis d → ¬ B d) : ∃ ρ', Inv F T vis e₁ s' ρ' := by
  let ρ' : Nat → Nat → V := fun l g => if g < e.next then ρ l g else s'.loc l
  have ha : ∀ l g, g < e.next → ρ' l g = ρ l g := fun l g h => ite_eq_left h
  refine ⟨ρ', ?_, ?_, ?_, ?_, ?_⟩
  · intro l hl
    rcases h.loc l hl with ⟨h1, _, h3⟩ | ⟨h1, _⟩
    · rw [h1, ha l _ (hw.gen l), hf.loc l hl h3]; exact hi.loc l hl
    · exact (ite_eq_right (by omega)).symm
  · intro l hl
    rcases h.loc l hl with ⟨_, h2, h3⟩ | ⟨_, h2⟩
    · rw [h2, hf.loc l hl h3]; exact (hi.copy l hl).agree (hw.copy l) ha
    · rw [h2]; trivial
  · intro d hd
    rw [(h.val d (hv d hd)).1, hf.tmp d (hv d hd)]; exact (hi.val d hd).agree (hw.val d) ha
  · intro d hd f hf'
    rw [(h.val d (hv d hd)).2] at hf'
    rw [hf.tmp d (hv d hd), Fact.holds_agree (hw.cmps d f hf') ha]; exact hi.cmps d hd f hf'
  · intro f hf'
    rw [h.facts] at hf'
    exact (Fact.holds_agree (hw.facts f hf') ha).2 (hi.facts f hf')

theorem Ext.trans (h : Ext F A B e e₁) (h' : Ext F A' B' e₁ e₂) :
    Ext F (fun l => A l ∨ A' l) (fun l => B l ∨ B' l) e e₂ where
  facts := h'.facts.trans h.facts
  next := Nat.le_trans h.next h'.next
  val := fun d hd => ⟨((h'.val d fun x => hd (.inr x)).1).trans (h.val d fun x => hd (.inl x)).1,
    ((h'.val d fun x => hd (.inr x)).2).trans (h.val d fun x => hd (.inl x)).2⟩
  loc := by
    intro l hl
    have := h.next
    rcases h'.loc l hl with ⟨h1, h2, h3⟩ | ⟨h1, h2⟩
    · rw [h1, h2]
      rcases h.loc l hl with ⟨h4, h5, h6⟩ | ⟨h4, h5⟩
      · exact .inl ⟨h4, h5, fun x => x.elim h6 h3⟩
      · exact .inr ⟨h4, h5⟩
    · exact .inr ⟨by omega, h2⟩

theorem Ext.mono (h : Ext F A B e e₁) (hA : ∀ l, F l = true → A' l → A l) (hB : ∀ l, B l → B' l) : Ext F A' B' e e₁ :=
  ⟨h.facts, h.next, fun d hd => h.val d fun x => hd (hB d x),
    fun l hl => (h.loc l hl).imp (fun ⟨h1, h2, h3⟩ => ⟨h1, h2, fun x => h3 (hA l hl x)⟩) id⟩

/-- The same for the list being looked at, where `log` holds the locals whose copies are of it. -/
structure Mid (F : Nat → Bool) (A B : Nat → Prop) (e e₁ : Elider) : Prop where
  next : e.next ≤ e₁.next
  log : ∀ l ∈ e.log, l ∈ e₁.log
  val : ∀ d, ¬ B d → e₁.val d = e.val d ∧ e₁.cmps d = e.cmps d
  loc : ∀ l, F l = true → (e₁.gen l = e.gen l ∧ e₁.copy l = e.copy l ∧ ¬ A l) ∨
    (e.next ≤ e₁.gen l ∧ (e₁.copy l = .none ∨ l ∈ e₁.log))

theorem Mid.trans (h : Mid F A B e e₁) (h' : Mid F A' B' e₁ e₂) :
    Mid F (fun l => A l ∨ A' l) (fun l => B l ∨ B' l) e e₂ where
  next := Nat.le_trans h.next h'.next
  log := fun l hl => h'.log l (h.log l hl)
  val := fun d hd => ⟨((h'.val d fun x => hd (.inr x)).1).trans (h.val d fun x => hd (.inl x)).1,
    ((h'.val d fun x => hd (.inr x)).2).trans (h.val d fun x => hd (.inl x)).2⟩
  loc := by
    intro l hl
    have := h.next
    rcases h'.loc l hl with ⟨h1, h2, h3⟩ | ⟨h1, h2⟩
    · rw [h1, h2]
      rcases h.loc l hl with ⟨h4, h5, h6⟩ | ⟨h4, h5⟩
      · exact .inl ⟨h4, h5, fun x => x.elim h6 h3⟩
      · exact .inr ⟨h4, h5.imp id (h'.log l)⟩
    · exact .inr ⟨by omega, h2⟩

theorem Mid.mono (h : Mid F A B e e₁) (hA : ∀ l, F l = true → A' l → A l) (hB : ∀ l, B l → B' l) : Mid F A' B' e e₁ :=
  ⟨h.next, h.log, fun d hd => h.val d fun x => hd (hB d x),
    fun l hl => (h.loc l hl).imp (fun ⟨h1, h2, h3⟩ => ⟨h1, h2, fun x => h3 (hA l hl x)⟩) id⟩

/-! ### The parts of the analysis -/

theorem Wf.mono (h : Wf T W e) (hW : ∀ d, W d → W' d) : Wf T W' e :=
  { h with fresh := fun d hd => h.fresh d fun x => hd (hW d x) }

theorem Wf.log (h : Wf T W e) : Wf T W { e with log := g } := ⟨h.gen, h.copy, h.val, h.cmps, h.facts, h.ty, h.fresh⟩
theorem Inv.log {s : St World} (h : Inv F T vis e s ρ) : Inv F T vis { e with log := g } s ρ :=
  ⟨h.loc, h.copy, h.val, h.cmps, h.facts⟩

theorem Wf.havoc (h : Wf T W e) : Wf T W (e.havoc l) := by
  have hn : e.next ≤ e.next + 1 := by omega
  refine ⟨fun l' => ?_, fun l' => ?_, fun d => (h.val d).mono hn, fun d f hf => (h.cmps d f hf).mono hn,
    fun f hf => (h.facts f hf).mono hn, h.ty, h.fresh⟩ <;> simp only [Elider.havoc, set] <;> split
  · omega
  · have := h.gen l'; omega
  · trivial
  · exact (h.copy l').mono hn

theorem Wf.havocAll (h : Wf T W e) : Wf T W e.havocAll := by
  have hn : e.next ≤ e.next + 1 := by omega
  exact ⟨fun _ => Nat.lt_succ_self _, fun _ => trivial, fun d => (h.val d).mono hn, fun d f hf => (h.cmps d f hf).mono hn,
    fun f hf => (h.facts f hf).mono hn, h.ty, h.fresh⟩

theorem havoc_ext : Ext F (fun l' => l' = l) B e (e.havoc l) := by
  refine ⟨rfl, Nat.le_succ _, fun _ _ => ⟨rfl, rfl⟩, fun l' _ => ?_⟩
  simp only [Elider.havoc, set]
  by_cases h : l' = l
  · right; simp [h]
  · left; simp [h]

theorem havocAll_ext : Ext F (fun _ => True) B e e.havocAll :=
  ⟨rfl, Nat.le_succ _, fun _ _ => ⟨rfl, rfl⟩, fun _ _ => .inr ⟨Nat.le_refl _, rfl⟩⟩

theorem Ext.log (h : Ext F A B e e₁) : Ext F A B { e with log := g } { e₁ with log := g' } :=
  ⟨h.facts, h.next, h.val, h.loc⟩

theorem Ext.refl (h : ∀ l, ¬ A l) : Ext F A B e e := ⟨rfl, Nat.le_refl _, fun _ _ => ⟨rfl, rfl⟩, fun l _ => .inl ⟨rfl, rfl, h l⟩⟩

theorem forget_spec (L : List Nat) : ∀ e : Elider, (∀ W, Wf T W e → Wf T W (forget e L)) ∧
    Ext F (fun l => l ∈ L) (fun _ => False) e (forget e L) := by
  induction L with
  | nil => intro e; exact ⟨fun _ h => h, Ext.refl (by simp)⟩
  | cons l r ih =>
    intro e
    refine ⟨fun W h => (ih _).1 W h.havoc, ((havoc_ext (B := fun _ => False)).trans (ih (e.havoc l)).2).mono ?_ (by simp)⟩
    intro l' _ h; exact (List.mem_cons.1 h).imp id id

/-- `e'` is `e` but for its facts and its log. -/
structure Alike (e e' : Elider) : Prop where
  next : e'.next = e.next
  gen : e'.gen = e.gen
  copy : e'.copy = e.copy
  val : e'.val = e.val
  cmps : e'.cmps = e.cmps

theorem leaveNested_wf (h : Wf T W e) (h' : Wf T W' e₁) (hn : e.next ≤ e₁.next) : Wf T W' (leaveNested e e₁) := by
  have := (forget_spec (F := fun _ => true) (T := T) e₁.log e₁).1 W' h'
  have hx := (forget_spec (F := fun _ => true) (T := T) e₁.log e₁).2.next
  exact ⟨this.gen, this.copy, this.val, this.cmps, fun f hf => (h.facts f hf).mono (Nat.le_trans hn hx), this.ty, this.fresh⟩

theorem leaveNested_ext (ha : Alike e e') (h : Mid F A B e' e₁) : Ext F A B e (leaveNested e e₁) := by
  have hx := (forget_spec (F := F) (T := fun _ => 0) e₁.log e₁).2
  have hn := h.next
  rw [ha.next] at hn
  refine ⟨rfl, Nat.le_trans hn hx.next, fun d hd => ?_, fun l hl => ?_⟩
  · have := hx.val d id
    rw [← ha.val, ← ha.cmps]
    exact ⟨this.1.trans (h.val d hd).1, this.2.trans (h.val d hd).2⟩
  · have hg := h.loc l hl
    rw [ha.next, ha.gen, ha.copy] at hg
    rcases hx.loc l hl with ⟨h1, h2, h3⟩ | ⟨h1, h2⟩
    · rcases hg with ⟨h4, h5, h6⟩ | ⟨h4, h5⟩
      · exact .inl ⟨h1.trans h4, h2.trans h5, h6⟩
      · exact .inr ⟨by simp only [leaveNested]; omega, h2.trans (h5.resolve_right h3)⟩
    · exact .inr ⟨by simp only [leaveNested]; omega, h2⟩

theorem learn_alike (e : Elider) : Alike e { e.learn c b with log := g } := by
  cases c with
  | word => exact ⟨rfl, rfl, rfl, rfl, rfl⟩
  | tmp t => simp only [Elider.learn]; split <;> exact ⟨rfl, rfl, rfl, rfl, rfl⟩

theorem Ext.mid (h : Ext F A B e e₁) (hl : ∀ l ∈ e.log, l ∈ e₁.log) : Mid F A B e e₁ :=
  ⟨h.next, hl, h.val, fun l hF => (h.loc l hF).imp id fun ⟨h1, h2⟩ => ⟨h1, .inl h2⟩⟩

theorem note_spec (c : Code World) : ∀ e : Elider, (∀ W, Wf T W e → Wf T W (note F c e).1) ∧
    (∀ l ∈ e.log, l ∈ (note F c e).1.log) ∧
    Ext F (fun l => touches c l ∧ (note F c e).2 = false) (fun _ => False) e (note F c e).1 := by
  have st : ∀ (l : Nat) (k : Code World) (e : Elider), ((∀ W, Wf T W (e.stored F l .none) → Wf T W (note F k (e.stored F l .none)).1) ∧
      (∀ l' ∈ (e.stored F l .none).log, l' ∈ (note F k (e.stored F l .none)).1.log) ∧
      Ext F (fun l' => touches k l' ∧ (note F k (e.stored F l .none)).2 = false) (fun _ => False) (e.stored F l .none)
        (note F k (e.stored F l .none)).1) →
      (∀ W, Wf T W e → Wf T W (note F k (e.stored F l .none)).1) ∧
      (∀ l' ∈ e.log, l' ∈ (note F k (e.stored F l .none)).1.log) ∧
      Ext F (fun l' => (l' = l ∨ touches k l') ∧ (note F k (e.stored F l .none)).2 = false) (fun _ => False) e
        (note F k (e.stored F l .none)).1 := by
    intro l k e ⟨h1, h2, h3⟩
    by_cases hF : F l = true
    · have e₁ : e.stored F l .none = { e.havoc l with log := l :: e.log } := by
        simp [Elider.stored, Elider.havoc, hF]
      rw [e₁] at h1 h2 h3 ⊢
      refine ⟨fun W h => h1 W h.havoc.log, fun l' h => h2 l' (List.mem_cons_of_mem _ h), ?_⟩
      have hx : Ext F (fun l' => l' = l) (fun _ => False) e { e.havoc l with log := l :: e.log } := by
        have := havoc_ext (F := F) (B := fun _ => False) (l := l) (e := e)
        exact ⟨this.facts, this.next, this.val, this.loc⟩
      exact (hx.trans h3).mono (fun l' _ h => h.1.imp id fun x => ⟨x, h.2⟩) (by simp)
    · have e₁ : e.stored F l .none = e := by simp [Elider.stored, hF]
      rw [e₁] at h1 h2 h3 ⊢
      refine ⟨h1, h2, h3.mono (fun l' hl' h => ⟨h.1.resolve_left fun x => hF (x ▸ hl'), h.2⟩) (by simp)⟩
  induction c with
  | done => intro e; exact ⟨fun _ h => h, fun _ h => h, Ext.refl (by simp [touches])⟩
  | move _ _ k ih | load _ _ _ k ih | cmp _ _ _ _ k ih | other _ _ k ih | bounds _ _ k ih
  | range _ _ _ _ k ih | brIf _ _ _ k ih | leave _ k ih => intro e; exact ih e
  | store l _ k ih | storePart l _ _ _ k ih => intro e; exact st l k e (ih _)
  | tir _ k ih =>
    intro e
    exact ⟨(ih e).1, (ih e).2.1, (ih e).2.2.mono (by simp [note]) (by simp)⟩
  | ite _ a b k iha ihb ihk | within _ a b k iha ihb ihk =>
    intro e
    have ha := iha e
    have hb := ihb (note F a e).1
    have hk := ihk (note F b (note F a e).1).1
    refine ⟨fun W h => hk.1 W (hb.1 W (ha.1 W h)), fun l h => hk.2.1 l (hb.2.1 l (ha.2.1 l h)),
      ((ha.2.2.trans hb.2.2).trans hk.2.2).mono ?_ (by simp)⟩
    intro l _ ⟨h, h'⟩
    simp only [note, Bool.or_eq_false_iff] at h'
    rcases h with h | h | h
    · exact .inl (.inl ⟨h, h'.1.1⟩)
    · exact .inl (.inr ⟨h, h'.1.2⟩)
    · exact .inr ⟨h, h'.2⟩
  | block _ a k iha ihk | loop a k iha ihk | defer _ a k iha ihk =>
    intro e
    have ha := iha e
    have hk := ihk (note F a e).1
    refine ⟨fun W h => hk.1 W (ha.1 W h), fun l h => hk.2.1 l (ha.2.1 l h),
      (ha.2.2.trans hk.2.2).mono ?_ (by simp)⟩
    intro l _ ⟨h, h'⟩
    simp only [note, Bool.or_eq_false_iff] at h'
    rcases h with h | h
    · exact .inl ⟨h, h'.1⟩
    · exact .inr ⟨h, h'.2⟩

theorem noteAll_spec (c : Code World) (e : Elider) : (∀ W, Wf T W e → Wf T W (noteAll F c e)) ∧
    (∀ l ∈ e.log, l ∈ (noteAll F c e).log) ∧ Ext F (touches c) (fun _ => False) e (noteAll F c e) := by
  obtain ⟨h1, h2, h3⟩ := note_spec (F := F) (T := T) c e
  unfold noteAll
  dsimp only
  split
  · exact ⟨fun W h => (h1 W h).havocAll, h2, (h3.trans (havocAll_ext (B := fun _ => False))).mono (fun _ _ _ => .inr trivial) (by simp)⟩
  · rename_i h
    exact ⟨h1, h2, h3.mono (fun _ _ x => ⟨x, by simpa using h⟩) (by simp)⟩

theorem Wf.sym (h : Wf T W e) (a : Arg) : (e.sym a).Below e.next := by
  cases a with
  | tmp t => exact h.val t
  | word => trivial

theorem comparison_below (ha : a.Below n) (hb : b.Below n) : (comparison op a b).Below n := by
  cases op <;> first | exact ⟨ha, hb⟩ | exact ⟨hb, ha⟩

theorem Wf.learn (h : Wf T W e) : Wf T W (e.learn c b) := by
  cases c with
  | word => exact h
  | tmp t =>
    simp only [Elider.learn]
    split
    · exact h
    · rename_i f hf
      refine ⟨h.gen, h.copy, h.val, h.cmps, fun g hg => ?_, h.ty, h.fresh⟩
      rcases List.mem_cons.1 hg with rfl | hg
      · split
        · exact h.cmps t _ hf
        · exact ⟨(h.cmps t _ hf).2, (h.cmps t _ hf).1⟩
      · exact h.facts g hg

theorem learn_same (e : Elider) (c : Arg) (b : Bool) : (e.learn c b).gen = e.gen ∧ (e.learn c b).copy = e.copy ∧
    (e.learn c b).val = e.val ∧ (e.learn c b).cmps = e.cmps ∧ (e.learn c b).next = e.next ∧ (e.learn c b).log = e.log := by
  cases c with
  | word => simp [Elider.learn]
  | tmp t => simp only [Elider.learn]; split <;> simp

theorem not_rel : ¬ rel s a b ↔ rel (!s) b a := by cases s <;> simp [rel] <;> omega

theorem Inv.learn {s : St World} (h : Inv F T vis e s ρ) (hc : Reads vis c) (ht : truth T s c = b) :
    Inv F T vis (e.learn c b) s ρ := by
  cases c with
  | word => exact h
  | tmp t =>
    simp only [Elider.learn]
    split
    · exact h
    · rename_i f hf
      refine ⟨h.loc, h.copy, h.val, h.cmps, fun g hg => ?_⟩
      rcases List.mem_cons.1 hg with rfl | hg
      · have := h.cmps t hc f hf
        simp only [truth, num] at ht
        split
        · rename_i hb; subst hb; exact this.1 (by simpa using ht)
        · rename_i hb
          have hb : b = false := by simpa using hb
          subst hb
          have : ¬ f.Holds ρ := fun x => (this.2 x) (by simpa using ht)
          exact not_rel.1 this
      · exact h.facts g hg

theorem same_eq (h : same a b = true) : a = b := by simp [same] at h; exact h.2

theorem plain_sound (h : plain a b s = true) : rel s (a.num ρ) (b.num ρ) := by
  unfold plain at h
  split at h
  · cases s <;> simpa [rel, Sym.num] using h
  · split at h
    · rename_i h'
      simp only [Bool.and_eq_true, Bool.not_eq_true', beq_iff_eq] at h'
      obtain ⟨⟨rfl, rfl⟩, _⟩ := h'
      simp [rel, Sym.num]
    · simp only [Bool.and_eq_true, Bool.not_eq_true'] at h
      obtain ⟨rfl, h⟩ := h
      rw [same_eq h]; simp [rel]

theorem holds_sound {e : Elider} {a b : Sym} {s : Bool} (hf : ∀ f ∈ e.facts, f.Holds ρ) (h : e.holds a b s = true) : rel s (a.num ρ) (b.num ρ) := by
  simp only [Elider.holds, Bool.or_eq_true, List.any_eq_true, Bool.and_eq_true] at h
  rcases h with h | ⟨f, hf1, h1, h⟩
  · exact plain_sound h
  · have h2 := hf f hf1
    rw [← same_eq h1]
    unfold Fact.Holds at h2
    rcases h with h | ⟨g, hg1, h3, h⟩
    · have := plain_sound (ρ := ρ) h
      cases s <;> cases hs : f.strict <;> simp_all [rel] <;> omega
    · have h4 := hf g hg1
      have := plain_sound (ρ := ρ) h
      unfold Fact.Holds at h4
      rw [same_eq h3] at h4
      cases s <;> cases hs : f.strict <;> cases hs' : g.strict <;> simp_all [rel] <;> omega

theorem Inv.den {s : St World} (h : Inv F T vis e s ρ) (ha : Reads vis a) : Den ρ (value s a) (e.sym a) := by
  cases a with
  | tmp t => exact h.val t ha
  | word => rfl

theorem Inv.known {s : St World} (h : Inv F T vis e s ρ) (hw : Wf T W e) (ha : Reads vis a) (hn : e.sym a ≠ .none) :
    num T s a = (e.sym a).num ρ := by
  cases a with
  | word => rfl
  | tmp t =>
    have h1 := h.val t ha
    have h2 := hw.ty t
    simp only [Elider.sym] at hn ⊢
    generalize e.val t = x at *
    cases x with
    | none => exact absurd rfl hn
    | const c => simp only [Den] at h1; simp [num, h1, V.const, Sym.num]
    | part l g o t' =>
      simp only [Den] at h1
      simp [num, h1, V.part, Sym.num, h2 l g o t' rfl]

theorem comparison_eval (op : CmpOp) (a b : Sym) :
    op.eval (a.num ρ) (b.num ρ) = true ↔ (comparison op a b).Holds ρ := by
  cases op <;> simp [CmpOp.eval, comparison, Fact.Holds, rel]

/-! ### A list -/

theorem Mid.of_same (h1 : e'.next = e.next) (h2 : e'.log = e.log) (h3 : e'.gen = e.gen) (h4 : e'.copy = e.copy)
    (h5 : ∀ d, ¬ B d → e'.val d = e.val d ∧ e'.cmps d = e.cmps d) (h6 : ∀ l, ¬ A l) : Mid F A B e e' :=
  ⟨by omega, by simp [h2], h5, fun l _ => .inl ⟨by rw [h3], by rw [h4], h6 l⟩⟩

theorem stored_mid (e : Elider) (l : Nat) (v : Sym) : Mid F (fun l' => l' = l) (fun _ => False) e (e.stored F l v) := by
  by_cases hF : F l = true
  · simp only [Elider.stored, hF, ite_true]
    refine ⟨Nat.le_succ _, fun l' h => List.mem_cons_of_mem _ h, fun _ _ => ⟨rfl, rfl⟩, fun l' _ => ?_⟩
    by_cases h : l' = l
    · right; simp [h, Elider.havoc, set]
    · left; simp [h, Elider.havoc, set]
  · simp only [Elider.stored, hF]
    exact ⟨Nat.le_refl _, fun _ h => h, fun _ _ => ⟨rfl, rfl⟩, fun l' h => .inl ⟨rfl, rfl, fun x => hF (x ▸ h)⟩⟩

theorem Mid.of_alike (h : Alike e e') (hl : ∀ l ∈ e.log, l ∈ e'.log) : Mid F (fun _ => False) (fun _ => False) e e' :=
  ⟨by rw [h.next]; exact Nat.le_refl _, hl, fun d _ => by rw [h.val, h.cmps]; exact ⟨rfl, rfl⟩,
    fun l _ => .inl ⟨by rw [h.gen], by rw [h.copy], id⟩⟩

theorem learn_log (e : Elider) : (e.learn c b).log = e.log := by
  cases c with
  | word => rfl
  | tmp t => simp only [Elider.learn]; split <;> rfl

theorem learn_mid (e : Elider) : Mid F (fun _ => False) (fun _ => False) e (e.learn c b) := by
  refine .of_alike (learn_alike (g := (e.learn c b).log) e) fun l h => ?_
  show l ∈ (e.learn c b).log
  rw [learn_log]; exact h

theorem leaveNested_log (e e₁ : Elider) : ∀ l ∈ e.log, l ∈ (leaveNested e e₁).log :=
  fun _ h => List.mem_append_right _ h

theorem alike_log (e : Elider) : Alike e { e with log := g } := ⟨rfl, rfl, rfl, rfl, rfl⟩

/-- What is known once a loop is behind. -/
theorem loop_ext {c : Code World} (h : ∀ e : Elider, Mid F (touches c) (writes c) e (elide F T c e).2) (e : Elider) :
    Ext F (touches c) (writes c) e
      { leaveNested e (leaveNested (noteAll F c { e with log := [] })
          (elide F T c { noteAll F c { e with log := [] } with log := [] }).2) with facts := e.facts } := by
  have h1 := (noteAll_spec (F := F) (T := T) c { e with log := [] }).2.2
  have h2 := leaveNested_ext (alike_log (g := []) _) (h { noteAll F c { e with log := [] } with log := [] })
  have h3 := (h1.trans h2).mono (A' := touches c) (B' := writes c) (fun _ _ h => .inl h) (fun _ h => h.resolve_left id)
  have := leaveNested_ext (alike_log (g := []) e) (h3.mid (by simp))
  exact ⟨rfl, this.next, this.val, this.loc⟩

theorem learn_if_mid (e : Elider) (p : Bool) : Mid F (fun _ => False) (fun _ => False) e (if p then e.learn c b else e) := by
  split
  · exact learn_mid e
  · exact .of_alike ⟨rfl, rfl, rfl, rfl, rfl⟩ fun _ h => h

theorem elide_mid (c : Code World) : ∀ e : Elider, Mid F (touches c) (writes c) e (elide F T c e).2 := by
  have val1 : ∀ {A : Nat → Prop} {B : Nat → Prop} {e : Elider} {d v}, B d → (∀ l, ¬ A l) → Mid F A B e { e with val := set e.val d v } :=
    fun hB hA => .of_same rfl rfl rfl rfl (fun t ht => ⟨ite_eq_right fun h => ht (by rw [h]; exact hB), rfl⟩) hA
  induction c with
  | done => intro e; exact .of_same rfl rfl rfl rfl (fun _ _ => ⟨rfl, rfl⟩) (fun _ h => h)
  | move d v k ih | load d l o k ih =>
    intro e
    exact ((val1 (A := fun _ => False) (B := fun t => t = d) rfl (fun _ h => h)).trans (ih _)).mono (fun _ _ h => .inr h) fun _ h => h
  | cmp d op a b k ih =>
    intro e
    refine (Mid.trans (A := fun _ => False) (B := fun t => t = d) ?_ (ih _)).mono (fun _ _ h => .inr h) fun _ h => h
    split
    · exact .of_same rfl rfl rfl rfl (fun t ht => ⟨rfl, ite_eq_right ht⟩) (fun _ h => h)
    · exact .of_same rfl rfl rfl rfl (fun _ _ => ⟨rfl, rfl⟩) (fun _ h => h)
  | store l v k ih | storePart l _ _ v k ih =>
    intro e
    exact ((stored_mid e l _).trans (ih _)).mono (fun _ _ h => h) fun _ h => h.resolve_left id
  | other d f k ih => intro e; exact (ih e).mono (fun _ _ h => h) fun _ h => .inr h
  | tir f k ih =>
    intro e
    exact (((havocAll_ext (B := fun _ => False)).mid (e := e) (fun _ h => h)).trans (ih _)).mono (fun _ _ _ => .inl trivial)
      fun _ h => h.resolve_left id
  | bounds _ _ k ih | range _ _ _ _ k ih | leave _ k ih => intro e; exact ih e
  | brIf c neg l k ih =>
    intro e
    exact ((learn_mid e).trans (ih _)).mono (fun _ _ h => .inr h) fun _ h => h.resolve_left id
  | ite c a b k iha ihb ihk =>
    intro e
    exact ((((((leaveNested_ext (learn_alike e) (iha _)).mid (leaveNested_log e _)).trans
      ((leaveNested_ext (learn_alike _) (ihb _)).mid (leaveNested_log _ _))).trans
      (learn_if_mid _ _)).trans (learn_if_mid _ _)).trans (ihk _)).mono
      (fun _ _ h => by rcases h with h | h | h <;> simp [h]) (fun _ h => by simpa [writes, or_assoc] using h)
  | within l a b k iha ihb ihk =>
    intro e
    exact ((((leaveNested_ext (alike_log e) (iha _)).mid (leaveNested_log e _)).trans
      ((leaveNested_ext (alike_log _) (ihb _)).mid (leaveNested_log _ _))).trans (ihk _)).mono
      (fun _ _ h => by rcases h with h | h | h <;> simp [h]) (fun _ h => by simpa [writes, or_assoc] using h)
  | block l a k iha ihk =>
    intro e
    exact (((leaveNested_ext (alike_log e) (iha _)).mid (leaveNested_log e _)).trans (ihk _)).mono (fun _ _ h => h) fun _ h => h
  | loop a k iha ihk =>
    intro e
    exact (((loop_ext iha e).mid (leaveNested_log e _)).trans (ihk _)).mono (fun _ _ h => h) fun _ h => h
  | defer w a k iha ihk =>
    intro e
    exact (((noteAll_spec (F := F) (T := T) a e).2.2.mid (noteAll_spec (F := F) (T := T) a e).2.1).trans (ihk _)).mono
      (fun _ _ h => h) fun _ h => .inr (h.resolve_left id)

theorem Wf.loadSym (h : Wf T W e) (l o : Nat) (t : Ty) : (e.loadSym F l o t).Below e.next ∧
    ∀ l' g o' t', e.loadSym F l o t = .part l' g o' t' → t' = t := by
  have hc := h.copy l
  have hg := h.gen l
  unfold Elider.loadSym
  split
  · split
    · split <;> exact ⟨trivial, by simp⟩
    · rename_i h; rw [h] at hc; exact ⟨hc, by simp +contextual⟩
    · exact ⟨hg, by simp +contextual⟩
  · exact ⟨trivial, by simp⟩

theorem Wf.val' (h : Wf T W e) (hs : s.Below e.next) (ht : ∀ l g o t, s = .part l g o t → t = T d) :
    Wf T (fun t => W t ∨ t = d) { e with val := set e.val d s } := by
  refine ⟨h.gen, h.copy, fun x => ?_, h.cmps, h.facts, fun x => ?_, fun x hx => ?_⟩
  · simp only [set]; split
    · exact hs
    · exact h.val x
  · simp only [set]; split
    · rename_i q; subst q; exact ht
    · exact h.ty x
  · simp only [set]; rw [ite_eq_right fun q => hx (.inr q)]; exact h.fresh x fun q => hx (.inl q)

theorem Wf.cmps' (h : Wf T W e) {f : Fact} (hf : f.Below e.next) :
    Wf T (fun t => W t ∨ t = d) { e with cmps := set e.cmps d (some f) } := by
  refine ⟨h.gen, h.copy, h.val, fun x f' => ?_, h.facts, h.ty, fun x hx => ?_⟩
  · simp only [set]; split
    · intro q; cases q; exact hf
    · exact h.cmps x f'
  · simp only [set]; rw [ite_eq_right fun q => hx (.inr q)]; exact h.fresh x fun q => hx (.inl q)

theorem Wf.stored (h : Wf T W e) (hs : s.Below e.next) : Wf T W (e.stored F l s) := by
  unfold Elider.stored
  split
  · have h' : Wf T W (e.havoc l) := h.havoc
    refine ⟨h'.gen, fun l' => ?_, h'.val, h'.cmps, h'.facts, h.ty, h.fresh⟩
    simp only [set]; split
    · exact hs.mono (Nat.le_succ _)
    · exact (h.copy l').mono (Nat.le_succ _)
  · exact h

theorem Wf.move (h : Wf T W e) (ht : ∀ t, v = .tmp t → T d = T t) :
    Wf T (fun t => W t ∨ t = d) { e with val := set e.val d (e.sym v) } := by
  refine h.val' (h.sym v) fun l g o t hs => ?_
  cases v with
  | word => simp [Elider.sym] at hs
  | tmp t' => rw [ht t' rfl]; exact h.ty t' l g o t hs

theorem Wf.cmpIf (h : Wf T W e) (p : Bool) (op : CmpOp) (a b : Arg) :
    Wf T (fun t => W t ∨ t = d) (if p then { e with cmps := set e.cmps d (some (comparison op (e.sym a) (e.sym b))) } else e) := by
  split
  · exact h.cmps' (comparison_below (h.sym a) (h.sym b))
  · exact h.mono fun _ h => .inl h

theorem Wf.learnIf (h : Wf T W e) (p : Bool) : Wf T W (if p then e.learn c b else e) := by
  split
  · exact h.learn
  · exact h

theorem learn_next (e : Elider) : ({ e.learn c b with log := g } : Elider).next = e.next := (learn_alike e).next

theorem elide_next (c : Code World) (e : Elider) : e.next ≤ (elide F T c e).2.next := (elide_mid c e).next

theorem elide_log_next (c : Code World) (e : Elider) :
    e.next ≤ (elide F T c { e with log := [] }).2.next :=
  elide_next (F := F) (T := T) c { e with log := [] }

theorem elide_learn_next (c : Code World) (e : Elider) :
    e.next ≤ (elide F T c { e.learn a b with log := g }).2.next := by
  have := elide_next (F := F) (T := T) c { e.learn a b with log := g }
  rwa [learn_next] at this

theorem elide_wf (c : Code World) : ∀ W vis (e : Elider), Ok T W vis c → Wf T W e →
    Wf T (fun t => W t ∨ writes c t) (elide F T c e).2 := by
  induction c with
  | done => intro W vis e _ h; exact h.mono fun _ h => .inl h
  | move d v k ih =>
    intro W vis e hk h
    exact (ih _ _ _ hk.2.2.2 (h.move hk.2.2.1)).mono fun _ => by simp [writes, or_assoc]
  | load d l o k ih =>
    intro W vis e hk h
    exact (ih _ _ _ hk.2 (h.val' (h.loadSym l o _).1 (h.loadSym l o _).2)).mono fun _ => by simp [writes, or_assoc]
  | cmp d op a b k ih =>
    intro W vis e hk h
    exact (ih _ _ _ hk.2.2.2 (h.cmpIf _ op a b)).mono fun _ => by simp [writes, or_assoc]
  | store l v k ih => intro W vis e hk h; exact ih _ _ _ hk.2 (h.stored (h.sym v))
  | storePart l _ _ v k ih => intro W vis e hk h; exact ih _ _ _ hk.2 (h.stored trivial)
  | other d f k ih =>
    intro W vis e hk h
    exact (ih _ _ _ hk.2 (h.mono fun _ h => .inl h)).mono fun _ => by simp [writes, or_assoc]
  | tir f k ih => intro W vis e hk h; exact ih _ _ _ hk h.havocAll
  | leave f k ih => intro W vis e hk h; exact ih _ _ _ hk h
  | bounds _ _ k ih => intro W vis e hk h; exact ih _ _ _ hk.2.2 h
  | range _ _ _ _ k ih => intro W vis e hk h; exact ih _ _ _ hk.2.2.2 h
  | brIf c neg l k ih => intro W vis e hk h; exact ih _ _ _ hk.2 h.learn
  | ite c a b k iha ihb ihk =>
    intro W vis e hk h
    have h1 := leaveNested_wf h (iha _ _ _ hk.2.1 (h.learn (c := c) (b := true)).log) (elide_learn_next (g := []) a e)
    have h2 := leaveNested_wf h1 (ihb _ _ _ hk.2.2.1 (h1.learn (c := c) (b := false)).log) (elide_learn_next (g := []) b _)
    exact (ihk _ _ _ hk.2.2.2 ((h2.learnIf _).learnIf _)).mono fun _ => by simp [writes, or_assoc]
  | within l a b k iha ihb ihk =>
    intro W vis e hk h
    have h1 := leaveNested_wf h (iha _ _ _ hk.1 (h.log (g := []))) (elide_log_next a _)
    have h2 := leaveNested_wf h1 (ihb _ _ _ hk.2.1 (h1.log (g := []))) (elide_log_next b _)
    exact (ihk _ _ _ hk.2.2 h2).mono fun _ => by simp [writes, or_assoc]
  | block l a k iha ihk =>
    intro W vis e hk h
    have h1 := leaveNested_wf h (iha _ _ _ hk.1 (h.log (g := []))) (elide_log_next a _)
    exact (ihk _ _ _ hk.2 h1).mono fun _ => by simp [writes, or_assoc]
  | defer w a k iha ihk =>
    intro W vis e hk h
    exact (ihk _ _ _ hk.2 (((noteAll_spec (F := F) (T := T) a e).1 W h).mono fun _ h => .inl h)).mono fun _ => by simp [writes, or_assoc]
  | loop a k iha ihk =>
    intro W vis e hk h
    have h0 := (noteAll_spec (F := F) (T := T) a { e with log := [] }).1 W (h.log (g := []))
    have n0 := (noteAll_spec (F := F) (T := T) a { e with log := [] }).2.2.next
    have h1 := leaveNested_wf h0 (iha _ _ _ hk.1 (h0.log (g := []))) (elide_log_next a _)
    have n1 := (leaveNested_ext (alike_log (g := []) _) (elide_mid (F := F) (T := T) a { noteAll F a { e with log := [] } with log := [] })).next
    have h2 := leaveNested_wf h h1 (Nat.le_trans n0 n1)
    exact (ihk _ _ _ hk.2 h2).mono fun _ => by simp [writes, or_assoc]

/-! ### Every run is the same -/

theorem Inv.narrow {s : St World} (h : Inv F T vis e s ρ) (hv : ∀ d, vis' d → vis d) : Inv F T vis' e s ρ :=
  ⟨h.loc, h.copy, fun d hd => h.val d (hv d hd), fun d hd => h.cmps d (hv d hd), h.facts⟩

theorem Inv.learnIf {s : St World} (h : Inv F T vis e s ρ) (hc : Reads vis c) (ht : p = true → truth T s c = b) :
    Inv F T vis (if p then e.learn c b else e) s ρ := by
  split
  · rename_i q; exact h.learn hc (ht q)
  · exact h

/-- Writing temporary `d`, of which `x` is known (and no comparison). -/
theorem Inv.write {s : St World} (h : Inv F T vis e s ρ) (hw : Wf T W e) (hd : ¬ W d) (hx : Den ρ v x) :
    Inv F T (fun t => vis t ∨ t = d) { e with val := set e.val d x } { s with tmp := set s.tmp d v } ρ := by
  refine ⟨h.loc, h.copy, fun t ht => ?_, fun t ht f hf => ?_, h.facts⟩
  · by_cases q : t = d
    · simp only [set, q, ite_true]; exact hx
    · simp only [set, q, ite_false]; exact h.val t (ht.resolve_right q)
  · have q : t ≠ d := fun q => by
      dsimp only at hf
      rw [q, (hw.fresh d hd).2] at hf; cases hf
    simp only [set, q, ite_false]; exact h.cmps t (ht.resolve_right q) f hf

theorem set_self (f : Nat → α) (d : Nat) : set f d (f d) = f := by
  funext x; simp only [set]; split
  · rename_i h; rw [h]
  · rfl

theorem Inv.write' {s : St World} (h : Inv F T vis e s ρ) (hw : Wf T W e) (hd : ¬ W d) :
    Inv F T (fun t => vis t ∨ t = d) e { s with tmp := set s.tmp d v } ρ := by
  have := h.write (v := v) (x := e.val d) hw hd (by rw [(hw.fresh d hd).1]; trivial)
  rwa [set_self] at this

theorem Inv.compare {s : St World} (h : Inv F T vis e s ρ) (hw : Wf T W e) (hd : ¬ W d)
    (ha : Reads vis a) (hb : Reads vis b) :
    Inv F T (fun t => vis t ∨ t = d)
      (if e.sym a != .none && e.sym b != .none then
        { e with cmps := set e.cmps d (some (comparison op (e.sym a) (e.sym b))) } else e)
      { s with tmp := set s.tmp d (fun _ _ => if op.eval (num T s a) (num T s b) then 1 else 0) } ρ := by
  have h' := h.write' (v := fun _ _ => if op.eval (num T s a) (num T s b) then 1 else 0) hw hd
  split
  · rename_i q
    simp only [Bool.and_eq_true, bne_iff_ne] at q
    refine ⟨h'.loc, h'.copy, h'.val, fun t ht f hf => ?_, h'.facts⟩
    by_cases q' : t = d
    · subst q'
      simp only [set, ite_true, Option.some.injEq] at hf ⊢
      subst hf
      rw [← comparison_eval, ← h.known hw ha q.1, ← h.known hw hb q.2]
      split <;> simp_all
    · simp only [set, q', ite_false] at hf
      exact h'.cmps t ht f hf
  · exact h'

theorem Inv.load {s : St World} (h : Inv F T vis e s ρ) (l o : Nat) (t : Ty) :
    Den ρ ((s.loc l).part o) (e.loadSym F l o t) := by
  unfold Elider.loadSym
  split
  · rename_i hF
    have hc := h.copy l hF
    split
    · rename_i c q
      rw [q] at hc
      simp only [Den] at hc
      split
      · rename_i q; subst q; rw [hc]; funext o' t'; simp [V.part]
      · trivial
    · rename_i q
      rw [q] at hc
      simp only [Den] at hc ⊢
      rw [hc]; funext o' t'; simp [V.part, Nat.add_assoc]
    · simp only [Den]; rw [h.loc l hF]
  · trivial

/-- Storing to local `l` what is known to be `x`. -/
theorem Inv.store {s : St World} (h : Inv F T vis e s ρ) (hw : Wf T W e) (hx : Den ρ v x) (hb : x.Below e.next) :
    ∃ ρ', Inv F T vis (e.stored F l x) { s with loc := set s.loc l v } ρ' := by
  by_cases hF : F l = true
  · have he : Ext F (fun l' => l' = l) (fun _ => False) e (e.havoc l) := havoc_ext
    let ρ' : Nat → Nat → V := fun l' g => if g < e.next then ρ l' g else v
    have ha : ∀ l g, g < e.next → ρ' l g = ρ l g := fun l g h => ite_eq_left h
    refine ⟨ρ', ?_⟩
    simp only [Elider.stored, hF, ite_true]
    refine ⟨fun l' hl => ?_, fun l' hl => ?_, fun d hd => (h.val d hd).agree (hw.val d) ha,
      fun d hd f hf => (h.cmps d hd f hf).trans (Fact.holds_agree (hw.cmps d f hf) ha).symm,
      fun f hf => (Fact.holds_agree (hw.facts f hf) ha).2 (h.facts f hf)⟩
    · by_cases q : l' = l
      · simp [set, Elider.havoc, q, ρ']
      · simp only [set, Elider.havoc, q, ite_false]; rw [ha _ _ (hw.gen l')]; exact h.loc l' hl
    · by_cases q : l' = l
      · simp only [set, q, ite_true]; exact hx.agree hb ha
      · simp only [set, q, ite_false]; exact (h.copy l' hl).agree (hw.copy l') ha
  · refine ⟨ρ, ?_⟩
    simp only [Elider.stored, hF]
    have q : ∀ l', F l' = true → l' ≠ l := fun l' h q => hF (q ▸ h)
    exact ⟨fun l' hl => by simp only [set, q l' hl, ite_false]; exact h.loc l' hl,
      fun l' hl => by simp only [set, q l' hl, ite_false]; exact h.copy l' hl, h.val, h.cmps, h.facts⟩

theorem proven_sound {s : St World} (h : Inv F T vis e s ρ) (hw : Wf T W e) (hi : Reads vis i) (hn : Reads vis n)
    (hp : e.proven i n = true) : num T s i < num T s n := by
  simp only [Elider.proven, Bool.and_eq_true, bne_iff_ne] at hp
  have := holds_sound h.facts hp.2
  rw [h.known hw hi hp.1.1, h.known hw hn hp.1.2]
  simpa [rel] using this

theorem rangeProven_sound {s : St World} (h : Inv F T vis e s ρ) (hw : Wf T W e) (h1 : Reads vis lo) (h2 : Reads vis hi)
    (h3 : ∀ n, len = some n → Reads vis n) (hp : e.rangeProven lo hi len incl = true) :
    inRange (num T s lo) (num T s hi) (len.map (num T s)) incl = true := by
  simp only [Elider.rangeProven, Bool.and_eq_true, bne_iff_ne] at hp
  obtain ⟨⟨⟨p1, p2⟩, p3⟩, p4⟩ := hp
  have q1 := holds_sound h.facts p3
  rw [← h.known hw h1 p1, ← h.known hw h2 p2] at q1
  simp only [rel, Bool.false_eq_true, ite_false] at q1
  simp only [inRange, Bool.and_eq_true]
  refine ⟨by split <;> simp <;> omega, ?_⟩
  cases len with
  | none => rfl
  | some n =>
    simp only [Bool.and_eq_true, bne_iff_ne] at p4
    have q2 := holds_sound h.facts p4.2
    rw [← h.known hw h2 p2, ← h.known hw (h3 n rfl) p4.1] at q2
    cases incl <;> simpa [rel] using q2

theorem andThen_eq {r : Out × St World} (h : r.1 = .norm → k r.2 = k' r.2) : andThen r k = andThen r k' := by
  obtain ⟨o, s⟩ := r
  cases o <;> first | rfl | exact h rfl

theorem truth_fr {s s' : St World} (h : Fr F A B s s') (hc : Reads vis c) (hv : ∀ d, vis d → ¬ B d) :
    truth T s' c = truth T s c := by
  cases c with
  | word => rfl
  | tmp t => simp only [truth, num]; rw [h.tmp t (hv t hc)]

theorem writes_new (c : Code World) : ∀ W vis, Ok T W vis c → ∀ d, writes c d → ¬ W d := by
  induction c with
  | done => intro W vis _ d h; exact h.elim
  | move | load | cmp =>
    rename_i ih
    intro W vis hk d h
    rcases h with rfl | h
    · exact hk.1
    · first
        | exact fun hW => ih _ _ hk.2.2.2 d h (.inl hW)
        | exact fun hW => ih _ _ hk.2 d h (.inl hW)
  | other d' f k ih =>
    intro W vis hk d h
    rcases h with h | h
    · exact hk.1 d h
    · exact fun hW => ih _ _ hk.2 d h (.inl hW)
  | store _ _ _ ih | storePart _ _ _ _ _ ih | brIf _ _ _ _ ih => intro W vis hk; exact ih _ _ hk.2
  | tir _ _ ih | leave _ _ ih => intro W vis hk; exact ih _ _ hk
  | bounds _ _ _ ih => intro W vis hk; exact ih _ _ hk.2.2
  | range _ _ _ _ _ ih => intro W vis hk; exact ih _ _ hk.2.2.2
  | ite c a b k iha ihb ihk =>
    intro W vis hk d h hW
    rcases h with h | h | h
    · exact iha _ _ hk.2.1 d h hW
    · exact ihb _ _ hk.2.2.1 d h (.inl hW)
    · exact ihk _ _ hk.2.2.2 d h (.inl (.inl hW))
  | within l a b k iha ihb ihk =>
    intro W vis hk d h hW
    rcases h with h | h | h
    · exact iha _ _ hk.1 d h hW
    · exact ihb _ _ hk.2.1 d h (.inl hW)
    · exact ihk _ _ hk.2.2 d h (.inl (.inl hW))
  | block _ a k iha ihk | loop a k iha ihk | defer _ a k iha ihk =>
    intro W vis hk d h hW
    rcases h with h | h
    · exact iha _ _ hk.1 d h hW
    · exact ihk _ _ hk.2 d h (.inl hW)

theorem loopN_eq {b b' : St World → Out × St World} (P : St World → Prop) (hP : ∀ s, P s → P (b' s).2)
    (h : ∀ s, P s → b s = b' s) (n : Nat) : ∀ s, P s → loopN b n s = loopN b' n s := by
  induction n with
  | zero => intros; rfl
  | succ n ih =>
    intro s hs
    simp only [loopN]
    rw [h s hs]
    exact andThen_eq fun _ => ih _ (hP s hs)

theorem elide_exec (n : Nat) (c : Code World) : ∀ W vis (e : Elider) s ρ, Ok T W vis c → Wf T W e → (∀ d, vis d → W d) →
    Inv F T vis e s ρ → exec F T n (elide F T c e).1 s = exec F T n c s := by
  induction c with
  | done => intros; rfl
  | move d v k ih =>
    intro W vis e s ρ hk hw hv hi
    exact ih _ _ _ _ _ hk.2.2.2 (hw.move hk.2.2.1) (fun d h => h.imp (hv d) id) (hi.write hw hk.1 (hi.den hk.2.1))
  | load d l o k ih =>
    intro W vis e s ρ hk hw hv hi
    exact ih _ _ _ _ _ hk.2 (hw.val' (hw.loadSym l o _).1 (hw.loadSym l o _).2) (fun d h => h.imp (hv d) id)
      (hi.write hw hk.1 (hi.load l o _))
  | cmp d op a b k ih =>
    intro W vis e s ρ hk hw hv hi
    exact ih _ _ _ _ _ hk.2.2.2 (hw.cmpIf _ op a b) (fun d h => h.imp (hv d) id) (hi.compare hw hk.1 hk.2.1 hk.2.2.1)
  | store l v k ih =>
    intro W vis e s ρ hk hw hv hi
    obtain ⟨ρ', hi'⟩ := hi.store (l := l) hw (hi.den hk.1) (hw.sym v)
    exact ih _ _ _ _ _ hk.2 (hw.stored (hw.sym v)) hv hi'
  | storePart l o m v k ih =>
    intro W vis e s ρ hk hw hv hi
    obtain ⟨ρ', hi'⟩ := hi.store (l := l) (x := .none) hw trivial trivial
    exact ih _ _ _ _ _ hk.2 (hw.stored trivial) hv hi'
  | other d f k ih =>
    intro W vis e s ρ hk hw hv hi
    refine andThen_eq fun _ => ih _ _ _ _ ρ hk.2 (hw.mono fun _ h => .inl h) (fun d h => h.imp (hv d) id) ?_
    have hi' : Inv F T vis e (s.limit F d (f s).2) ρ := by
      have ht : ∀ t, vis t → (s.limit F d (f s).2).tmp t = s.tmp t := fun t ht =>
        ite_eq_right fun h => hk.1 t h (hv t ht)
      have hl : ∀ l, F l = true → (s.limit F d (f s).2).loc l = s.loc l := fun l h => ite_eq_left h
      exact ⟨fun l h => (hl l h).trans (hi.loc l h), fun l h => by rw [hl l h]; exact hi.copy l h,
        fun t h => by rw [ht t h]; exact hi.val t h, fun t h => by rw [ht t h]; exact hi.cmps t h, hi.facts⟩
    cases d with
    | none => exact hi'.narrow fun d h => h.elim id (by simp)
    | some d =>
      have := hi'.write' (v := (s.limit F (some d) (f s).2).tmp d) hw (hk.1 d rfl)
      rw [set_self] at this
      exact this.narrow fun t h => h.imp id fun h => (Option.some.inj h).symm
  | tir f k ih =>
    intro W vis e s ρ hk hw hv hi
    refine andThen_eq fun _ => ?_
    obtain ⟨ρ', hi'⟩ := (havocAll_ext (B := fun _ => False)).inv (s' := { (f s).2 with tmp := s.tmp }) hw hi
      ⟨fun _ _ h => absurd trivial h, fun _ _ => rfl⟩ fun _ _ => id
    exact ih _ _ _ _ _ hk hw.havocAll hv hi'
  | leave => intros; rfl
  | bounds i m k ih =>
    intro W vis e s ρ hk hw hv hi
    have := ih _ _ _ _ _ hk.2.2 hw hv hi
    simp only [elide]
    split
    · rename_i hp
      rw [this]; simp only [exec, ite_eq_left (proven_sound hi hw hk.1 hk.2.1 hp)]
    · simp only [exec, this]
  | range lo hi' len incl k ih =>
    intro W vis e s ρ hk hw hv hi
    have := ih _ _ _ _ _ hk.2.2.2 hw hv hi
    simp only [elide]
    split
    · rename_i hp
      rw [this]; simp only [exec, ite_eq_left (rangeProven_sound hi hw hk.1 hk.2.1 hk.2.2.1 hp)]
    · simp only [exec, this]
  | brIf c neg l k ih =>
    intro W vis e s ρ hk hw hv hi
    simp only [elide, exec]
    split
    · rename_i h; exact ih _ _ _ _ _ hk.2 hw.learn hv (hi.learn hk.1 h)
    · rfl
  | ite c a b k iha ihb ihk =>
    intro W vis e s ρ hk hw hv hi
    have ea := iha _ _ { e.learn c true with log := [] } s ρ hk.2.1 (hw.learn.log (g := [])) hv
    have w1 := leaveNested_wf hw (elide_wf (F := F) a _ _ hk.2.1 ((hw.learn (c := c) (b := true)).log (g := [])) (e := { e.learn c true with log := [] })) (elide_learn_next (g := []) a e)
    have x1 := leaveNested_ext (learn_alike (c := c) (b := true) (g := []) e) (elide_mid (F := F) (T := T) a _)
    simp only [elide, exec]
    generalize leaveNested e _ = e₁ at w1 x1 ⊢
    generalize (elide F T a _).1 = a' at ea ⊢
    have na := writes_new a _ _ hk.2.1
    have nb := writes_new b _ _ hk.2.2.1
    obtain ⟨ρ₁, i1⟩ := x1.inv hw hi Fr.refl fun d h h' => na d h' (hv d h)
    have eb := ihb _ _ { e₁.learn c false with log := [] } s ρ₁ hk.2.2.1 (w1.learn.log (g := [])) (fun d h => .inl (hv d h))
    have w2 := leaveNested_wf w1 (elide_wf (F := F) b _ _ hk.2.2.1 ((w1.learn (c := c) (b := false)).log (g := [])) (e := { e₁.learn c false with log := [] })) (elide_learn_next (g := []) b e₁)
    have x2 := x1.trans (leaveNested_ext (learn_alike (c := c) (b := false) (g := []) e₁) (elide_mid (F := F) (T := T) b _))
    generalize leaveNested e₁ _ = e₂ at w2 x2 ⊢
    generalize (elide F T b _).1 = b' at eb ⊢
    have hB : ∀ d, vis d → ¬ (writes a d ∨ writes b d) := fun d h h' =>
      h'.elim (fun h' => na d h' (hv d h)) fun h' => nb d h' (.inl (hv d h))
    have hr : (if truth T s c = true then exec F T n a' s else exec F T n b' s) =
        (if truth T s c = true then exec F T n a s else exec F T n b s) := by
      split
      · rename_i h; exact ea ((hi.learn hk.1 h).log (g := []))
      · rename_i h; exact eb ((i1.learn hk.1 (by simpa using h)).log (g := []))
    have hf : Fr F (fun l => touches a l ∨ touches b l) (fun l => writes a l ∨ writes b l) s
        (if truth T s c = true then exec F T n a s else exec F T n b s).2 := by
      split
      · exact (exec_fr n a s).mono (fun _ => .inl) fun _ => .inl
      · exact (exec_fr n b s).mono (fun _ => .inr) fun _ => .inr
    have la : ∀ o s', (if truth T s c = true then exec F T n a' s else exec F T n b' s) = (o, s') → o = .norm →
        leaves a' = true → truth T s c = false := by
      intro o s' h1 h2 h3
      cases h : truth T s c
      · rfl
      · rw [h] at h1; simp only [ite_true, Bool.false_eq_true, ite_false] at h1; exact absurd (by rw [h1]; exact h2) (leaves_ends (F := F) (T := T) n a' h3 s)
    have lb : ∀ o s', (if truth T s c = true then exec F T n a' s else exec F T n b' s) = (o, s') → o = .norm →
        leaves b' = true → truth T s c = true := by
      intro o s' h1 h2 h3
      cases h : truth T s c
      · rw [h] at h1; simp only [ite_true, Bool.false_eq_true, ite_false] at h1; exact absurd (by rw [h1]; exact h2) (leaves_ends (F := F) (T := T) n b' h3 s)
      · rfl
    rw [← hr] at hf ⊢
    refine andThen_eq fun ho => ?_
    generalize (if truth T s c = true then exec F T n a' s else exec F T n b' s) = r at hf ho la lb ⊢
    obtain ⟨o, s'⟩ := r
    obtain ⟨ρ₂, i2⟩ := x2.inv hw hi hf hB
    have ht : truth T s' c = truth T s c := truth_fr hf hk.1 hB
    refine ihk _ _ _ _ _ hk.2.2.2 ((w2.learnIf _).learnIf _) (fun d h => .inl (.inl (hv d h)))
      ((i2.learnIf hk.1 fun h => ?_).learnIf hk.1 fun h => ?_)
    · rw [ht]; exact la o s' rfl ho (by simp at h; exact h.1)
    · rw [ht]; exact lb o s' rfl ho (by simp at h; exact h.1)
  | within l a b k iha ihb ihk =>
    intro W vis e s ρ hk hw hv hi
    have ea := iha _ _ { e with log := [] } s ρ hk.1 (hw.log (g := [])) hv (hi.log (g := []))
    have w1 := leaveNested_wf hw (elide_wf (F := F) a _ _ hk.1 (hw.log (g := [])) (e := { e with log := [] })) (elide_log_next a _)
    have x1 := leaveNested_ext (alike_log (g := []) e) (elide_mid (F := F) (T := T) a _)
    simp only [elide, exec]
    generalize leaveNested e _ = e₁ at w1 x1 ⊢
    generalize (elide F T a _).1 = a' at ea ⊢
    have na := writes_new a _ _ hk.1
    have nb := writes_new b _ _ hk.2.1
    have w2 := leaveNested_wf w1 (elide_wf (F := F) b _ _ hk.2.1 (w1.log (g := [])) (e := { e₁ with log := [] })) (elide_log_next b _)
    have x2 := x1.trans (leaveNested_ext (alike_log (g := []) e₁) (elide_mid (F := F) (T := T) b _))
    have eb : ∀ s ρ₁, Inv F T vis e₁ s ρ₁ → _ := fun s ρ₁ i1 =>
      ihb _ _ { e₁ with log := [] } s ρ₁ hk.2.1 (w1.log (g := [])) (fun d h => .inl (hv d h)) (i1.log (g := []))
    generalize leaveNested e₁ _ = e₂ at w2 x2 ⊢
    generalize (elide F T b _).1 = b' at eb ⊢
    have hr : andThen (exec F T n a' s) (exec F T n b') = andThen (exec F T n a s) (exec F T n b) := by
      rw [ea]
      refine andThen_eq fun _ => ?_
      obtain ⟨ρ₁, i1⟩ := x1.inv hw hi (exec_fr n a s) fun d h h' => na d h' (hv d h)
      exact eb _ _ i1
    rw [hr]
    refine andThen_eq fun _ => ?_
    obtain ⟨ρ₂, i2⟩ := x2.inv hw hi (catchBr_fr (andThen_fr ((exec_fr n a s).mono (fun _ => .inl) fun _ => .inl)
      fun s' => (exec_fr n b s').mono (fun _ => .inr) fun _ => .inr)) fun d h h' =>
      h'.elim (fun h' => na d h' (hv d h)) fun h' => nb d h' (.inl (hv d h))
    exact ihk _ _ _ _ _ hk.2.2 w2 (fun d h => .inl (.inl (hv d h))) i2
  | block l a k iha ihk =>
    intro W vis e s ρ hk hw hv hi
    have ea := iha _ _ { e with log := [] } s ρ hk.1 (hw.log (g := [])) hv (hi.log (g := []))
    have w1 := leaveNested_wf hw (elide_wf (F := F) a _ _ hk.1 (hw.log (g := [])) (e := { e with log := [] })) (elide_log_next a _)
    have x1 := leaveNested_ext (alike_log (g := []) e) (elide_mid (F := F) (T := T) a _)
    simp only [elide, exec]
    rw [ea]
    refine andThen_eq fun _ => ?_
    obtain ⟨ρ₁, i1⟩ := x1.inv hw hi (catchBr_fr (exec_fr n a s)) fun d h h' => writes_new a _ _ hk.1 d h' (hv d h)
    exact ihk _ _ _ _ _ hk.2 w1 (fun d h => .inl (hv d h)) i1
  | defer w a k iha ihk =>
    intro W vis e s ρ hk hw hv hi
    have h := noteAll_spec (F := F) (T := T) a e
    obtain ⟨ρ₁, i1⟩ := h.2.2.inv hw hi Fr.refl fun _ _ => id
    simp only [elide, exec]
    rw [ihk _ _ _ _ _ hk.2 ((h.1 W hw).mono fun _ h => .inl h) (fun d h => .inl (hv d h)) i1]
  | loop a k iha ihk =>
    intro W vis e s ρ hk hw hv hi
    have h0 := noteAll_spec (F := F) (T := T) a { e with log := [] }
    have w0 := h0.1 W (hw.log (g := []))
    have w1 := leaveNested_wf w0 (elide_wf (F := F) a _ _ hk.1 (w0.log (g := [])) (e := { noteAll F a { e with log := [] } with log := [] })) (elide_log_next a _)
    have w2 := leaveNested_wf hw w1 (Nat.le_trans h0.2.2.next
      (leaveNested_ext (alike_log (g := []) _) (elide_mid (F := F) (T := T) a { noteAll F a { e with log := [] } with log := [] })).next)
    have x2 := loop_ext (elide_mid (F := F) (T := T) a) e
    have na := writes_new a _ _ hk.1
    have x0 : Ext F (touches a) (writes a) { e with log := [] } (noteAll F a { e with log := [] }) :=
      h0.2.2.mono (fun _ _ h => h) (fun _ h => h.elim)
    simp only [elide, exec]
    rw [loopN_eq (Fr F (touches a) (writes a) s) (fun s' h => h.trans (exec_fr n a s')) (fun s' h => ?_) n s Fr.refl]
    · refine andThen_eq fun _ => ?_
      obtain ⟨ρ₁, i1⟩ := x2.inv hw hi (loopN_fr (exec_fr n a) n s) fun d h h' => na d h' (hv d h)
      exact ihk _ _ _ _ _ hk.2 w2 (fun d h => .inl (hv d h)) i1
    · obtain ⟨ρ₁, i1⟩ := x0.inv (hw.log (g := [])) (hi.log (g := [])) h fun d h h' => na d h' (hv d h)
      exact iha _ _ _ _ _ hk.1 (w0.log (g := [])) hv (i1.log (g := []))

/-- **Removing bounds checks changes nothing.** A well-formed body without the checks that the
analysis removes does the same as with them, from any state: it ends the same way, a trap or a
value, and leaves the same state behind. -/
theorem elide_same (c : Code World) (hc : Ok T (fun _ => False) (fun _ => False) c) (n : Nat) (s : St World) :
    exec F T n (elide F T c start).1 s = exec F T n c s := by
  refine elide_exec n c _ _ start s (fun l _ => s.loc l) hc ?_ (fun _ h => h) ?_
  · exact ⟨fun _ => Nat.zero_lt_one, fun _ => trivial, fun _ => trivial, by simp [start], by simp [start],
      by simp [start], fun _ _ => ⟨rfl, rfl⟩⟩
  · exact ⟨fun _ _ => rfl, fun _ _ => trivial, fun _ h => h.elim, fun _ h => h.elim, by simp [start]⟩

/-- info: 'GammaCore.Checks.elide_same' depends on axioms: [propext, Classical.choice, Quot.sound] -/
#guard_msgs in #print axioms elide_same

end
end GammaCore.Checks
