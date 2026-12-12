# Building and testing: pitfalls on this machine

## Resources (cloud box: ~15 GB RAM, no swap, 4 cores, ~40 GB disk allowance)
- One compiler build = gamma ~2.3 GB + up to 8 cc1 at ~800 MB. Three or more parallel
  builds / `tools/test.sh` runs get OOM-killed (exit 137, often with empty stderr): run
  at most two at once, or serialize them with `flock <scratchpad>/build.lock`.
- Remove finished git worktrees and big downloads (wine, llvm-mingw, Fil-C) promptly.
- Never time anything while another build or test runs in the background; wall time here
  is ±5–30% noisy anyway: compare callgrind Ir instead (recipe: docs/contributing.md
  "Profiling the compiler").

## Rebuilding and re-running
- `target/bootstrap/gamma` is the OLD compiler until `tools/test.sh` (or a manual
  `gamma build compiler`) rebuilds it: a compiler fix does not show in `gamma check` before.
- Re-run tests without rebuilding: `GAMMA_TEST_COMPILER=target/bootstrap/gamma
  GAMMA_TEST_HARNESS=target/bootstrap/harness tools/test.sh PREFIX` (instant, no lock).
- Do not edit `compiler/`, `lib/` or `runtime/` while `bootstrap/build.sh` or a
  `selfhost` run is going: they read sources mid-run (a fixed-point test then fails
  spuriously because stage 1 and 2 saw different trees).
- Packages that import gammac and break when a `pub` goes away: `tests/harness`,
  `fuzz/*.gm`, `web/gen`, `web/play` (check each; `gamma test web/gen`). `gamma lint
  compiler` has no auto-fix for needless-pub.
- `gamma lint lib/std` fails ("no .gm files"): lint per module dir (`gamma lint lib/std/math`).

## Diagnosing failures
- `pkg/archive_subdirectories_add_and_bad_archives` fails in the cloud container on `main`
  too (s96: the dots.tgz symlink archive is accepted; CI passes). Environmental: ignore it
  unless you touched compiler/pkg; confirm by building `main` in a worktree.
- `tests/conformance/safe/` (`//! mode: safe`) is SKIPPED locally (no Fil-C); only CI's
  Safe lane runs it. After a new compile-time rule, `gamma check` every file there (s98:
  dead values broke safe/double_free + use_after_free; frees moved into helper fns).
- A spurious failure that names a source file ("core module X does not declare Y"): check
  whether some test WRITES into the tree (`find lib tests -newermt …`, or
  `strace -f -e trace=openat harness SUITE | grep O_WRONLY`). Tests must never do that.
- Silent exit 1 from `gamma run` = look for an unreported `.Failed`/`false` path (unit
  object cache, `gm_proc_kill` on Windows).
- Timing loops over `gamma run` of a program that reads stdin hang: redirect `</dev/null`.
- Tests run as root here; CI does not. Permission bugs (read-only checkouts) hide
  locally: run such tests as `runuser -u nobody -- env HOME=/tmp/x TMPDIR=/tmp …`.
- NEVER `pkill -f` / `pgrep -f` with a pattern that occurs in your own command line (it
  kills your shell, exit 144) or in other builds (it kills them). Use
  `ps -eo pid,comm | awk '$2 ~ /^name/'`.
- Find which gcc pass breaks generated C: `-fno-<pass>` one by one, then bisect functions
  with `__attribute__((optimize("no-…")))`.

## Run cache race (fixed s83)
- `gamma run` cache (`<cache>/run/prog-*`): prune spares programs used in the last 10 min,
  but could delete one another process had just found (stat before its `touch`). Suites
  over 10 min that rerun programs (Safe job: conformance/ then lanes/) hit it as
  "cannot run …/prog-…: No such file". driver/native.gm `run` now rebuilds privately.

## Unit cache race on Windows (fixed s91)
- Parallel builds compiling the same split-build unit: one renamed its `.c` over
  `<cache>/unit-KEY.c` while another's cc1 read it → Windows "cc1.exe: fatal error: …
  unit-….c: Permission denied" (seen in examples/ on the Windows job). driver/rtcache.gm
  `unit_objects` now compiles the private `.tmp-` copy and renames it in afterwards.
