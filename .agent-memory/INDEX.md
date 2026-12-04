# Gamma: agent memory INDEX (read first)

## State (2026-12-03, s93)
- `main` = PRs #1–#150 merged. 0.4.0 is the last release (CHANGELOG `## Unreleased` is
  above it). Release recipe: docs/versioning.md;
  version strings live in compiler/gamma.toml, compiler/main.gm, compiler/lsp/lsp.gm,
  editors/* (emacs, zed toml+lock, vscode json+lock+README, tree-sitter json+lock and
  src/parser.c metadata), docs/editors.md (`git grep` the old version).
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
- Last sessions: s77 perf round 10 (072); s78 shared template bodies (073); s79 LLVM
  re-evaluated (074): stay on C; s79–s83 lowered IR (075), plan DONE: s81 interp from
  LIR (tree evaluator deleted), s82 bounds-check elimination, s83 cgen from LIR for every
  body, TIR body translation deleted, seed refreshed; cgen's whole-program analyses
  (borrow.gm, may-exit, call depth) deliberately stay on TIR (075). s84 roadmap sweep
  (076): what was done, measured and dropped; what is blocked (32-bit embedded needs a
  software i128; Windows/FreeBSD/real-editor items need machines this box lacks).
  s85 perf follow-ups (077): in-place results, `let` result hint, statement-run C
  blocks, template forwarding; roadmap §2 now empty.
  s86 bug sweep (history.md): six small fixes; how to sweep: gotchas/bug-sweeps.md.
  s87 0.4.0 release prep + cleanup (`scripts/` folded into `tools/`).
  s88 Peregrine Fil-C evaluated for Safe on Windows/macOS (078): wait for ucontext.
  s89 agent-facing CLI (079): `gamma primer` (docs/primer.md, examples harness-checked),
  `gamma spec` (compiler/manual), `gamma doc std/X`, AGENTS.md in `gamma new`; std doc-comment examples
  checked by doc_examples. `## Unreleased` started in CHANGELOG.
  s90 std admission by domains (080, user-requested): spec §22 = 9 closed domains with
  starter programs + ceilings; batch 1 std/csv, stats, url, http, term + 3 examples;
  progress table in examples/README.md "Starter programs". Then default op results +
  `Out/Err/In.terminal()` + per-stream std/term (081), seed refreshed.
  s91 finished the std domains (080 batches 2–10, PR #151): std/compress, image, regex,
  toml, big, glob, cli subcommands; a reference example for every starter row (51 std
  modules); examples harness `os:` key; spec §10.4 `else null` on `E!?S` clarified.
  s92 refactor sweep (std/toml replaces the compiler's reader; roadmap/next.md).
  s93 design review (decisions/082), PR #153 (claude/gamma-language-review-hgm71k):
  user-approved changes, progress in 082 "Status".
- Gotcha: `gamma build` and bootstrap default to Debug = gcc -Og; perf numbers in
  068/069/072 are of that build (Fast is ~15% fewer Ir).

## Next steps
- decisions/082 "Status": all user-approved items done in PRs #153 (merged) and #154
  (OOM-as-esc, small items 6-8/10/11, hygiene incl. lint needless-qualified-member).
  Not done by evidence: item 9 (`fn(sink)` format args; no hot-path `show`), spec split
  (§21.7 is 3% of the spec). Drop candidates `[E]T`, `#simd`, `?x` need the user's go-ahead.
0. std domains are complete (s91). Optional follow-ups in roadmap/next.md §4 (big
   to_string speed, http keep-alive) only with evidence.
1. roadmap/next.md, top down (agent-facing follow-ups: decisions/079 "Not done"): tooling gaps (`test --backend=interp`, package manager
   gaps), testing, language. Performance §2 is empty (077).
2. roadmap/bugs.md: small open bugs, good for a short session.
3. spec-notes/pain-points.md "Open": flag to the user before acting on the big one.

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
- history.md      compact project history, s1–s92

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
