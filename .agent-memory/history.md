# Project history (compact; details in git log, decisions/ and the CHANGELOG)
Sessions are numbered sNN; PR numbers are chroma04/gamma-lang pull requests.

## Rust reference era (s1–s37, Oct 8–23 2026)
- s1–s8: spec critical pass; Rust implementation M0–M12 (front end, sema, TIR, interpreter,
  C back end, effects, generics, comptime, fibers, modules/tests, FFI, std); Safe mode via
  Fil-C (017); stdlib policy §22 (018).
- s9–s16: perf rounds, bytecode VM, tooling (packages, LSP, editors, release: 023),
  design review → thesis + principles in spec §1 (025), `needs` effect syntax (026).
- s17–s30: v0.1.0 prep and dogfood examples, fix-its (028), lint (033), wasm32-wasi (034),
  coherence review (030), Cranelift back end (later removed).
- s31–s37: website + playground (036), errors policy ch. 23 (037), HashMap to std (038),
  complex + `#vec` (039), `#soa` (040, 042), stdlib batch (041).

## Self-hosting (s38–s50, Oct 24–27)
- s38–s42: gammac in compiler/ (043): lexer, parser, loader, declarations, checker to
  800/800 parity with the reference; comptime evaluator (046); `?x` pattern (047).
- s43–s46: C back end (048) and bootstrap; port of every `gamma` command; coverage (050);
  interpreter (051).
- s47–s50: Rust retired, C seed bootstrap (052; tag rust-reference-final); test harness in
  Gamma (053); pain-point sweep (054).

## Self-hosted era (s51–s73, Oct 28 – Nov 14)
- Perf rounds: compiler (055, 057, 058, 062, 063, 068, 069), interpreter VM (056, 064, 067),
  playground root stack (059), incremental C units (065), fast bootstrap (066).
- Refactor rounds s64–s66 (done); stale-element-pointer lint (060); tuple spreads (061);
  0.2.0 released (CHANGELOG 2026-10-30).
- s72 (PR #127): perf round 8, compiler check −41%. s73 (PR #128): perf round 9 (copy
  elision in cgen, fmt memo, const `@hash`).
- The idioms handbook was removed in s63 (user: directionless): learned patterns go into
  the guide chapter they belong to (01 naming/modules, 03 match, 05 trap-vs-return, 09
  arena/list pitfalls).
