# Gamma: agent memory INDEX (read first)

## State (2026-12-12, s114)
- `main` = PRs #1–#172 merged (0.6.0 prepared in s113; after merging, tag `v0.6.0` per
  docs/versioning.md). s114 did a full codebase architectural & implementation refactor
  (decoupled module graph, dissolved `parse/seq.gm`, embedded `Frame` in `FnCx`, type-safe
  `DvAnchor`, folded `linting/` into `lint/`, split monoliths across compiler/runtime/core/std,
  fixed `lir/checks.gm` `with`-block soundness bug, refreshed seed).
  Release recipe: docs/versioning.md; version strings live in compiler/gamma.toml,
  compiler/main.gm, compiler/lsp/lsp.gm, editors/* (emacs, zed toml+lock, vscode
  json+lock+README, tree-sitter json+lock and src/parser.c `minor_version`),
  docs/editors.md (`git grep` the old version; the vscode lock's `asynckit 0.4.0`,
  `xml2js 0.5.0` and the zed lock's `heck` are dependencies).
  Tag `rust-reference-final` marks the last Rust implementation.
- Agent rules live in AGENTS.md; CLAUDE.md is the one line `@AGENTS.md` (import).
- The compiler is self-hosted: `compiler/` (Gamma) builds `gamma` from the C seed in
  `bootstrap/seed/` (= the build's C units; refresh with `tools/refresh-seed.sh` after
  cgen changes or new core intrinsics). Back ends, both translating function bodies from
  LIR (compiler/lir): interpreter (`--backend=interp`, register VM, interp/vm_lir*.gm) and
  C (cgen/lirc*.gm; gcc/clang, MinGW, Fil-C Safe, wasm32-wasi, freestanding). `run`
  defaults to C. Debug a lowering problem with `gamma lir FILE`.
- One syntax since s111 (decisions/088-090): `;`/`,` separators, newlines whitespace,
  `or`/`and` on optionals and results, `enum`; parser in `parse/{parser,expr,stmt,lits,items,types,pattern}.gm`.
- Tests: `tools/test.sh` → `tests/harness/` suites. CI (ci.yml): every job runs
  bootstrap/build.sh then tools/test.sh (subsets for the Safe, s390x, aarch64, WASI
  lanes; Windows via cross-built gamma.exe + harness.exe), plus fuzz smoke, difftest,
  benchmarks, editors.
- Project history by era: history.md; decisions by topic: decisions/README.md.
- Gotcha: `gamma build`/bootstrap default to Debug = gcc -Og (perf numbers in 068/069/072).

## Next steps
- FIRST: check the 0.6.0 PR is merged and `v0.6.0` tagged (ask the user if not).
- Optional syntax follow-up: check the numbered guide chapters' code blocks
  (roadmap/next.md §S).
- Memory safety: phases 1-3 done; phase 4 only with evidence (roadmap/next.md §0, 084);
  the difftest oracle covers §15.6/§15.7: extend it with the rules (085).
- decisions/082: item 9 (`fn(sink)` format args) and the spec split not done, by evidence.
1. roadmap/next.md, top down: tooling gaps, testing (ASan lane, difftest coverage),
   language. Performance §2 is empty (077); std §4 follow-ups only with evidence.
2. roadmap/bugs.md: small open bugs, good for a short session.
3. spec-notes/pain-points.md "Open" (empty after s103): log new ones as they recur.
4. Perf candidate from 086 (only with evidence): `Alloc.current()` devirtualization
   (binary-trees 1.84×).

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
- history.md      compact project history by era, s1–s113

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
