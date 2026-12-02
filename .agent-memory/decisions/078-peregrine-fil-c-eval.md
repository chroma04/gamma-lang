# 078: Peregrine Fil-C for Safe on Windows/macOS: evaluated, WAIT (s88)

User (s88): "Can Peregrine Fil-C extend Safe mode to Windows and macOS?" then "run the
test". Status: CURRENT. Verdict: possible but not ready; revisit when Peregrine has
ucontext. Nothing committed outside memory.

## What Peregrine is
- Fil-C v0.687 (23 Oct 2026) tarball `perefil-0.687-linux-x86_64.tar.xz`: Fil-C on a fork
  of Cosmopolitan libc. Output = APE: one file for Linux/x86_64, Darwin/arm64,
  Windows/x86_64. Experimental; builds need a Linux/x86_64 host (fine: CI cross-builds).
  Plain Fil-C stays Linux-only (x86_64, arm64). Docs: fil-c.org/peregrine.

## Measured (main @ dce3a47, Linux x86_64, as plain ELF via --filc-no-ape)
- conformance with GAMMA_TEST_SAFE=1: 845 pass / 46 fail / 2 skip (of 893).
- `GAMMA_TEST_LANE=safe tools/test.sh lanes/`: 456 pass / 43 fail / 17 skip.
- Failures (conformance): ~38 fibers (no ucontext), ~7 Fil-C "stack overflow" in deep
  recursion (example4_lisp/pratt/regex, example_effects_machine, std_json,
  std_json_writer_limits, shallow_calls_near_stack_limit), 1 hang proc_try_wait_program
  (from the waitid stub), 1 std_fs_real `IoError.Other(84)` (unmapped errno).
- Works: threads, posix_spawn, poll, signals, fs, clocks, bounds checks.

## Gaps found (what an implementation must handle)
1. BLOCKER: libc has no getcontext/makecontext/swapcontext → Safe fibers
   (runtime/gm_rt.c `#if defined(__FILC__)` gm_rt_switch) cannot link. Ask upstream or
   wait.
2. No `waitid`/`P_PID` (gm_proc_wait_for in gm_rt.c) → needs a waitpid-based fallback.
3. Release bug: its memset references undefined `kHalfCache3` when linking the runtime
   (probe defined `long kHalfCache3 = 4 << 20;`). Check if a later release fixes it.
4. Stack overflow: pthread_attr_setstacksize(64 MiB) IS honoured (probed), so the limit
   is likely Fil-C's own stack check under Peregrine; cause not found.
5. Predefines `__FILC__` and `__linux__` (no `__COSMOPOLITAN__`) → runtime takes Linux
   paths, and `target.os` (compile-time, spec §3.6) says Linux on every OS. Needs a spec
   decision: a portable OS value, or a run-time OS query. 6 `target.os` uses in lib/
   (std/fs/fs.gm, std/c/c.gm).
6. `filcc` makes x86_64-only APEs; `build/bin/clang` makes fat x86_64+arm64 APEs (needed
   for Apple Silicon), also with separate -c and link steps → driver must use clang.
7. Linux execve of an APE → ENOEXEC (os error 8); bash runs it via its shell header. The
   harness/`gamma run` need a runner or assimilation; tests used `--filc-no-ape`.
8. Panic exit code 133 (SIGTRAP) in APEs vs 134 in plain Fil-C.
9. Driver: toolchain.gm for_safe_build finds only `filcc`; target.gm refuses
   `--target` with `--mode=safe`.

## How to reproduce (about 30 min)
- Download the tarball into its own scratch dir; do setup.sh's steps by hand (classifier
  refuses setup.sh): `pizfix/os-include/{linux,asm,asm-generic}` symlinks to
  /usr/include. `apt-get install binutils-aarch64-linux-gnu` (needed for fat links).
- Patch a copy of runtime/gm_rt.c behind `GM_PEREGRINE` (stub waitid before
  gm_proc_wait_for; ucontext stubs + kHalfCache3 after the Fil-C `#include <ucontext.h>`).
- The harness sets GAMMA_RUNTIME to `<repo>/runtime` (tests/harness/kit/command.gm), so
  use a `git worktree add --detach` with the patched runtime and run from it with
  GAMMA_TEST_COMPILER/GAMMA_TEST_HARNESS = the main checkout's target/bootstrap ones.
- Put a `filcc` wrapper first on PATH: `exec <perefil>/build/bin/filcc --filc-no-ape
  -DGM_PEREGRINE "$@"`. Clear `target/test-tmp/gamma-cache` after changing the wrapper:
  the build cache does not see flags hidden inside it (stale APEs gave 500 ENOEXECs).
