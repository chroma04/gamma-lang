# Pitfalls & Verification Recipes

Current operational traps only. Delete entries once fixed or obsolete.

## Build & test traps
- **Stale compiler binary:** `target/bootstrap/gamma` is the last built compiler until rebuilt
  (`tools/test.sh` or `gamma build compiler -o target/scratch/gamma`). A compiler fix does
  not take effect in `gamma check` before rebuilding.
- **No concurrent edits during bootstrap/selfhost:** never edit `compiler/`, `lib/`, or
  `runtime/` while `bootstrap/build.sh` or `selfhost` runs (stage 1 and stage 2 would see
  different trees and fail fixed-point verification).
- **Compiler path auto-discovery:** a binary at `target/<dir>/gamma` automatically finds the
  checkout's `lib/` and `runtime/`; binaries elsewhere need absolute `GAMMA_STD`/`GAMMA_RUNTIME`.
- **`bootstrap/build.sh` overwrites `target/bootstrap/gamma0`** (the seed's compiler, no native back
  end): keep a baseline compiler under another name. Two harness runs at once need their own
  `GAMMA_TEST_TMPDIR` each.
- **Native back end bugs:** compare `--backend=c`; `GAMMA_NATIVE_CHECK=1` names the pass that
  broke a function's form, `GAMMA_NATIVE_DUMP=TEXT` prints it after each pass. Fast self-build
  twice (`selfhost/the_native*`) finds more than small tests. For a quick dev loop build the
  compiler natively: `gamma build compiler --backend=native --mode=fast` (~7 s).
- **Native AArch64 on an x86-64 host:** `GAMMA_TEST_LANE=aarch64-native[-debug]`, difftest
  `--cc native-aarch64` (`--mode checked` is what tests the optimizer: run thousands of seeds); wrap `qemu-aarch64` in `timeout` (a miscompiled program can hang it);
  debug with `qemu-aarch64 -g PORT` + `gdb-multiarch`.