- s75 (PR #131): struct-error lifting rejected (071); function values not formatted or
  inferred (§16.2); `test --backend=interp` native fallback; foreign `#thread_local`;
  constant-table fn tagging fix; linear complex chains; @stack_size vs gcc test; `lower`
  fuzz target; guide for Zig programmers; Windows CI timing probe.
- s76: 0.3.0 release prep: changelog regrouped (Breaking first), version bump everywhere,
  universe HashMap names removed (announced in 0.2.0), `gammac` → `gamma` in comments.
- s77: perf round 10 (072): interp hash/alloc-tag/u128/string-literal fast paths
  (map_insert −19%, new_destroy −30%, primes −31%), exhaustiveness by variant index,
  erased HashMap growth, GM_BT_AT; dropped gm_copy, consts block copy, single-unit release.
- s78: template sharing (073): one body per value types for template-parameter functions
  (str.format, List.write, print wrappers); compiler C −13%, cold build −8%.
- s79–s80: LIR (075) P0 (compiler/lir, `gamma lir`) and P1a (word-only bodies from LIR).
- s81: LIR P1+P2: lowering total (with/exit/assert/bits/…); interp selector covers every
  body (slots, generic Gen ins, sub-codes); tree evaluator, code.gm, vm_compile deleted.
- s82: dead Machine.temps removed; LIR P3a: lir/checks.gm bounds-check elimination +
  VM StepLd/StepSt (benches −0.2..−3%); P4a: cgen/lirc.gm, C bodies from LIR behind
  GAMMA_CGEN_LIR (90% of bodies, self-build identical, +0.7% Ir).
- s83: LIR P4 done: cgen translates every body from LIR (in/#bits, vectors, f16, @fiber,
  @asm, with-on as detached C fn, spec clones, long lists in segments/helpers, -g lines,
  large args in place, const args static); TIR body code deleted (−2.5k lines); seed
  refreshed. Fast benches equal or −1..−7%. P3 closed: analyses stay on TIR, VM handler
  specialization measured (≤7% on iterate) and dropped.
- s84 (076): roadmap sweep: §18.4 untyped memory; vector sqrt/trunc/round/floor/ceil/sat
  + two-vector shuffle; `test --backend=interp` forks per test (112 s -> 7 s); interp
  child-process calls on host threads (std_process_within interpreted); slicing-check
  elision; single-decl perform site (−3% with.gm); examples/rosetta.gm; tree-sitter on
  difftest programs in CI. Measured and dropped: interp frame memset / const copy.
- s85 (077): perf follow-ups: results built in place (memmoves in compiler C halved),
  `let` result hint in LIR, statement-run C blocks (frames −3..−7%), template forwarding
  (`log.info` → `log.log` share), thunks without unused locals. Dropped with numbers:
  nested helpers. Roadmap §2 empty.
- s86: bug sweep. Found and fixed: compile-time recursion crashed the compiler (eval.gm
  host-stack floor), local `x :: f([_]T(...))` never const (closed_const saw the hidden
  temp-array local), misleading "declare it with `::`" note, LSP hover `{error}`,
  difftest `--opt=value`, `(a, b) := t` error. Clean: 600 + 300 (checked) difftest seeds,
  ASan+UBSan over tests/conformance/run, libFuzzer parse/fmt/check/lower, fmt round trips.
- s87: 0.4.0 release prep: Unreleased regrouped into 0.4.0 (Language, Tooling, Speed with
  the perf entries folded per area, Documentation, Fixed; no Breaking), versions bumped,
  `scripts/*.sh` moved to `tools/`, stale "tree walker" wording fixed (README, interp/word.gm,
  lir.gm `Tir` = internal error in both back ends), architecture.md rows for tools/, bench/.
- s88: Peregrine Fil-C (v0.687, Cosmopolitan APEs) tested for Safe on Windows/macOS
  (decisions/078): 845/891 conformance as plain ELF; blocked on missing ucontext; no code change.
- s89: agent-facing CLI (decisions/079): `gamma primer` (docs/primer.md, tested examples),
  `gamma spec` (contents / section / --toc / --search; compiler/manual), `gamma doc std/X`
  and `core`, AGENTS.md from `gamma new`/`init`, release archives ship lib/gamma/doc, harness
  check that all §N.M citations resolve (2,086). Concept search, `T.MAX` diagnostic, std
  doc-comment examples all checked (39 blocks), primer compressed 635 → 424 lines.
- s90: std admission rewritten at the user's request (decisions/080): 9 closed domains with
  starter programs and ceilings, foundation + starter routes, completeness via examples.
  Batch 1: std/csv, std/stats, std/url, std/http, std/term; examples csv_to_json, colstats,
  todo_api; examples/README "Starter programs" table; guide ch. 16 section. Then (081):
  default results for `fn` operations; `terminal()` on Out/Err/In; std/term per stream.
- s91: std domains finished (decisions/080 batches 2–10, PR #151): std/compress (DEFLATE,
  zlib, gzip), std/image (PNG, Netpbm), std/regex (RE2 syntax, Pike VM), std/toml (TOML
  1.0, toml-test clean), std/big (Karatsuba, Knuth D), std/glob, std/cli `Command`; 18 new
  examples so every §22.2 starter row has one; examples harness `os:`; spec §10.4
  clarification. Pain points logged: no optional chaining; `else null` on `E!?S`.
- s92: user asked for a general refactor; done as an evidence-driven sweep (roadmap
  "Small cleanups" notes what stayed and why): compiler/load/toml.gm's 566-line TOML reader
  replaced by std/toml (now a ~40-line bridge: offsets → lines, literal `find`); manifest,
  lock and edit ported; error wording now std/toml's; trailing comma in inline tables now
  rejected (TOML 1.0). fmt/command.gm's copies of load.join/describe_read_error deleted.
- s93: user asked for an opinionated review of the whole language; no code changed.
  Findings with grep counts and ranked proposals: decisions/082.
- s94-s95: 082 follow-ups (lints, `x :: T(e)` constants, OOM as `Alloc.exhausted`), PR #154.
- s96: user asked to use `#simd` and `[E]T` where natural: decisions/083 (std/str find,
  std/json strings, lexer/interp/doc tables; deflate SIMD measured and dropped; cgen
  Debug fixes for vector fill and mask tests).
- s97: 0.5.0 release prep: Unreleased became `## 0.5.0 - 2026-12-04` with an intro and a
  Breaking section (OOM, `with` lists, constants, resume/cancel, narrowing, complex, char
  literals, `?E!T`, bare `x?`, removed waiters/wait_group modules, strict TOML manifests);
  versions bumped in the usual files (INDEX.md list). Seed not refreshed (version string
  only; same as 0.4.0).
- s98: user asked for a researched plan for compile-time memory safety (permissive,
  annotation-minimal, Safe stays Fil-C). Probes + literature + plan: decisions/084 and
  docs/design/compile-time-memory-safety.md. User approved all 4 recommendations; phase 1
  done the same session: spec §15.6 dead values, compiler/check/dead.gm, conformance
  check/dead_values + run/dead_values_allowed; fixed the literal-inference bug through `&`.
  Phase 2 (same session, user: "now do phase 2 and 3"): §15.7 contracts, Owned(root,
  path) anchors, `with` regions, 48 std + core annotations, check/contracts* tests.
  Phase 3: stale-element-pointer on the engine in may-mode (check/dead_lint.gm, inferred
  summaries), lint/stale.gm deleted, rules missing-invalidates/missing-tied. PR #158.
- s99 bug round (user: "a round of bug-hunting/fixing"): checkout fallback in
  driver/paths.gm std_root (target/<dir>/gamma finds ../../lib/std; `target/bootstrap/gamma
  check compiler` failed without GAMMA_STD before); format specs on non-generic args of a
  generic fn were re-reported per instance (check/program.gm mono_expr); local `::` in a
  generic body was never compile-time (consts.gm guard → bindings.gm closed_const +
  closed_fn); a non-constant template was reported twice (template.gm build_write).
  Probed clean: dead values §15.6 (false/true positives), REPL, fmt comments, gamma test.
- s100: Safe C comparison (user question) → decisions/085: difftest memory area + dead-value
  oracle (model of §15.6/§15.7 + run simulation); it found a false rejection (free of one
  arena block killed the others) and a spec/checker wording gap (forget on dead locals);
  constant bounds as compile errors (§7.9); generational pool kept out of std (guide idiom).
- s101 (user: "pick some roadmap items"): decisions/079 follow-ups: `--diag-format=json`
  `spec` field (diag.gm citations), `gamma doc --brief` (doc/brief.gm, `--all` to stdout).
- s102 (user: Benchmarks Game in Gamma, ≤2× the fastest C): bench/game/ (10 programs,
  README table, tests/examples/game_*.run); fixes in decisions/086; seed refreshed (`@heap_remap`).
- s103 (user: address every open pain point; re-open `N :: usize`): decisions/087. `const`
  parameters (two-stage, seed refreshed), field-path contracts (std/csv), mask `first()`
  (seed refreshed), byte `index_of` in core, `break` wrapping, forwarding-clause fix-it;
  rejected with reasons: `??S` flattening, `--cpu`, Debug helper frames, `fn(sink)`.
- s104 (user: ground-up syntax redesign, shared as an ephemeral doc): reviewed it, user
  answered every point; decisions/088; whole spec revised on a PR (no code changes);
  implementation plan in roadmap/next.md §S.
- s105 (user: "start the implementation"): dual front end (decisions/089): marker
  `// syntax: revised`, revised lexer + parser (parse/revised.gm) onto the old AST,
  checker rules (shape patterns, `x?`/`x!`, `or`/`and`, block-body value), fmt `;` rules,
  tests/conformance/revised/. Translator and migration are next (roadmap §S).
- s106 (same request, continued): translator `gamma migrate PATH` (compiler/migrate/,
  decisions/089 "Translator"): old checker records type-decided edits (`Sema.migration`),
  tree walk adds the syntactic ones; validated on compiler/std/examples/conformance.
  Fixed 6 revised-parser gaps it found; marker may be the last line (no line moves).
  CI fixes on PR #166: tree-sitter corpus skips marked files; guide link to spec §8.
- s107 ("merge when green, then continue"): PR #166 merged; migrated the repo with
  `gamma migrate` (examples, run/test/safe conformance, lir, freestanding, lib/core +
  lib/std, compiler, harness, tools, bench, fuzz, web); seed refreshed first so the
  seed reads the revised syntax. `gamma migrate` learned the core library
  (check.check_core_library). Cross-mode/target checks found one missed bind (std/arena).
  CI: Emacs indent round trip skips revised files, gained a bracket-operand rule.
- s108 ("continue"): PR #167 merged. Migrated lint (36), check (207 of 211) and parse
  (54 of 74) conformance tests; `gamma migrate --allow-errors`. Fixed in the revised
  front end: reported keyword-as-name at element start, top-level `(a, b) :: e` reaches
  the loader's error, `(l: for …)` is a label (spec A.7 rule 1), `or`/`and` on a non-bool
  non-optional is one error, range-bound hint says `or`.
- s109 ("merge when green, then migrate the editor grammar, then the missing features and
  switch"): PR #168 merged. Tree-sitter grammar rewritten for the revised syntax (no
  newline tokens, stateless scanner, `_logic_operand` keeps `and`/`or` chains left-nested
  and out of binding patterns); queries, Emacs (151 revised files round-trip), Zed, vscode
  updated. `gamma migrate` writes `enum u8` (not `enum(u8)`); 13 files fixed. Then 089
  gap 2 part: `u8.max`, `A(..x)` fills, `B(..u)` bits (seed refreshed between accepting
  `..x` and requiring it in compiler/lib).
- s110 (2026-12-11): anonymous `struct {…}` types in revised files (structural, = named
  tuple) + coercion to a matching named struct + literal construction; seed refreshed;
  then named tuple types `(a: T)` became an error (§5.9) with a fix, applied repo-wide
  (132 files), and `gamma migrate` translates them. Type functions / generic aliases
  (§16.4); `and` lifting; mixing check in capture bodies; `or` wording. `enumerate`
  yields `(usize, T)`. 089 gap 2 done.
- s111 ("merge when green, wait for my OK"; then "convert guide code blocks and do the
  switch"): PR #170 merged. Documentation code blocks and lib doc comments translated
  (PR #171). Then the switch on the same PR: the lexer reads every file in the revised
  syntax; `gamma migrate`, `--allow-errors`, the marker (stripped from 1424 files: blank
  line or deleted at the end, so no line moved), newline tokens, the earlier grammar,
  `?.` and the `revised` flags deleted; seed refreshed between the default flip and the
  deletions. Old-only tests deleted, parse error tests re-annotated for the new recovery
  (`recover_from`), `try x or y` error with two fixes, `gamma doc` prints separators,
  difftest generators write the revised syntax. tests/conformance/revised/ moved to
  run/check/parse `syntax_*`.
- s112 ("continue with these items, including the cleanups"; PR #171 merged first): the
  §S follow-ups (decisions/090). `PatternKind.Whole` merged into `Bind`;
  `present-only-binding` lint removed; messages and `gamma doc` say enum; a written
  `#c_union` is an error; fmt continuation lines follow the separators (and a leading
  infix operator continues); guide prose rewritten for the revised syntax (+ ~10 stale
  code blocks in unchecked chapters fixed); `gamma decls` prints enums; stray-operator
  error after block-like elements; `bool and opt` error; missing-`,`-between-arms note;
  conformance tests for separators, bodies, chains, case blocks, stacked alternatives.
  Then (user asked whether the tree-sitter size blowup is inevitable): grammar-only fixes
  halved it (23 → 11 MB; decisions/090), fixed a condition-chain parse bug; difftest
  CI failure fixed (`?u8(x)` after a loop is not a stray operator).
