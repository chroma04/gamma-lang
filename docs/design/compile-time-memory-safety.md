# Compile-time memory safety: a plan

**Status: accepted; phases 1 and 2 implemented, phase 3 for `stale-element-pointer`.** The questions of section 9 are settled
as recommended there. The rule of section 6.1 and the analysis of section 6.2 are §15.6 of
`gamma-spec.md`, and the contracts and regions of sections 6.3 and 6.4 are §15.7; the spec
is normative where the two differ. Sections 1 to 7 are the proposal as it was made; section 8
records what was built and what still waits.

## 1. Summary

Gamma should reject at compile time the memory errors that are **certain**: a program that
reads a pointer whose object is certainly gone. It should flag the merely *possible* errors
through `gamma lint`, and leave complete checking to Safe builds. Three tiers, each with
its own cost:

| Tier | What it finds | How | Cost | Modes |
| --- | --- | --- | --- | --- |
| **Compile errors** | *manifest* errors: a dead pointer is read on every path that reaches the read | a flow analysis defined in the spec, local to one function body plus the signatures it calls | compile time only | all |
| **Lint** (`gamma lint`, on request) | *latent* errors: a pointer that may be dead, an address a callee may keep | the same engine in "may" mode, plus summaries inferred across functions and heuristics | compile time only | all |
| **Safe builds** | every invalid access | [capability checks](safe-builds.md) at run time (§18.7) | run time | Safe |

The proposal has three parts:

