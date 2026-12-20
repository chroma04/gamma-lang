# gamma-lang: agent operating rules

Gamma is a systems language (spec: `gamma-spec.md`) implemented in Gamma itself:
`compiler/` builds `gamma`, bootstrapped from the checked-in C seed in `bootstrap/seed/`.
Work spans many sessions, and only what is committed survives one.

**Start every session by reading `.agent-memory/INDEX.md`** (state, priorities, and map of
the 7-file memory folder).

**Before writing or reviewing Gamma code, read `docs/primer.md`** (also `gamma primer`):
a compact reference written specifically for coding agents covering Gamma's non-negotiable
traps, types, memory, effects, stdlib map, and CLI. Look up full rules on demand:
`gamma spec 7.6`, `gamma spec --search WORDS`, `gamma doc --brief std/X`, or `docs/guide/`.
Gamma uses its 0.7.0 syntax: never assume another language's rules or an earlier Gamma's.

## Commands
- **Build:** `bootstrap/build.sh` -> `target/bootstrap/gamma` (~1 min from the seed).
- **Fast edit loop:** `target/bootstrap/gamma check compiler` (~2 s; uses the last built
  compiler, so a compiler fix only shows after rebuilding `gamma build compiler -o ...`).
- **Test:** `tools/test.sh [-j N] [-v] [--filter TEXT] [PREFIX...]` rebuilds `gamma` when
  `compiler/`, `lib/`, or `runtime/` changed, then runs `tests/harness/`. Run targeted suites
  while iterating, and the full suite before pushing.
- **Pre-push checks:** `gamma fmt --check compiler lib examples tests/harness bench/game`,
  `gamma test compiler`, `gamma lint` clean on touched modules, and `CC=clang` tests if
  `compiler/cgen/` changed.
- **etc libraries:** `etc/` is the `etc` package (libraries beyond `std`, several over C
  libraries), released with Gamma; it has its own rules in `etc/AGENTS.md`. From `etc/`,
  `GAMMA=../target/bootstrap/gamma tools/test.sh` tests it (the `etc` CI job installs its
  C libraries); run it when touching `etc/` or a language/stdlib change it may feel.
- **Seed refresh:** after codegen or core-intrinsic changes, commit `compiler/`/`lib/`/`runtime/`,
  run `tools/refresh-seed.sh`, then `bootstrap/build.sh && bootstrap/verify.sh`.
- **Full reference:** `docs/contributing.md` (suites, lanes, profiling, releases) and
  `.agent-memory/gotchas.md` (build, platform, and codegen pitfalls).

## Session workflow
1. **Orient:** read this file, `.agent-memory/INDEX.md`, and `docs/primer.md` (if touching
   Gamma code). Check open PRs and unmerged branches so you build on existing work instead of
   duplicating or conflicting with it.
2. **Execute:** pick one coherent chunk from `.agent-memory/backlog.md` (or the user's
   request) and finish it cleanly. Prefer a finished, tested chunk over a larger half-done one.
3. **Wrap up:** run tests and checks, update `.agent-memory/` in place, commit, push to a
   branch, and open a PR. `main` must always build and pass.

## Standing rules
- **The spec is living.** Fix contradictions, ambiguities, and impractical rules directly in
  `gamma-spec.md`; keep examples, guide, and conformance tests in sync. Diagnostics follow
  spec chapter 23.
- **Evidence-driven design.** Log recurring usability pain points in
  `.agent-memory/pain-points.md` and tell the user. If minor with a clear design in the
  spirit of Gamma, fix the language/library rather than working around it; prefer generalizing
  an existing rule over adding an exception.
- **No unchecked invariants.** A fact that correctness or speed depends on but that nothing
  would fail on (a number two files share, a list that must name everything of a kind, a
  size some code must stay under) gets a check: a test, usually in
  `tests/harness/invariants/`, or a `@static_assert`, plus a row in `docs/contributing.md`
  "Invariants".
- **Measure before optimizing**, and record measured wins and dropped dead ends in
  `.agent-memory/perf.md`.
- **Autonomy.** Make technical decisions yourself; record settled non-obvious choices in
  `.agent-memory/design.md`. Stop to ask only when truly blocked (e.g., missing credentials
  or access) after completing all unblocked work.
- **Docs & tests travel with the change:** `README.md`, `docs/guide/`, `docs/architecture.md`
  (must name every `compiler/` module), `docs/contributing.md`, `CHANGELOG.md` (`## Unreleased`),
  regenerated `docs/std/`, and tests including spec conformance tests (`tests/conformance/`).

## Repository hygiene
- Nothing outside `.agent-memory/` and `AGENTS.md` may mention `.agent-memory/`, sessions,
  or "notes"—not code, comments, docs, tests, commit messages, or PR descriptions. Build,
  tests, and CI must never depend on `.agent-memory/`. Contributor rationale belongs in `docs/`.
- Fold `.agent-memory/` updates into the commit of the work they describe (memory-only
  commits are fine only when maintaining memory is the task itself).
- Never force-push; never push a commit you may want to drop.

## Memory (`.agent-memory/`)
`.agent-memory/` is a **fixed 7-file set of living documents** recording current truth only:
`INDEX.md`, `backlog.md`, `architecture.md`, `design.md`, `perf.md`, `gotchas.md`,
`pain-points.md`.

- **Rewrite in place, prune aggressively:** update existing entries, delete completed tasks,
  fixed bugs, and stale host facts immediately (`git log` is the history).
- **No sprawl:** never create subdirectories, numbered decision files, session logs, or
  append-only history files. Every fact belongs in exactly one of the 7 files.
- **Keep files compact and actionable:** ≤ ~150 lines each (≤ ~60 for `INDEX.md`). Record
  concrete paths, commands, numbers, and rationales—never session narratives.
