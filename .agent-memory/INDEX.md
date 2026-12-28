# Gamma Agent Memory — Index

Read this first. Every file here holds **current truth only**—rewrite in place, delete
obsolete entries, and never create new files, numbered logs, or session diaries (`git log`
holds history).

## Current state
- **Version:** `0.7.0` is released (tag `v0.7.0`); later work goes under `## Unreleased` in
  `CHANGELOG.md`. Releases follow `docs/versioning.md`.
  Version strings: `compiler/gamma.toml` plus the list in
  `tests/harness/invariants/invariants.gm` `versions` (fails on any stale one; bump
  `zed_extension_api` never, it only shares the number) and tree-sitter's generated
  `src/parser.c` `minor_version`.
- **Compiler:** self-hosted in `compiler/` (Gamma), bootstrapped from `bootstrap/seed/`
  (C units; refresh via `tools/refresh-seed.sh` after cgen or core-intrinsic changes).
  Three backends share LIR (`compiler/lir/`): C (`compiler/cgen/`, default), register-VM
  interpreter (`compiler/interp/`, `--backend=interp`, `gamma repl`) and native x86-64
  and AArch64 Linux (`compiler/native/`; default of Debug builds on x86-64, falling back to C silently; Safe builds x86-64 only), x86-64 Windows (opt-in, all modes) and macOS (opt-in; Safe on Intel only).
- **etc/:** the `etc` package (ex-`gamma-etc` repo, merged with history; that repo now
  points here). Released with Gamma (same version, in the `versions`
  invariant); users take it via `git` + `subdir = "etc"`. Own rules: `etc/AGENTS.md`;
  CI job `etc` installs its C libs.
- **Syntax:** 0.7.0 (`;`/`,` separators, whitespace newlines, `enum` + untagged `union`,
  `or`/`and`, `const N: usize`, `p?`/`p!` patterns, `P = e else d`); unreleased: `\\` raw string
  lines, backticks on one line, no `/* */`.
- **Performance:** Benchmarks Game Fast mode (`-march=ivybridge`) at **0.90× C / 0.90× C++
  / 0.95× Rust** geomean across the 8 self-contained benchmarks (0.96× / 0.94× / 1.04×
  across all 10; see `perf.md` and `bench/game/README.md`).
- **Tests & CI:** `tools/test.sh` builds `gamma` + `tests/harness/` and runs all suites.
  CI (`ci.yml`) tests Linux/macOS/Windows (x64 & arm64), Safe (native gcc+clang), aarch64, s390x,
  32-bit Arm/RISC-V Linux (`linux32`), Safe with musl, WASI, 32-bit freestanding (`bare32`: Cortex-M4 + rv32 under qemu-system), UBSan, difftest,
  fuzz smoke, the proofs (`proofs/`), benchmarks, and editors; `release.yml` also gates
  publishing on an ASan job (gcc + Clang `asan` lane, runtime tests, sanitized self-build).

## Immediate priorities
See `backlog.md` for full list:
1. Check open PRs and unmerged branches before starting unrelated work.
2. Tooling & platform items in `backlog.md` (the testing backlog is cleared; keep difftest
   areas and guide checks current per its standing maintenance).
3. Evidence-gated items (`backlog.md`, each with why it waits) only when real Gamma code
   demonstrates the need.

## File map (fixed 7-file set — do not add files)
| File | Owns |
|---|---|
| `INDEX.md` | Current state, top priorities, file map (this file; ≤ ~60 lines) |
| `backlog.md` | Open work (prioritized), open bugs, allowed backend differences |
| `architecture.md` | Non-obvious compiler/runtime internals supplementing `docs/architecture.md` |
| `design.md` | Settled language/stdlib/architecture decisions & rejected proposals |
| `perf.md` | Measurement protocol, compiler/VM lessons (kept & dropped), benchmark baselines |
| `gotchas.md` | Build, test, seed, cross-platform, codegen, and tree-sitter pitfalls & recipes |
| `pain-points.md` | Active recurring usability pain points only (fold settled ones into `design.md`) |

## Maintenance rules
- One fact lives in one file. Do not duplicate prose across files or restate `docs/primer.md`
  / `docs/architecture.md`.
- Keep every file under ~150 lines. Prune solved bugs, shipped tasks, and stale host facts
  immediately.
- Never reference `.agent-memory/` outside `.agent-memory/` and `AGENTS.md`.