1. **One language rule, *dead values*** (a breaking change). When an object's lifetime
   ends, every pointer into it becomes *dead*. A dead value may be overwritten, or asked
   for the integers it holds (`len`, `addr()`), but not otherwise used. C11 has the same
   rule (6.2.4p2: such a pointer's value is indeterminate). Gamma, unlike C, rejects a use
   that is certain.
2. **A spec-defined analysis**, structured like Java's definite assignment (JLS ch. 16) and
   like Gamma's own continuation check (§14.2). It tracks which pointer values in locals
   are derived from which storage, and kills them when that storage ends: at the end of a
   scope, at `free`/`destroy`, in deferred statements at an exit, and at the end of a
   `with … on`. It is an under-approximation: it reports an error only when every path is
   wrong, and treats whatever it cannot see as alive.
3. **Two contract attributes for library signatures** (optional everywhere):
   `#tied(p)` says the result points into `p`'s memory, and `#invalidates(p)` says the call may
   free or move the memory `p` owns. They extend the analysis across calls without
   inferring anything from bodies. In practice only the core and the standard library carry
   them, about 60 functions. Lint suggests them for user code, and a fix-it adds them.

With no annotations in user code (the library's suffice), this turns bugs a–h of section 2
into compile errors, with no false positives by construction, at no run-time cost, and
without an ownership system.

## 2. What Gamma caught before this work

Nine small programs, each with a memory error that is certain on every run:

| # | Program | Compile error | `gamma lint` | Debug run |
| --- | --- | --- | --- | --- |
| a | `p := &x; return p` | — | — | silent |
| b | `t := make…; defer free(t); return t` | — | — | prints garbage |
| c | `free(t); print(t[0])` | — | — | prints garbage |
| d | `free(t); free(t)` | — | — | **trap** (double free) |
| e | `s := l.items; l.deinit(); s[0]` | — | `stale-element-pointer` | prints garbage |
| f | `p := &l[0]; l.push(2); p^` | — | `stale-element-pointer` | silent (no move) |
| g | arena block used after `a.deinit()` | — | — | prints poison |
| h | `{ x := 5; p = &x }` then `p!^` | — | — | silent |
| i | `return first(buf[..])` (result points into `buf`) | — | — | silent |

Only the direct forms were compile errors then: `return &x`, `return buf[..]`, and an
address of a local stored into a local of an outer scope (§15.1; `compiler/check/escape.gm`
and `dangling.gm`). Those rules are syntactic. They look at the expression returned or
stored, so one copy through a local (a, h) hides the address. Debug builds poison freed
memory, but poison is only data: b, c, e and g printed freed memory and went on. With
this design, a–h are compile errors in every mode. `i` is one too once `first` is
declared `#tied(s)`; without that, the lint of phase 3 (section 8) reports it.

## 3. Constraints: the spirit of Gamma

The design must respect these, and they rule out most of the literature's mainstream:

- **P1: no ownership.** Values own nothing and copy bitwise. Move semantics,
  destructors and `#no_copy` are already rejected ([Values and memory](values-and-memory.md#rejected-alternatives)), and so is any scheme that needs
  "the owner" of a value as a type-level fact.
- **P2: cost is visible.** No hidden run-time checks outside §18.2. Compile-time checks
  are free in this sense.
- **P5 and §23.2: every compile error is decided locally,** from the declaration and the
  signatures it uses, "without whole-program analysis, heuristics or a limit an
  implementation picks", and "every program it rejects has a form the rules accept". An
  implementation adds no errors of its own and makes none optional. So:
  - legality cannot depend on facts inferred from *other* functions' bodies (that is lint's
    job);
  - the analysis must be written in the spec, precisely enough that every implementation
    rejects the same programs. Java's definite assignment is the model: a fixed dataflow,
    not "whatever the compiler can prove";
  - legality cannot differ between build modes. Safe builds therefore cannot add static
    errors (see section 9, question 4).
- **The thesis (§1): everything a function depends on is in its signature.** A
  result that points into an argument *depends* on it. Saying so in the signature
  (`#tied`) is the thesis applied to lifetimes, not a foreign concept.
- **The brief for this work:** permissive (reject only what is provably unsafe) and
  annotation-minimal (give up checking power rather than demand annotations).

## 4. Literature, and what each teaches

| Work | Idea | Lesson for Gamma |
| --- | --- | --- |
| **Rust** borrow checker; NLL; **Polonius** (origins as sets of loans) | Lifetimes in types; every reference must be proved valid | Sound, but rejects correct programs and needs annotations: the opposite of the brief, and Gamma rejects it. Polonius's *loans flowing through origins* is still the right internal model for a dataflow. |
| **Cyclone** (Grossman et al., PLDI 2002): region-based memory for C | Region-annotated pointer types, intraprocedural inference, defaults for signatures | Defaults make annotations rare, but region *types* are a second type system. Gamma's `with allocator` is already a lexical region: it can be used without region types (section 6.4). |
| **Tofte–Talpin** region inference (ML Kit) | Whole-program inference of regions | Whole-program inference conflicts with P5. |
| **Second-class values** (Osvald et al., OOPSLA 2016); **Hylo/Val** mutable value semantics; **Swift** non-escaping closures (SE-0103), `~Escapable` + lifetime dependence (SE-0446, `@lifetime`) | References that can be passed down but not stored | Gamma already does this for `fn(…)` values (§11.6). Making `^T` parameters second-class by default would forbid storing pointers in structs, which is C's bread and butter. Rejected for pointers (section 5, E), but Swift's lifetime dependence (`@lifetime(borrow x)`) confirms that one result-to-parameter annotation covers views like `Span`. |
| **Clang `[[clang::lifetimebound]]`** (P0936), **Clang lifetime safety analysis** (2025–26: `-Wlifetime-safety-permissive`, `-Wlifetime-safety-strict`) | Intraprocedural, Polonius-inspired loan propagation over the CFG. Calls are optimistic (no effect without annotations). `lifetimebound`, `noescape` and `lifetime_capture_by` extend it. Use-after-invalidation (`push_back`) is experimental. | **The closest relative of this proposal.** Clang chose the same scope: intraprocedural, optimistic at unannotated calls, annotations at library boundaries, and a "permissive" high-confidence tier separate from a "strict" one. Clang's output is warnings, because C++ cannot change its rules. Gamma can make the permissive tier a rule of the language. |
| **C++ Lifetime profile** (Sutter P1179, P3081); "Safe C++" (Baxter P3390) | Local analysis with defaults derived from type categories (Owner/Pointer) | The committee preferred permissive profiles to a borrow checker. Profiles missed C++26 and are aimed at C++29 (P3970 asks for experience first), and critics (P3586) objected to banning `delete`/`free`. Lesson: keep the rule narrow and keep `free` legal. |
| **D's `scope` / `return scope`** (DIP1000) | Escape attributes on parameters, inferred for templates | Cautionary. Inference that changes what a signature means (a parameter inferred `scope` today and `return scope` tomorrow) broke client code. Combinations like `return scope ref` became "attribute soup". So **never infer a contract for legality**, keep the vocabulary to two words, and make each a contract the author writes. |
| **Incorrectness logic** (O'Hearn, POPL 2020); **Pulse-X** (Le et al., OOPSLA 2022) | Under-approximate reasoning: "when it reports a bug, there is a bug". *Manifest* errors happen in every calling context; *latent* ones need a particular context. Pulse-X reports only manifest ones by default. | **This is exactly the brief, formalized.** Gamma's compile errors are manifest errors of one function; lint covers latent ones. An under-approximation has no false positives *relative to the rules it states*. |
| **Typestate** (Strom & Yemini 1986); **Vault** (DeLine & Fähndrich, PLDI 2001); flow-sensitive type qualifiers (Foster et al., PLDI 2002) | A value's state (live/dead) changes along control flow | "Dead" is a typestate of pointer values, tracked only for locals, so no type annotations are needed. |
| **Clang Static Analyzer** `ownership_takes`/`ownership_returns`; **GCC `-fanalyzer`** (`-Wanalyzer-use-after-free`, `-Wanalyzer-double-free`) | Path-sensitive checkers for `malloc`/`free` with attribute contracts | Proof that `free`-like contracts on a handful of library functions cover most real use-after-free bugs. |
| **Checked C** (Elliott et al., 2018); `-fbounds-safety` (`__counted_by`) | Bounds safety via annotated pointer types | Gamma has slices and checked indexing already; bounds are not the gap. |
| **Fil-C**, CHERI, Vale's generational references, MTE | Run-time or hardware-enforced memory safety | The model of Gamma's Safe tier. Static analysis complements it and does not replace it. |
| JLS ch. 16 (definite assignment) | A flow analysis written into a language spec, identical across compilers | The template for writing §15.6 so that P5 and §23.2 hold. |

## 5. Approaches considered

| | Approach | Verdict |
| --- | --- | --- |
| A | Borrow checking / lifetime types (Rust, Safe C++, SPARK pointers) | **Rejected.** Ownership, annotation-heavy, rejects correct programs. |
| B | Region types (Cyclone) | **Rejected** as types. The useful kernel (lexical regions) is kept in section 6.4 through `with`. |
| C | Whole-program escape/lifetime inference, results as errors | **Rejected for errors** (P5, §23.2). **Kept for lint**, which may read every body. |
| D | Mode-dependent static errors ("Safe mode rejects possible errors") | **Rejected.** §23.2 forbids optional errors, and Safe builds already check completely at run time. Projects that want strictness run `gamma lint` in CI. |
| E | Second-class pointers by default (`^T` params cannot be stored; opt-in to escape) | **Rejected.** Too large a break for C-shaped code (pointers in structs, intrusive lists, allocators), and annotations on every storing API. |
| F | Spec-defined must-analysis over locals + dead-value rule + two signature contracts + lexical allocation regions | **Chosen.** Under-approximate (manifest errors only), local (P5), zero annotations in user code, no run-time cost, no ownership. |

## 6. The proposal

### 6.1 The rule: dead values

New text for §15.1 (with a definition in §1.3):

> When an object's lifetime ends (§15.1 table), every pointer, slice or many-pointer into
> it is **dead**, including values held in other variables and inside aggregates. A dead
> value may be overwritten, and its `len` and `addr()` (integers) may be read. Any other
> use is an error: dereferencing, indexing, slicing, passing, returning, storing, copying,
> comparing it with `is`, or freeing it again. Where section 15.6 shows that a use is of a value
> that is dead on every path reaching it, the use is a compile error. Otherwise it is
> undefined behavior if it accesses memory (§18.4, case 1), and in Safe builds it traps.

Why read-based rather than access-based: passing a dead pointer to a function is
then an error without knowing what the callee does, which keeps the analysis local. Why
`len` and `addr()` stay readable: they are integers, and allocator bookkeeping and
statistics legitimately read them after a `free`. The rule rejects nothing that has
meaning: every rejected program has the accepted form "use it before the kill, or not at
all", as §23.2 rule 3 requires.

### 6.2 The analysis (a sketch of §15.6)

It runs on each function body after type checking, once per generic template (P5), in
evaluation order, with loops iterated to a fixed point. It is a **must** analysis, whose
joins take the intersection:

**Anchors.** Each pointer-bearing local and each component of an aggregate local (by field
path) carries a set of *anchors*, the storage it is certainly derived from:

- `Local(x)`: the storage of local `x`, from `&x`, `&x.f`, `&x[i]`, `x[..]` (array `x`), and
  temporaries held to the end of a block (§15.1).
- `Token(t)`: a pointer value that came from outside this function's locals, given a fresh
  name `t`: a call result, a parameter, a value loaded through a pointer. Each
  evaluation of the producing expression makes a new value: a loop iteration's
  allocation is not the previous one's.
- `Owned(r.path)`: the memory reached through the pointer stored at `path` in root `r` (a
  local or a token). Reading `l.items` gives `Owned(l.items)`, and `lp.items` through
  `lp: ^List` gives `Owned(t_lp.items)`.

Derivation keeps anchors: copying, slicing, indexing to an address (`&s[i]`), field
addresses, `cast`, wrapping in optionals, results, tuples and structs (per component), and
unwrapping (`x!`, patterns). A value loaded *through* a pointer has no anchors beyond its
own token: memory that is not in a local is not followed. Only values whose type certainly
holds a pointer get anchors. In a generic body, a value of type `T` gets none, so a
template's verdict holds for every instance.

**Kills.** At these points, every value holding a killed anchor becomes dead on this path:

| Event | Kills |
| --- | --- |
| end of `x`'s scope (block, arm, loop iteration, condition; temporaries at their end; a `with … on` body's locals when it completes) | `Local(x)` |
| `free(s)`, `free_aligned(s, a)`, `destroy(p)` | the anchors of the argument (an argument anchored at `Local(x)` is itself an error: freeing a local's storage is certainly wrong) |
| a call of a function declared `#invalidates(p)` (section 6.3) | `Owned(r.*)` for each root `r` of the argument for `p` |
| `return`, `try`, `break`, `continue` and falling off a block | the deferred statements that run on that path, then the scope ends, **before the exit's value is delivered** |

The last row is what makes `defer free(t); return t` and `return p` (with `p := &x`)
errors. It replaces the special cases of §15.1 ("returning an address of `x`, by itself or
held in another value") with one rule: **the value a function, block or loop delivers
must not be dead when it is delivered.**

**Reads.** Using a variable or component that is dead on every path is a compile error at the
use (section 6.1 lists what counts as a use). A deferred statement reads its variables when it
runs, so `free(t)` followed by `defer free(t)` is reported at the scope's end, as a double
free.

**What resets facts** (so that nothing is reported that a hidden write could have fixed):

- assigning a variable or component replaces its anchors and makes it live;
- a call that receives a mutable pointer to a local (`&b`, or a receiver `b.f()` for a `^S`
  parameter) resets `b`'s tracked components: the callee may have rewritten them (this is
  why `l.deinit(); l.push(1)` is fine, while a copy `s := l.items` taken earlier dies);
- a local whose address is stored outside the tracked locals, or that a function or handler
  literal captures, is not tracked from then on.

**Stores.** The existing §15.1 store rule (an address of `x` stored into a place that
outlives `x`: a local of an enclosing scope, an upvar, a `#global`) stays and is
evaluated on anchors, so it sees through copies too (case h).

The spec states this as a table of constructs and their effect on anchors, as JLS ch. 16
does. It has no limits, no heuristics and no value reasoning, so every implementation
rejects the same programs (§23.2). It is linear in practice: anchors per variable are few,
and joins only shrink the sets.

### 6.3 Contracts: `#tied(p)` and `#invalidates(p)`

Two function attributes (§20.2) name a parameter:

- **`#tied(p)`**: the result points into the memory of the argument for `p`: the object it
  points to and what that object owns. At a call, the result gets the argument's anchors
  plus `Owned(r.*)` of its roots, so it dies when they do.
  `get_ptr(m, k) -> ?^V` on `HashMap` → `#tied(m)`; `str.trim(s) -> string` →
  `#tied(s)`; `Arena.allocator`, `trapping` likewise.
- **`#invalidates(p)`**: the call may free or move the memory that the argument for `p`
  owns (memory reached through the pointers stored in its target). Pointers derived from
  that memory before the call die. The target itself stays valid.
  `deinit`, `push`, `extend`, `insert`, `reserve`, `put`, `into_slice` on the core
  containers, `Arena.deinit`/`reset`.

Properties:

- **Contracts, not inferences.** The author writes them, and they mean the same thing
  whatever the body does today, which avoids DIP1000's silent changes of meaning. They are
  part of the signature, so callers' legality depends only on signatures (P5).
- **Optional.** Without them a call kills nothing and ties nothing (the optimistic
  default, as in Clang). User code needs none. Adding one can only reject more programs,
  and only programs that break the contract the author declared.
- **The breaking consequence is deliberate.** With `push` declared `#invalidates(l)`,
  `p := &l[0]; l.push(x); p^` is an error even when capacity happened to suffice. This
  is C++'s iterator-invalidation rule made checkable: the program relied on something
  `push` never promised. The accepted form takes the pointer again after `push`, or keeps
  the index. `clear` keeps the storage and is not `#invalidates`.
- **Not verified against the body** (it is a promise to callers, like `#deprecated`).
  The `missing-tied` and `missing-invalidates` lint rules infer them from bodies and
  suggest them, with a fix-it (`gamma fix`). That is how user libraries get them, at no
  cost, and only on request.
- Calls through `^fn` values and second-class `fn` values carry no contract (optimistic).

The spelling is attributes (section 9, question 3). The alternative was signature syntax
next to `needs` (`-> []const T from l`); attributes keep the grammar and the type system
untouched.

### 6.4 Allocation under `with`: regions without region types

§15.2 already says that "memory that dies inside the `with` that supplied the allocator
comes from `Alloc.current()`". The analysis uses that lexical fact: a block returned by a
core allocation function (`new`, `make`, `make_fill`, `make_aligned`, `dupe`) evaluated
directly inside `with E` in the same function gets, besides its token, the `Owned`
anchors of `E`'s value. With `Arena.allocator` declared `#tied(a)` and `Arena.deinit`
declared `#invalidates(a)`:

```gamma
a := arena.new()
s: []u8 = empty_slice(u8)
with a.allocator() { s = make_fill(4, u8(1)) }
a.deinit()
print("{}\n", s[0])     // error: `s` was allocated from `a`, whose memory `a.deinit()` released
```

Library functions that allocate under the same `with` (`fs.read_all`) give results with
no such anchor: whether they used the current allocator is not in their signature. Lint
follows them. This is Cyclone's lexical region discipline without region types,
and it is why the pain point "arena lifetimes" (filed as by design) gets a
partial answer without an ownership system.

### 6.5 What it does not do, and where that goes

| Not a compile error | Why | Where |
| --- | --- | --- |
| A dangling address *stored through a pointer* or kept by a callee (`ptrs.push(&x)` in a loop) | Kept "may" happen; the store target's lifetime is unknown | lint `dangling-address` (now on the shared engine); maybe `#keeps(x in p)` later (section 8, phase 4) |
| Use after free across functions without contracts | Needs inferred summaries | lint, which may read every body |
| Pointers in heap data structures (graphs, intrusive lists) | Not tracked through memory, by design | Safe builds |
| Data races | Needs a type-level `Send`-like rule (rejected) | Safe builds (§18.7, case 7), future lint |
| Wrong-allocator `free` | Provable only in narrow lexical cases | candidate, phase 4 |
| Bounds | Checked at run time already. The certain case, a constant index or constant slice bound past the end of a fixed-length array (`a[5]` on `[4]i32`), is now a compile error | done: a constant-expression rule (§7.9), not an analysis |

Facts that lint gets from the effect system for free, which make "may" findings precise:
a function without `Sys` cannot store into a `#global` (§12.10). One whose result type and
other parameters cannot hold a pointer of the argument's type, and which performs no
effects that take one, **cannot keep the argument at all**. That is a certain no-escape
derived from the signature alone. It should remove many of `dangling-address`'s false
positives at calls; phase 3 measures how many.

### 6.6 Diagnostics (chapter 23)

Each error is located at the use, with labels at the kill and at the derivation, and says
what to do where the rule leaves one way:

```text
error: `t` is returned, but the deferred `free(t)` frees it first
  --> b.gm:4:12
 4 |     return t
   |            ^
  note: deferred here (b.gm:3:5); a deferred statement runs before the caller receives the value (§8.8; §15.6)

error: `s` points into the items of `l`, which `l.push(2)` may have moved
  --> f.gm:7:19
  note: `push` is declared `#invalidates(l)` (§15.6); take the pointer again after the call, or keep the index
```

## 7. Breaking changes

1. **Dead values (section 6.1).** Programs that read a certainly-dead pointer stop compiling.
   Every such program had undefined behavior or depended on a pointer to dead
   storage. Expected corpus impact: near zero (to be measured, section 8).
2. **Contracts on core and std.** Code that keeps a pointer into a `List` or `HashMap`
   across `push`/`put`, or into an arena across `deinit`/`reset`, stops compiling where
   the analysis proves it. Today's `stale-element-pointer` lint already flags the
   pattern as a warning.
3. **§15.1 rewritten** around delivery of dead values. Programs the current rules reject
   stay rejected; programs with one more copy in between become rejected.

## 8. Implementation plan

Each phase is one PR that leaves `main` green: spec, conformance tests, guide, CHANGELOG
and `docs/architecture.md` in the same change.

**Phase 0: agree on the design** (this document). Done: section 9 records the answers.

**Phase 1: dead values with built-in kills.** Done.
- `compiler/check/dead.gm`: the analysis on TIR, structured like `check/cont_check.gm`
  (evaluation order, fixed point for loops, defers on exit paths). `check/escape.gm` and
  `check/dangling.gm` stay as they are for now: the new check leaves to them the direct
  addresses they already reject (`return &x`, `p = &x` into an outer local), so that
  each mistake gets one error. Merging the three into one engine, with the lint using it
  in may-mode, is phase 3.
- Kills: scope ends, `free`/`free_aligned`/`destroy` (core functions known by identity),
  defers at exits. A body that frees nothing and keeps no local's address beyond the call
  it is given to cannot kill anything a local holds, so it is skipped; with that, the
  check costs about 3% of `gamma check compiler`'s instructions. Kills at the completion of `with … on` move to phase 4 with the other
  fiber-stack cases.
- Spec: §1.3, §15.1 rewrite, a new section 15.6, §18.4 case 1 cross-reference, design-rationale entries (entries
  for A, D, E above). Guide: 09-memory, 13-safety, for-rust/for-c pages.
- Tests: `tests/conformance/check/` cases a–d and h from section 2, each with its accepted form
  (reassign after free, use before free, `l.deinit(); l.push(x)`), loops, `match`, `else`,
  `errdefer`, generic bodies (no verdict on `T` values), captured locals (not tracked).
- **Evaluation gate:** zero new errors on the ~197,000 lines of Gamma in the repository
  (compiler, lib, examples, tests) other than real bugs, each fixed in the same PR, and
  `gamma check compiler` time within +3%. Any hit on correct code is a bug in the rule, not
  a case to tune, since an under-approximation must have none.

**Phase 2: contracts and regions.** Done.
- As built, `Owned` anchors carry a field path from an exact root (a local, or the object
  a pointer points to as a whole), so pushing to `t.a` leaves pointers into `t.b` alone;
  assigning to a place, or passing a mutable pointer to a call without a contract for it,
  forgets (does not kill) what is owned below it. A `#tied` result points into owned
  memory, and into the argument's own target only when that holds no pointer (a slice of
  bytes), so `b := builder(); …; return b.str()` stays legal.
- Mutation run (`defer` turned into an immediate call, 186 mutants in examples/): 27 of
  the 29 `free` mutants are compile errors (the other two are in `test` blocks, which
  `gamma check` does not analyse); the 157 `deinit` mutants reuse the container itself,
  which is legal (`deinit` leaves it empty), so they are equivalent mutants.
- Cost: the pass is 7.9% of `gamma check compiler`'s instructions (3.1% in phase 1); it
  now follows 1,057 of 5,050 bodies instead of 317, since a body that calls an
  `#invalidates` function and sets a pointer local must be followed.
- Parse and record `#tied(p)`/`#invalidates(p)` (parse, sema signatures, `gamma doc` and
  LSP hover show them, `fmt`).
- Annotate core (`List`, `HashMap`, allocation) and std (arena, str views, containers):
  about 60 functions, found by the lint below and reviewed by hand.
- Allocation regions under `with` (section 6.4).
- Lint `missing-tied`, `missing-invalidates` with fix-its. As built, they come from the
  summaries of phase 3 and are allowed by default; on the compiler they suggest 185 and
  25 contracts, mostly methods that push to tables their receiver holds, and functions
  that may return their argument (`join(a, b)` returning `b`).
- Tests: cases e, f, g, i, plus false-positive guards (`clear`, `get` by value,
  `into_slice` result used after).
- **Evaluation gate:** the corpus again. Then a mutation run: move every `defer free`/
  `deinit` in examples/ before a later use, and count how many mutants each tier catches
  (compile error / lint / Debug run). The numbers go in the decision record.

**Phase 3: one engine for lint.** Done for `stale-element-pointer`: `check/dead_lint.gm`
runs the walk of `dead.gm` in may-mode (union joins, only calls kill) with summaries
inferred per function by field path, found callee first, and `lint/stale.gm` is deleted.
Before and after on the corpus: the old rule's eight cases are found (one of them, a
read of `s.len`, no longer, since §15.6 allows it), and its one other finding, a slice of
a list's items kept across an assignment of a new list, was a false positive and is gone.
`gamma lint compiler` takes 1.1 s instead of 0.86 s. Left: `dangling-address` stays on
`check/dangling.gm`, whose rule is about storing an address where it outlives the local,
which the engine does not model (it follows locals, not stores into memory); merging the
certain parts of `check/escape.gm` and `check/dangling.gm` would move code without
changing what is rejected. Original plan: re-base `dangling-address` and `stale-element-pointer`
on the engine in may-mode (union joins, summaries inferred across functions, the
effect-derived no-escape fact of section 6.5). Delete the heuristics in `lint/stale.gm` that it
subsumes, and compare findings before and after on the corpus.

**Phase 4 (only with evidence).** `#keeps(x in p)` for APIs that retain arguments (the
store rule across calls), wrong-allocator `free` in the provable lexical case, and fiber
stack pointers kept past `with … on` through continuations. Independent of the rest and
small, and done: a constant index or slice bound past a fixed-length array's end, or
reversed constant slice bounds, is a compile error (§7.9; `check_const_index` and
`check_const_slice` in `compiler/check/index.gm`, run by `finalize` once types settle).
The other three wait for code that needs them, for these reasons:
- `#keeps` adds an attribute that every retaining API would have to carry before it
  rejects anything, while the `dangling-address` lint already reports `ptrs.push(&x)`
  without annotations.
- A wrong-allocator `free` is provable only where both allocators are known to differ
  (an arena made in the function against the allocator outside its `with`), and Debug
  builds already trap on every mismatch, naming both call sites (§15.2).
- A fiber-stack pointer kept through a continuation must be followed from a `perform`'s
  arguments into the clause's parameters and out to where the clause stores them, across
  the handler; Debug and Safe builds catch the use.

Merging `check/escape.gm` into `check/dangling.gm` (or both into the dead-value engine) is
not planned either: together with `dead.gm` they already give each mistake exactly one
error (returning `&x` through `if` or `match` included), so the merge would move code
without changing what is rejected.

## 9. Questions, and how they were settled

Each was settled as recommended.

1. **Read-based dead values, with `len` and `addr()` exempt** (recommended), or
   access-based (only dereference, index and slice are uses: more permissive, but then
   passing a freed pointer to a function is never a compile error)?
2. **Contracts on growth** (`push` and the like `#invalidates`), making a pointer kept
   across `push` a compile error even when capacity sufficed (recommended), or
   contracts only on `deinit`/`free`-like functions?
3. **Spelling**: `#tied(p)` / `#invalidates(p)` as attributes (recommended), or a clause in
   the signature (`-> []T from l`, `invalidates l`)?
4. **Safe builds stay a run-time mode** (recommended). §23.2 forbids mode-dependent
   errors, and Safe builds already check completely. A project that wants the "may" findings
   as errors sets those rules to `deny` in the `[lint]` table of `gamma.toml`, or runs
   `gamma lint --deny=dangling-address,stale-element-pointer` in CI.

## 10. Testing the promise

The rules promise two things: every implementation rejects the same programs (§23.2),
and what they reject is wrong on every path that reaches it. `tools/difftest` tests both
on random code (`docs/contributing.md`, "Differential testing"). For each seed,
`tools/difftest/memory` generates one function over heap and arena slices, element
pointers and a list: allocations, copies, sub-slices, frees, `push`, `a.deinit()`, a call
given the list without a contract, reads and writes, under `if`, `for`,
`with a.allocator()` and `defer free(..)`. Two things are worked out for it:

- a **model** of sections 15.6 and 15.7, written from the spec's text and independent of
  `compiler/check/dead.gm`: the uses it must reject;
- a **simulation** of every run, over all values of the function's parameters (two
  conditions, a loop count of 0, 1 or 2): the uses of memory that has ended, where a
  pointer into a list ends at any `push`, as its contract says.

`gamma check` must report exactly the model's lines, and each reported line that runs
must use ended memory every time it runs. The same function, with every statement that
uses ended memory in some run left out, also goes into the generated program, where every
back end must run it alike.

Its first runs found two disagreements, both settled in the spec and the checker:

- **Freeing one arena block killed all of them.** `free` killed every anchor of its
  argument, including the arena's owned memory that every block allocated in its `with`
  has, so a block used after a *different* block of the same arena was freed was
  rejected (a false rejection, against the promise). §15.6 now keeps memory owned at an
  empty field path (an allocator's, or a `#tied` result's) out of what `free` kills.
- **Forgetting owned memory and dead locals.** §15.7 said that passing a list to a call
  without a contract makes every local holding its owned memory lose that anchor; the
  checker did it only for live locals, and so rejected more. A dead value stays dead
  whatever becomes of the memory, so the checker's reading is sound, and the spec now says
  "live".

After those, 10,000 seeds show no disagreement (about 2.5 errors per program, a mix of
use after `free`, double `free` and uses after `push` and `deinit`).

### The proof

`proofs/GammaCore/DeadValues.lean` proves the second promise for a transcription of the checker:
each use it reports is of a dead value in every run that reaches it. Stating what an anchor
means showed programs that the rules rejected and that were good, none of them in reach of the
generator above:

- **A clause leaves the body early.** After `with h { op(); free(p) }`, `p` is alive if `op`'s
  clause has a `break`. The rules said that `esc` exits are not seen, and still promised that
  what they reject is wrong on every path. Such an exit is a path now.
- **Replacing a part.** `r.buf = new` changes what `r` as a whole owns, not only what is owned at
  or below `r.buf`; so does storing into an array in `r`, or through `&r.inner`.
- **Memory further down.** A node that `#tied(list)` gave is no longer the list's after
  `prev.next = n.next`. An assignment through a pointer now takes the anchor of *owned* memory
  from every local, while a pointer *stored* at a place and an allocator's region keep theirs.
- **Freeing one block of several.** `free(l.head)` killed what `#tied(l.head)` had given, which may
  be another node.
- **Changes out of sight.** A local whose address is held in a struct, or that a nested function
  assigns, can be replaced at any call. It is not a root now.
- **Nested allocators, function values, pending values.** A block allocated in an inner `with`
  was taken to be the outer arena's; a call through a function value was taken to replace nothing;
  and so was one between the evaluation of a value and its use in the same expression.

One case remains, as a proviso in §15.7 and an assumption of the theorem: a replacement through a
second pointer to the same place, from another evaluation, or by a callee that reaches the place on its own. To give it up,
every store and call would have to forget what is known of every place, and the check would no
longer find a stale pointer after `l.push(x)` where `l` is a parameter.

## References

- R. E. Strom, S. Yemini. *Typestate: a programming language concept for enhancing software reliability.* IEEE TSE, 1986.
- M. Tofte, J.-P. Talpin. *Region-based memory management.* Information and Computation, 1997.
- D. Grossman, G. Morrisett, T. Jim, M. Hicks, Y. Wang, J. Cheney. *Region-based memory management in Cyclone.* PLDI 2002.
- R. DeLine, M. Fähndrich. *Enforcing high-level protocols in low-level software* (Vault). PLDI 2001.
- J. S. Foster, T. Terauchi, A. Aiken. *Flow-sensitive type qualifiers.* PLDI 2002.
- L. Osvald, G. Essertel, X. Wu, L. I. G. Alayón, T. Rompf. *Gentrification gone too far? Affordable 2nd-class values for fun and (co-)effect.* OOPSLA 2016.
- D. Racordon, D. Shabalin, D. Zheng, D. Abrahams, B. Saeta. *Implementation strategies for mutable value semantics.* JOT, 2022.
- P. W. O'Hearn. *Incorrectness logic.* POPL 2020.
- Q. L. Le, A. Raad, J. Villard, J. Berdine, D. Dreyer, P. W. O'Hearn. *Finding real bugs in big programs with incorrectness logic.* OOPSLA 2022.
- A. S. Elliott, A. Ruef, M. Hicks, D. Tarditi. *Checked C: making C safe by extension.* SecDev 2018.
- N. D. Matsakis et al. *Non-lexical lifetimes* (Rust RFC 2094), and the Polonius project.
- R. Smith, N. Josuttis. *Bind returned/initialized objects to the lifetime of parameters* (P0936), the basis of `[[clang::lifetimebound]]`.
- H. Sutter. *Lifetime safety: preventing common dangling* (P1179); *Core safety profiles* (P3081). C. Jabot, *The plethora of problems with profiles* (P3586).
- Clang documentation, *Lifetime Safety Analysis*: https://clang.llvm.org/docs/LifetimeSafety.html
- Swift Evolution SE-0103 (non-escaping closures by default), SE-0446 (nonescapable types), and the lifetime-dependence pitches.
- D Improvement Proposal 1000 (`scope` pointers), and the community's experience reports on `return scope` inference.
- J. Gosling et al. *The Java Language Specification*, chapter 16 (definite assignment).
- F. Pizlo. Fil-C. https://fil-c.org