- Same race on the `.o` (s98, PR #158 Windows job): a build renamed its `unit-KEY.o` over
  the one another process's ld was opening → "ld.exe: cannot find …unit-….o: Permission
  denied". `keep_or_rename` (content-named files: unit/runtime `.c`/`.o`) now keeps an
  existing file; `rename_or_remove` (replacing) stays for `obj-KEY.o` + `.deps`, whose
  object changes with its C source (test build_profiles/c_objects_follow_changes).

## Seed refresh
- `tools/refresh-seed.sh` needs compiler/lib/runtime committed. To check the result,
  run `bootstrap/build.sh` FIRST (gamma0 must come from the new seed), then
  `bootstrap/verify.sh`; with the old gamma0 it reports every unit as different.

## Repo-wide rewrites with fixes (s110)
- `gamma fix compiler` does not edit `<core>/…` or lib/std files the program uses, and
  `gamma fix lib/std` fails (no .gm in it). Use `gamma lint|check|test
  --diag-format=json PROGRAM` and apply the `fixes[].edits` (offset/end_offset; map
  `<core>/x.gm` → lib/core/x.gm) with a small script, per program root: compiler,
  tests/harness, tools/difftest, each lib/std/* module, each example, each failing
  conformance file (`test` for test-stage ones, the `main` dir of `.test` fixtures).
- Also run it with `--target=` aarch64-linux-gnu, s390x-linux-gnu, wasm32-wasi,
  x86_64-windows-gnu, aarch64-macos: `when @target…` branches of other targets are not
  checked otherwise (CI lanes caught tests/conformance/run/inline_asm.gm).
- A fix's new text may need parentheses in a `for`/`if` header (`[_]struct {…}(…)`
  there is "a struct literal must be parenthesized"): hoist it into a local.

## Git / GitHub
- No `gh` CLI for PRs: use the GitHub MCP tools. CI job logs: `get_job_logs` with
  `tail_lines` (the download-URL form is 403 here).
- Force-push is refused by the permission classifier.
- Check CI after each push; read PR notifications before assuming green.

## Difftest rotating seeds
- CI's "Differential tests / Rotating seeds" uses seeds 1000 + (run_number % 500) * 200 ..
  +200, so a failure on main can be a latent bug a new window exposes. Reproduce:
  `gamma build tools/difftest -o X; GAMMA_TEST_C=1 X --gamma <gamma> --start S --count 1
  --cc gcc` (program kept in /tmp/difftest/seed-S/main.gm). s78: seed 10550 = local
  constant calling core code (check_bodies parked core bodies) + const string `>`.
- Measuring generated C (stack sizes etc.): do NOT set `CFLAGS` or wrap `CC` for
  `gamma build`: either changes the flags (a CC wrapper loses gcc detection, so no
  GCC_DEBUG_PASSES; Ir of `check compiler` went +10..24%). Instead `gamma build --emit-c
  compiler -o X` and compile X.c by hand with BASE_CFLAGS (native.gm) + `-pthread -Og
  -finline-functions-called-once -ftree-bit-ccp -fif-conversion -fstack-usage -c`
  (one 50 MB unit: ~3 min at -Og, more at -O2). Sum: `awk '{s+=$(NF-1)} END{print s}' X.su`.
- A compiler at `target/<dir>/gamma` finds the checkout's lib/runtime by itself (s99);
  one built elsewhere (scratchpad) does not: build into `target/scratch/` instead, or set
  ABSOLUTE `GAMMA_STD`/`GAMMA_RUNTIME` (relative ones fail silently under callgrind).
- `tools/test.sh` does NOT run the difftest generator: after removing or changing syntax or
  a std signature (`x: T : e`, fallible → infallible), rebuild it and run
  `GAMMA_STD=$PWD/lib/std GAMMA_RUNTIME=$PWD/runtime target/difftest --start 0 --count 300
  --cc gcc,clang`; CI fails on any "rejected by the compiler" (s95: PR #154 was red on it).
- Code under `when` for other targets is not checked by a Linux build: after a repo-wide
  migration also run `gamma check --target=x86_64-w64-mingw32 compiler` (and
  tests/harness; aarch64-w64-mingw32, wasm32-wasi), and `gamma bench bench` (bench/ is in
  no test suite). s95: PR #154 was red on Windows exe.gm/source.gm and bench/.
- `pkg/archive_subdirectories_add_and_bad_archives` fails in cloud containers on clean
  `main` too (s100): `gamma fetch` of the symlink-escape archive succeeds there. Not a
  regression signal; CI is the reference. Not investigated.

## Tree-sitter grammar (editors/tree-sitter-gamma)
- `npm ci` there first; `npx tree-sitter generate` takes ~50 s. Conflicts: generate fails
  with the conflicting rules; add them to `conflicts` (a loop that adds each suggested
  one works). Precedence settles a conflict statically, so GLR never sees the other
  parse: if a valid form errors, look for a precedence that wins too early.
- Size (s112): 3,941 states, parser.c 11 MB (was 7,955 / 23 MB; old syntax 2,232 /
  4.3 MB). `prec.dynamic` + declared conflicts make GLR keep both parses and multiply
  states: settle ambiguities with static `prec` where both readings mean the same
  (decisions/090 has the measurements). Comparing variants' parses: tree-sitter caches
  one `gamma.so` per grammar name, so give each its own `XDG_CACHE_HOME`.
- Emacs tests need an ABI-14 copy: `npx tree-sitter generate --abi 14` in a temp copy,
  `cc -fPIC -shared -O2 -I src src/parser.c src/scanner.c -o $lib/libtree-sitter-gamma.so`,
  `GAMMA_TS_GRAMMAR_DIR=$lib emacs --batch …` (ci.yml "Emacs mode"; apt emacs-nox).
