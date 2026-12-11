# Gamma: agent memory INDEX (read first)

## State (2026-12-11, s106)
- `main` = PRs #1–#159 merged. 0.5.0 prepared in s97 (CHANGELOG section dated 2026-12-04,
  versions bumped; tag `v0.5.0` after merge, see docs/versioning.md "Cutting a release").
  Release recipe: docs/versioning.md;
  version strings live in compiler/gamma.toml, compiler/main.gm, compiler/lsp/lsp.gm,
  editors/* (emacs, zed toml+lock, vscode json+lock+README, tree-sitter json+lock and
  src/parser.c metadata), docs/editors.md (`git grep` the old version; the vscode lock's `asynckit 0.4.0` is a dependency).
  Tag `rust-reference-final` marks the last Rust implementation.
- The compiler is self-hosted: `compiler/` (Gamma) builds `gamma` from the C seed in
  `bootstrap/seed/` (= the build's C units; refresh with `tools/refresh-seed.sh` after
  cgen changes or new core intrinsics). Back ends, both translating function bodies from
  LIR (compiler/lir): interpreter (`--backend=interp`, register VM, interp/vm_lir.gm) and
  C (cgen/lirc.gm; gcc/clang, MinGW, Fil-C Safe, wasm32-wasi, freestanding). `run`
  defaults to C. Debug a lowering problem with `gamma lir FILE`.
- Tests: `tools/test.sh` → `tests/harness/` suites. CI (ci.yml): every job runs
  bootstrap/build.sh then tools/test.sh (subsets for the Safe, s390x, aarch64, WASI
  lanes; Windows via cross-built gamma.exe + harness.exe), plus fuzz smoke, difftest,
  benchmarks, editors.
- Last sessions (details: history.md, decisions/README.md by topic): s77-s85 perf + LIR
  (072-077) · s88 Fil-C (078) · s89/s101 agent CLI (079) · s90-s91 std domains (080) ·
  s93 design review (082) · s96 `#simd`/`[E]T` (083) · s97 0.5.0 prep.
  s98 compile-time memory safety (084): §15.6 dead values (check/dead.gm), §15.7 contracts
  `#tied`/`#invalidates`, lint stale-element-pointer on the engine (PRs #157, #158).
  s99 bug round (history.md): `target/bootstrap/gamma` now runs without GAMMA_STD/RUNTIME.
  s100 Safe C lessons (085): difftest dead-value oracle (tools/difftest/memory; found 2
  spec/checker issues, fixed), constant bounds §7.9, no std handle pool (guide idiom).
  s101 agent CLI follow-ups (079): JSON diagnostics' `spec` field, `gamma doc --brief`.
  s102 Benchmarks Game (086): bench/game/, regex lazy DFA, std/big 64-bit limbs, allocator
  `remap` (+`@heap_remap`, seed refreshed), `v.swizzle`; all within 2× of C with ivybridge.
  s103 pain-point sweep (087): `const N: usize` params (Breaking; `N :: T` = error+fix),
  field-path contracts `#tied(r.f)`, mask `first()`, core byte `index_of` 3×, `break v`
  wraps into the `with`'s type; seed refreshed twice. pain-points.md "Open" is empty.
  s104 syntax redesign (088, user-designed): spec revised, merged (PR #165).
  s105 dual front end (089): files marked `// syntax: revised` are read in the new syntax
  (lexer/parser mapped onto the old AST + checker rules); all sources still old syntax.
  s106 translator `gamma migrate PATH` (compiler/migrate/, 089): validated on compiler,
  std, examples, conformance (same trees/TIR/output); 6 revised-parser gaps fixed.
- Gotcha: `gamma build`/bootstrap default to Debug = gcc -Og (perf numbers in 068/069/072).

## Next steps
- FIRST: the syntax migration, roadmap/next.md §S (088, 089): next is step 3, migrating
  the repo with `gamma migrate`, module by module. Check PR #166 (s105+s106) first.
- Memory safety: phases 1-3 done; phase 4 only with evidence (roadmap/next.md §0, 084);
  oracle covers §15.6/§15.7: extend it with the rules (085).
- decisions/082 "Status": all user-approved items done in PRs #153 (merged) and #154
  (OOM-as-esc, small items 6-8/10/11, hygiene incl. lint needless-qualified-member).
  Not done by evidence: item 9 (`fn(sink)` format args; no hot-path `show`), spec split
  (§21.7 is 3% of the spec). `?x` is gone in 088; `[E]T` and `#simd` stay (083).
0. std domains are complete (s91). Optional follow-ups in roadmap/next.md §4 (big
   to_string speed, http keep-alive) only with evidence.
1. roadmap/next.md, top down: tooling gaps, testing (ASan lane, difftest coverage),
   language. Performance §2 is empty (077).
2. roadmap/bugs.md: small open bugs, good for a short session.
3. spec-notes/pain-points.md "Open" (empty after s103): log new ones as they recur.
4. Perf candidate from 086 (only with evidence): `Alloc.current()` devirtualization
   (binary-trees 1.84×). `--cpu` rejected, mask `first()` done (087).

## Map
- roadmap/        next.md (all open work, prioritized) · bugs.md (open bugs, allowed
                  behaviour differences)
- architecture/   overview.md (agent pointers on top of docs/architecture.md) ·
                  checker.md (check/ and sema/ mechanics)
- decisions/      README.md = index by topic and status; one numbered file per decision
- spec-notes/     amendments.md (index of spec edits by session) · pain-points.md
                  (recurring usability pain: open, settled, by design)
- gotchas/        build-and-test.md (memory limits, rebuilds, diagnosing failures, git) ·
                  bug-sweeps.md (difftest, sanitizers, fuzzers, fmt round trips: recipes) ·
                  platforms.md (clang, aarch64, s390x, Windows, WASI, Fil-C) ·
                  codegen.md (generated C, runtime, host stack) ·
                  parallel-agents.md (worktree workers: stale bases, limits)
- history.md      compact project history, s1–s106

## Conventions in Gamma code (quick reminders; the guide is the reference)
- Effects: `fn() -> T needs Alloc + Out`; effect-set args `Sched(Out + Clock)`; pure
  foreign fn `needs not`.
- `print("{} {}", a, b)`: values are rest args. Ops are always qualified (`Clock.now()`,
  `Log.log(..)`, `f.read(buf)`); only `yield` is bare.
- Allocation never returns an error: OOM performs `Alloc.exhausted` (§15.2). Recover with
  `out_of_memory(fn() needs Alloc {…})` or a local handler; effect-free code growing an
  owned structure uses `with trapping(x.allocator()) {…}`.
- Inferable type params by name, first: `new(T: Page, ---)`. Tests: `ok(x)`, no `try`.
- Core modules (`lib/core`) may use @heap_*, prelude privates, `is`/@hash on params.
- New examples need a case in tests/examples/*.run and `gamma fmt`.
- Learned idioms go into the guide chapter they belong to (docs/guide/).
