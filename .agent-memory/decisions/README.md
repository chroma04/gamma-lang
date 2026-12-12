# Decisions index (one topic per file; numbers are stable, gaps are deleted records)
Each records what was decided and why, with measurements. Decisions before 043 were made
on the retired Rust implementation and name src/*.rs files; gammac mirrors those modules.
Status words: CURRENT (holds today), PARTLY (read with the later one), HISTORY (context).

## Language design (spec rationale)
- 005 parser ambiguities (spec A.7) · 006 generics · 007 value params + sema-time eval
- 018 stdlib admission policy §22 (SUPERSEDED by 080) + s7 language changes · 021 s9 papercuts
- 080 std admission by closed domain list + starter programs (§22 rewrite); batches 1–10 (s90–s91): modules + every starter example
- 081 default results of `fn` operations (§12.1); `terminal()` on Out/Err/In, `@term_size`; std/term per stream
- 022 effect-set params · 027 effect-set params inferred from context; fiber channel
- 024 locals may not be named like types · 025 design review (thesis, P1–P5)
- 026 `needs A + B` effect syntax · 029 wishes admitted/rejected · 030 coherence review
- 037 errors policy (ch. 23), array spread · 038 HashMap to std, no relational constraints
- 039 complex + `#vec` math vectors · 040 `#soa` · 042 generic `#soa []T` + SoaList
- 041 stdlib batch 1 · 044 s39 pain-point changes · 045 dangling addresses are errors;
  no shadowing stays · 047 `?x` pattern (SUPERSEDED by 088: `x?`/`x!` patterns) · 049 temp arrays as slices; flush before blocking
- 054 pain-point sweep · 060 stale-element-pointer through struct pointers
- 071 struct-typed errors: no lifting, no variant shorthand (REJECTED)
- 061 spreads in tuple expressions
- 084 compile-time memory safety: dead values (§15.6, check/dead.gm), spec-defined must-analysis, `#tied`/`#invalidates` (ACCEPTED s98; phases 1-3 done (§15.7 contracts, may-mode lint); phase 4 evidence-gated; docs/design/compile-time-memory-safety.md)
- 085 lessons from Safe C (s100): difftest dead-value oracle (model + simulation; found and fixed arena-free false rejection, forget-on-dead wording), constant bounds §7.9, no std handle pool (evidence; guide idiom instead)
- 087 s103 pain-point sweep: each open pain point redesigned or rejected; `const N: usize` parameters (Breaking)
- 088 s104 syntax redesign (user-designed): `;` sequences/`,` lists, newlines whitespace, `enum` + untagged `union`, `or`/`and` on optionals/results, `x?`/`x!`, patterns `p?`/`p!`, anonymous structs, type functions, `resume(k, v)`, `@target` (DONE: spec #165, implementation s105-s112 = 089, 090; released in 0.6.0)
- 089 syntax move: s105 dual front end (per-file marker) and s106 translator, then the
  s111 switch (one syntax; marker, earlier grammar, `?.`, `gamma migrate` deleted); how
  the tree is built (`parse/seq.gm`), where the s109-s110 features live, what is open
- 090 s112 follow-ups (+ tree-sitter size: static `else`, nested `else if`): one bare-name pattern kind, `present-only-binding` lint removed,
  `#c_union` not user syntax, enum wording, fmt continuation rules, stray-operator error
- 082 s93 whole-language review: ranked proposals with counts (ACCEPTED in part; done in PRs #153, #154; item 9 and spec split not done by evidence; drops await the user)

## Compiler architecture
- 002 pipeline · 074 LLVM back end / LLVM JIT revisited with measurements: stay on C;
  cheap C-path wins; shared lowered IR is the structural option · 075 lowered IR (LIR)
  under TIR: design, phases; DONE s83 (both back ends from LIR; analyses left on TIR) · 043 self-hosting plan (HISTORY) · 046 compile-time
  evaluator (structured values) · 052 retiring Rust, C seed bootstrap · 066 fast bootstrap
  (seed = the build's units)
- C back end: 008 design · 009 FFI/#global/callconv · 010 fibers · 011 @stack_size ·
  012 handler specialization + local exits · 013 debug info (`-g`) · 014 cached runtime
  object · 015 toolchain from the environment, cross targets · 016 exits/big values ·
  017 Safe mode via Fil-C · 031 statement-run outlining (now LIR runs, 075) · 034 wasm32-wasi ·
  048 gammac C back end · 050 coverage · 065 incremental C units (stable names, cache)
- Interpreter: 051 gammac interpreter (PARTLY: memory model, fibers, threads still hold) ·
  056 lowered code + register machine (SUPERSEDED s81: code.gm/vm_compile/tree evaluator
  deleted, 075) · 064 Bc forms, in-loop calls, page memory
  (CURRENT; "Not done" list) · 067 interp perf round ("Open candidates")

## Tooling
- 023 packages, LSP, editors, release · 028 fix-its · 033 lint · 036 website + playground
  · 053 Gamma test harness, SpawnOptions env + process groups · 059 playground root stack
  · 070 s74: tests in the interpreter, LSP supervisor, package C object cache; one
    revision per repository stays · 079 agent-facing CLI: `gamma primer`, `gamma spec`,
    `gamma doc std/X`, AGENTS.md from `gamma new`, citation check; follow-up candidates
- 078 Peregrine Fil-C (Cosmopolitan APEs) for Safe on Windows/macOS: tested 845/891
  conformance; WAIT for ucontext upstream; gaps list + repro recipe

## Performance rounds (measured; each lists what was tried and dropped)
- 032 Safe new/destroy (Fil-C blob typing lesson) · 055 compiler perf baseline ·
  057 round 4 · 058 round 5 (C size) · 062 round 6 · 063 round 7 · 068 round 8
  (compiler −41%; measuring recipe) · 069 round 9 (copy elision) · 072 round 10
  (every remaining roadmap item measured: kept / dropped / closed; scripts) · 073 shared
  bodies for `@write` template parameters (compiler C −13%)
- 076 s84 roadmap sweep: done items, interp push/with measured (kept: single-decl
  perform site, −3% with.gm; dropped: frame memset, consts as immediates)
- 077 s85 perf follow-ups: results built in place, `let` result hint, statement-run C
  blocks, template forwarding; nested helpers dropped (numbers)
- 083 s96 dogfooding `#simd` (std/str find, std/json strings; deflate dropped) and `[E]T`
  (lexer, interp filter, doc); Debug cgen fixes for vector fill and mask tests (numbers)
- 086 s102 Benchmarks Game (bench/game): regex lazy DFA, const folding, big 64-bit limbs,
  allocator `remap`, `v.swizzle`, one-byte `str.find`; all 10 within 2× of C (ivybridge)