- **Native Windows on Linux:** `GAMMA_TEST_LANE=windows-native[-debug|-safe]`, difftest
  `--cc native-windows`. Wine 9 aborts ("free(): invalid pointer") if `TMPDIR` is set. TLS variables
  must be in a section named exactly `.tls$` (`.tls$x` sorts past the template's end). MinGW GCC 13
  miscompiles `__builtin_*_overflow` into an `__int128` out-pointer that aliases: use a local.
- **Native ARM64 Windows on Linux:** `CC=tools/zig-cc-windows-arm64.sh` links, nothing runs it. What
  works: a compiler patched to use the Windows rules for AArch64 Linux, and a script as `CC` that turns
  the COFF object into ELF (`x18` loads become `mrs tpidr_el0`, SECREL becomes TPREL) for qemu; only
  variadic calls of libc differ. A second script compared each unwind code with its instruction.
- **Native WASI:** `GAMMA_TEST_LANE=wasi-native[-debug|-safe]`, difftest `--cc native-wasi`. `ulimit -v`
  breaks Wasmtime. A body made with `new_body` needs `returns(…)`, else its type has no result and only an indirect call traps. A call with a wrong type is `unreachable` or a `signature_mismatch` warning, which
  the link makes fatal; to test `dispatch` (irreducible graphs, rare), make `run` call it always.
- **DWARF for Wasm:** Binaryen 108 indexes `.debug_abbrev` by code number (keep `abbrev_table` in enum
  order, else `wasm-opt` aborts). Debug it with `lldb -o 'settings set plugin.jit-loader.gdb.enable on'`.
- **Test a new emitter with a Checked compiler:** a `--mode=fast` one hides its own index errors, which
  then only CI's random programs find.
- **Native macOS on Linux:** nothing runs Mach-O here, but `zig cc -target aarch64-macos` (as `CC`)
  links, `ld64.lld` + `dsymutil` (LLVM) check debug information, and a script that turns the Mach-O
  object into ELF (same relocations, `_` dropped, TLV descriptions by a C shim) runs the conformance
  tests against the Linux runtime. `clang --target=arm64-apple-macos11` compiles C to compare calls.
- **Fast re-run without rebuild:** `GAMMA_TEST_COMPILER=target/bootstrap/gamma
  GAMMA_TEST_HARNESS=target/bootstrap/harness tools/test.sh PREFIX`.
- **Downstream `gammac` consumers:** removing/changing a `pub` in `compiler/` can break
  `tests/harness`, `fuzz/*.gm`, `web/gen`, `web/play`—check them (`gamma test web/gen`).
- **Markdown tables:** a `|` inside code in a table row must be written `\|` (cells split
  before code spans, on GitHub too); `target/web/sitegen --out DIR` fails with `file:line`.
- **Std linting:** `gamma lint lib/std` fails (no `.gm` at root); lint per module directory
  (`gamma lint lib/std/arena`).
- **Skipped/uncovered suites:**
  - After Safe codegen or runtime changes (`cgen/safe*`, scopes, unwinding, `rt_safe.c`), run with
    gcc and clang `GAMMA_TEST_LANE=safe tools/test.sh lanes/`, `GAMMA_TEST_SAFE=1 tools/test.sh
    conformance/ native_build/` and `proofs/compare.sh`: each finds different mistakes.
  - `tools/test.sh` runs native code only as Debug builds: also run the lanes `native` and
    `native-safe` (20 s each) after adding conformance tests or changing `lib/core`; the optimizer
    sees new shapes there. Literals over 32 bits in a `usize` fail the `arm`, `riscv32` and `wasi` lanes:
    `gamma check --target=wasm32-wasi TEST.gm` finds them here.
  - `tools/test.sh` does NOT run `tools/difftest` or `bench/`. After syntax or std changes,
    run `gamma check bench/game/*.gm` and `difftest` (300 seeds).
  - `//! stage: lex` and `//! stage: parse` conformance tests are never type-checked, so
    they keep passing when a semantic change makes them wrong: then `gamma check` copies of
    them and grep the non-"unknown name" errors.
  - `pkg/archive_subdirectories_add_and_bad_archives` fails in the cloud container only:
    its `tar` is wrapped to unpack a link that leaves the directory as a plain file. CI passes.
- **Seed refresh order:** commit `compiler/` + `lib/` + `runtime/` first, run
  `tools/refresh-seed.sh`, then `bootstrap/build.sh` BEFORE `bootstrap/verify.sh` (using an
  old `gamma0` reports every unit as differing). Adding a new intrinsic/feature used by
  `lib/core` or `compiler/` requires two commits: add support + refresh seed first, use it
  second. When both sides of a merge refreshed the seed, take one side's whole and refresh.
- **Never `pkill -f` with a pattern in your own shell command** (kills your own shell, exit 144).
- **Runtime `gm_` names:** `sema/runtime_names.gm` must list every `gm_` identifier of
  `runtime/*.{c,h}` (`invariants` suite): reserved ones in `RUNTIME_NAMES`, the ones the
  compiler binds as foreign members (`gm_stack_position`, `gm_proc_fork`, ...) in
  `RUNTIME_FOREIGN`. Moving a bound name into `RUNTIME_NAMES` makes stage 2 reject the
  compiler's own `foreign` block; if a rebuild breaks that way, build with an older `gamma`.

## Cross-platform & C compiler traps
- **GCC 16 forwprop ICE:** a load through a pointer `(const uint8_t *)c + n` read from a
  `static const` initializer segfaults cc1 at -O1+ (MinGW CI's gcc 16.2; Linux too).
  `reloc_const_expr` (`cgen/consts.gm`) writes `&c[k]` / `&c[0].fN[k]` instead; a
  `(uintptr_t)` form avoids the ICE but GCC then drops the referenced object (link error).
  Reproduce with only `cc1` from the `cpp-16-x86-64-linux-gnu` deb: preprocess with gcc 13
  (`-U__GNUC__ -D__GNUC__=16` if headers branch on it), run `cc1 -quiet x.i -O2 -std=gnu11`.
- **Always test `CC=clang` before pushing `cgen/` changes.** Clang rejects `(T){0}` on empty
  structs (use `(T){}`) and strict escapes in `_Static_assert`.
- **C compiler bugs/UB worked around:** gcc 15.2/15.3/16.2 `-O1` RTL if-conversion turns
  `if (__builtin_sub_overflow(x, 1u, &r)) r = x;` (x in memory) into a no-op `cmovnc`;
  cgen writes unsigned sub as `r = a - b; o = r > a` (repro: 10-line C, `-fno-if-conversion`
  fixes it; not yet reported upstream). Calls through `^fn` re-typed via union are UB in C:
  Clang devirtualizes and uses the callee's IR signature (sret result becomes poison), so
  tests of such calls must `@black_box` the pointer.
- **GCC 15/16 without root apt:** `dpkg-deb -x` the `gcc-15`, `cpp-15`, `*-x86-64-linux-gnu`,
  `gcc-15-base`, `libgcc-15-dev` debs from `archive.ubuntu.com/ubuntu/pool/main/g/gcc-15/`
  (cc1 needs only glibc 2.38) plus binutils 2.45 debs (gcc 15 emits `.base64`, which noble's
  `as` rejects); wrap as `gcc-15 -B<dir with as/ld wrappers>`. The index page 403s
  intermittently; retry.
- **`when @target.os` branches on other targets:** not checked on Linux unless you pass
  `--target=x86_64-w64-mingw32`, `aarch64-linux-gnu`, `s390x-linux-gnu`, `wasm32-wasi`.
  `when ... { return a }` followed by `return b` triggers "unreachable code" on the matched
  target—always use `else`.
- **AArch64:** GCC without stack protector puts frame record at frame bottom (`GM_STACK_CHECK`
  handles via `#if`); Clang lowers signed `__int128` mul-overflow to `__muloti4` (missing in
  libgcc; cgen uses `gm_mul_ovf_i128` and runtime defines weak fallback, only under clang).
  Unsigned `__int128` `__builtin_mul_overflow` at `-Og` also calls it, so `build.sh` gives
  gamma0 `CC=$cc`: a clang-built changed unit linked with gcc-built seed objects lacked it.
- **WASI (`wasm32-wasi`):** frames/locals are only 4-byte aligned (don't cast local `[N]i32`
  to `[^]u64`). Wasmtime needs `--dir=.` and `-W max-wasm-stack=268435456`. `cgen/wasi.gm`
  passes `--one-caller-inline-max-function-size=20` to `wasm-opt` because Binaryen's
  unlimited default (`-1`) inlines large single-caller asyncified functions into recursive
  callers, bloating every Wasm frame.
- **32-bit bare metal (thumbv7em, riscv32):** only clang, with `-fforce-enable-int128`
  (added by `with_int128`); gcc has no `__int128` there. LLVM inlines i128 div on Arm but
  calls `__udivti3`/`__divti3` on rv32; conversions call `__floattidf`/`__fixdfti` on both
  (runtime's weak copies). Link with the GNU cross `libgcc` (`-print-libgcc-file-name`).
  QEMU Arm semihosting writes to stderr unless given `-chardev stdio,id=out
  -semihosting-config enable=on,chardev=out -serial none`. i386 is refused (u64 align 4).
  Add `-accel tcg,one-insn-per-tb=on` where an interrupt must land inside a sequence.
- **Hosted 32-bit Linux:** glibc 32-bit needs `_FILE_OFFSET_BITS`/`_TIME_BITS` 64 (qemu's inode
  numbers give `EOVERFLOW`); Thumb function addresses have bit 0 set (`gm_fn_tag`).
- **C heap in Safe (`rt_safe_heap.c`):** referring to `__libc_malloc` pulls glibc's strong
  `malloc`/`free` into a static link while ours stay for the rest: hence `gm_ch_ours`. Test
  gcc, musl-gcc, each also `CFLAGS=-static`, and MinGW under wine with a clean environment
  (`env -i HOME=/tmp/wh PATH=$PATH WINEDEBUG=-all wine x.exe`).
- **Native Safe mode (`GM_SAFE`):** never call `gm_safe_cap_new()` while holding
  `gm_rt_acquire()` (spinlock self-deadlock). Between a check and the access it covers there
  must be no poll, system or foreign call (reclamation, top of `rt_safe.c`); a system call
  that may wait goes between `gm_safe_sys_begin/end`. A pointer from C one past the end of an
  object is ambiguous (Clang packs `.rodata` strings back to back): prefer the object it is
  inside. Locals named `<...>` in the LIR are temporaries: they end with the innermost loop iteration,
  never with their block. Views (`cgen/safe_views.gm`) must be forgotten wherever memory may be
  reclaimed: a new op that calls, waits or polls goes in `safe_builtin_waits`/`safe_quiet`.
  Runtime code calls libc's allocator as `GM_LIBC(malloc)`, never `malloc` (the C heap map
  would record it).
  In `TyKind.Ptr/ManyPtr/Slice`, the bool field is `is_const` (not `mut`). `@asm` rejects
  pointer operands. Test with `etc` too: `GAMMA_TEST_FLAGS=--mode=safe etc/tools/test.sh`.
- **Windows:** cannot rename over an open executable/object (content-keyed caches use
  `keep_or_rename`). `GM_RT_PROGRAM` excludes `<windows.h>` from split units (kept Windows
  CI ~8× faster).

## Codegen & runtime invariants
- `&CONST` is a place (`static const gm_c*`); never copy it on address-of.
- Shared defer ladders must save and clear `gm_unw` before running defers.
- Debug keeps all locals/large temps in one frame struct: split hot recursive functions into
  a thin dispatcher + `#noinline` cold arms.
- Debug `memset`s heap allocations to `0xAA`: allocate huge lazy buffers (`ROOT_STACK`,
  interp `host_stack`) via libc `calloc`.
- `parts.data` lines must be single-line declarations (no embedded `\n`) for `units.gm`.

## Verification recipes
- **Difftest:** `gamma build tools/difftest -o target/difftest && GAMMA_STD=$PWD/lib/std
  GAMMA_RUNTIME=$PWD/runtime target/difftest --gamma target/bootstrap/gamma --start 0
  --count 300 --cc gcc,clang`.
  Its `interp` configuration runs with `GAMMA_KEEP_CHECKS=1` (no check removal) as the
  reference; a disagreement with `interp-elided` means `lir/checks.gm` removed a needed check
  (a `.Le` made strict in `checks.gm` is caught within ~200 seeds).
- **Seeded interpreter:** `gamma run|test --backend=interp --seed=N` varies thread turns and
  cuts I/O short. `thread_blocking_fs`, `std_fs_real` and `std_process` read or write once on
  purpose and differ under a seed; the `cli/seed_*` tests list programs that must not.
- **UBSan lane:** `GAMMA_TEST_LANE=ubsan tools/test.sh lanes/`.
- **Lean (`proofs/`):** put only links to `lean`, `leanc`, `lake` on `PATH`; the toolchain's
  `bin` has a `clang` without headers that hides the system's. Release: `lean4` GitHub assets
  (`.tar.zst`), version in `proofs/lean-toolchain`.
- **TLC (`proofs/reclaim/`):** states grow about 10x per extra operation or thread; keep each case of
  `check.sh` under ~400k states. `tla2tools.jar` v1.7.4, pinned by hash in `ci.yml`.
- **ASan lane:** `GAMMA_TEST_LANE=asan CC=gcc|clang tools/test.sh lanes/` (release.yml only;
  Clang needs `libclang-rt-18-dev` locally). Fiber switches are annotated in `rt_fibers.c`
  (`gm_asan_*`). Ubuntu's libasan defaults to `detect_stack_use_after_return=1`: a fiber's
  fake stack is unmapped when it finishes, so a read of a finished fiber's frame is a SEGV,
  not a report. LSan only scans the running stack's bounds, so exiting on a fiber reports
  false leaks (`gm_trap_bytes` uses `_exit` under `GM_ASAN`).
  The same fake stack holds every local whose address is taken, so never measure stack depth
  with `(&local).addr()` in Gamma: use `sema.stack_position()` (`gm_stack_position`).
- **Sanitized compiler:** `CC=gcc CFLAGS="$ASAN -fno-sanitize-address-use-after-scope"
  LDFLAGS=$ASAN gamma build compiler -o target/asan/gamma` (~2 min; the default `cc` here is
  Clang without its ASan runtime unless `libclang-rt-18-dev` is installed; gcc's scope
  checks re-unpoison `vm_run`'s 1.4 KB frame at every jump target, ~6x slower), then
  `GAMMA_TEST_COMPILER=$PWD/target/asan/gamma ASAN_OPTIONS=detect_leaks=0:allocator_may_return_null=1
  tools/test.sh conformance/` (~10 min on 2 threads; release.yml runs it).
- **Cross lanes:** `GAMMA_TEST_LANE=aarch64` or `s390x` (needs `gcc-<arch>-linux-gnu qemu-user`).
- **Tree-sitter (`editors/tree-sitter-gamma`):** `npm ci && npx tree-sitter generate` (~50 s).
  Prefer static `prec` over `prec.dynamic` + `conflicts` to prevent GLR state blowup. Emacs
  tests need ABI 14: `npx tree-sitter generate --abi 14`. After regenerating, bump `rev` in
  `editors/zed/extension.toml` to the pushed grammar commit (`check-queries.sh` enforces it).
- **Compare interp vs C output:** use `printf '%s\n'`, never `echo` (dash `echo` expands `\n`).
- **Windows without a Windows host:** `apt-get install wine wine64 gcc-mingw-w64-x86-64`, build
  `gamma build compiler --target=x86_64-w64-mingw32 -o gamma.exe`, run it with `env -i HOME=…
  WINEPREFIX=… WINEDEBUG=-all wine gamma.exe check …` (Wine aborts with the session's whole
  environment). Set `GAMMA_STD` with `\` (as CI's harness does): `/` alone hides path bugs.
