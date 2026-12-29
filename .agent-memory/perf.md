# Performance: Baselines, Wins & Dead Ends

Always measure before and after. Never time while another build or test runs in parallel.

## Measurement protocol
- **Check removal floors:** `tests/lir/floors.txt` holds checks left and checks left in loops
  per example/bench program (`gamma check --notes`); `lir/floors` fails on a rise, and
  `BLESS=1 tools/test.sh lir/` rewrites it after an improvement.
- **Compiler speed:** wall time is ±5–30% noisy on shared VMs; compare `callgrind` `Ir`
  (`docs/contributing.md` "Profiling the compiler"). Do NOT set `CFLAGS` or wrap `CC` when
  measuring Debug builds (wrapping `CC` disables gcc detection and `GCC_DEBUG_PASSES`,
  inflating `Ir` by +10–24%).
- **Runtime / Benchmarks Game:** best of 3 runs (`RUNS=3`) on a quiet machine, comparing all
  languages with identical `-march=ivybridge` (`CFLAGS=-march=ivybridge gamma build --mode=fast`).
  Always verify output MD5 matches the C reference.

## Compiler & VM lessons (kept vs dropped)
- **Kept:**
  - Debug mode uses `gcc -Og` + `GCC_DEBUG_PASSES` (`-finline-functions-called-once`,
    `-ftree-bit-ccp`, `-fif-conversion`). Checked uses Clang `-O2`; Fast uses Clang `-O3
    -fomit-frame-pointer`. All modes pass `-fno-math-errno`, `-fno-stack-protector`,
    `-fno-strict-aliasing`, `-fwrapv`, `-ffp-contract=off`.
  - ThinLTO (`-flto=thin -fuse-ld=lld`) on multi-unit Clang Checked/Fast builds.
  - Shared template bodies for `@write` (compiler C size −13%); statement-run C blocks &
    outlining (`GM_LONG_FN` `optnone,noinline` above 4,000 names prevents Clang ≥19 cubic
    compile times; clang-19 `-O2` on an `.abs()` chain: 2,000 names 0.27 s, 3,000 0.6 s,
    4,000 1.2 s, 6,000 2.4 s, so 4,000 costs ~1 s worst case).
  - Copy elision on blob structs (GCC 13 defeats SRA on `memcpy`-read byte-array structs, so
    avoid extra copy temporaries); in-place result construction.
  - Core `index_of` on 1-byte types uses 32-byte `#simd` scanning.
  - Masks of >= 16 lanes as bits under `GM_MASK_BITS` (x86 SSE2): `pmovmskb` of
    `-bytes` per 16 lanes (`cgen/vector.gm` `vec_mask_bits`). Clang folds `-(cmp & 1)` back to
    the compare, so a fresh mask is `vpcmpeqb` + `vpmovmskb`. 32-lane `lanes_eq().first()`
    scan of 64 MB ×40: 580 -> 170 ms (= the `llvm` branch); `revcomp` 100 MB 57 -> 44 ms.
    GCC gains nothing here (2.3-2.7 s on the same scan: its cost is the blob `memcpy`s).
  - Direct wrapping arithmetic `(c)((u)a op (u)b)` in Fast mode (avoids `__builtin_*_overflow`
    and `unsigned __int128` shift casts).
  - Unrolled vector `.reduce_sum()` (≤ 16 lanes) and `.sqrt()` (`f32`/`f64`); 2-instruction
    SSSE3 `vec.swizzle` (`vpaddusb` + `vpshufb`).
  - Immutable `static const` data emission in `cgen/consts.gm` + skipping `GM_PTR_UNTAG` on
    plain indirect calls in `cgen/calls.gm` -> enables C compilers to constant-fold and
    devirtualize `AllocVtable` (`ARENA.alloc` inlines `chunk_alloc` straight into callers).
  - Single-handler `with` specialization for both handler literals and `handler E for T`
    declarations (`with &a`) + `may_unwind_spec` eliding `gm_unw` checks when clauses cannot exit.
  - `HashMap` (`lib/core/map.gm`): control bytes after the slots, 16 compared at once with `#simd`.
    1M `u64`: put 104 -> 63 ms, hit 30 -> 24, miss 44 -> 11; k-nucleotide -8%. The tag comes from a
    multiplicative mix, as user hashes may leave the top bits 0. 8-slot tables are padded with
    `EMPTY` (reserving a tag value cost 7% in k-nucleotide). `entry` finds, then looks for a vacant
    slot: one merged probe was slower. `grow_raw` counts each group's entries in its last byte: a
    vector load right after a byte store into the group stalls (1000 `u32` put + get 21 -> 14 us;
    0.7.0: 12.7; 100k puts 19.5 -> 15 ns). Costs: gcc Debug puts/hits ~1.5x, tiny throwaway maps +25%.
  - Small-block heap (`rt_heap.c`, <= 256 B, not Debug/ASan): spans owned by a thread, remote frees
    through the owner's mailbox. `tree` 64 -> 22 ms, 4 threads 133 -> 55 ms. Central lists under a
    lock were 2x slower than malloc with 4 threads.
  - `lir/versions.gm` (Checked through C only): loop copies without checks. Checked `matmul` 61 -> 17 ms
    (= Fast); the compiler: +0.4% size, +3-5% build CPU, same speed. Native gains nothing (its
    vectorizer tests the same itself). `kernels` Checked: `blur` 28 -> 4.3, `life` 72 -> 48, `floyd` 30 -> 23, rest same.
  - Compiler, on 0.7.0's own source (`Ir`, 0.7.0 -> now): `check` 2.41 -> 2.53 G, `lint` 3.83 -> 4.10,
    `--emit-c` 8.89 -> 9.20 at 2.1 GB peak. Values pending in the dead-value check are held in one
    copy of the state (`dv_deliver`), lists without a versioned loop are kept (`loops_in`).
  - `@crc32_blocks`/`@sha256_blocks` (`rt_hash.c`, CPU detected): `suite` crc 48.7 -> 2.1 ms,
    sha 101 -> 16 ms (unroll the rounds by pragma: 22 -> 16.5).
  - `sort` (`slice.gm` `quicksort`, elements <= 64 B): 500k `u64` 48 -> 9.5 ms (Rust 8.8), 200k strings
    41 -> 16. Inlined `<` alone gives 38, the algorithm with a closure 20. Insertion up to 10: 7 is
    better for words, 16 for strings and bytes. The scratch is filled with `s[0]` once per call.
    `merge_halves` is the one step that loses elements if `<` is inconsistent; its last test
    undoes that (without it `sort_kinds` fails for NaN).
  - Integer formatting by digit pairs, backwards from the end: `write("{}\n", u64)` -30%.
  - `std/big` text in halves (split > 40 limbs / 40 chunks): 477k digits `to_string`
    1,574 -> 445 ms, `parse` 190 -> 46 ms (Fast). Dropped `Int.alloc` (the list has it).
  - `compiler/bigint` wraps `std/big`: `gamma check compiler` +0.25% Ir, peak RSS -0.3%
    (with the slot change); before dropping `Int.alloc` it was +1.2% Ir, +7% RSS.
  - Interp/eval stack-depth checks read `sema.stack_position()` (runtime frame address)
    instead of `&marker` on a local: an addressed local in `vm_call`/`enter` forced the frame
    into memory. `gamma run --backend=interp` of recursive `fib(22)`: 121.7M -> 61.6M `Ir`
    (fib(31) 0.40 s -> 0.145 s); `check` of deep comptime recursion −5% `Ir`.
  - Interp in-loop calls on fibers / with threads (`vm_enter_fast`: fiber budget in
    `CallRec.cost`, thread turn counted inline): `--backend=interp` binarytrees 12 1.16 ->
    0.38 s, fannkuch 8 0.68 -> 0.33 s, spectralnorm 150 0.43 -> 0.26 s. Float `#simd` binops
    via `ops.float_lanes` (nbody 50k 0.77 -> 0.28 s; `vm_gen` dispatch is the rest).
  - Interp `IntToF`/`CvtIF` (int 8-64 bits -> `f64` without `vm_builtin`): scalar float loop
    1.44 -> 0.36 s, montecarlo 1.70 -> 1.56 s. A baseline x86-64 JIT prototype (not merged)
    gave 1.01x on 5 Benchmarks Game
    programs, 1.51x on scalar loops: time is in `vm_gen`/builtins/`vm_free`, not dispatch.
    Give hot builtins `Bc` fast forms first; revisit a JIT only with register allocation.
  - `source.add` line starts via SIMD `index_of` + 32-byte ASCII OR: `check compiler`
    2,632M -> 2,577M `Ir`. Remaining front-end profile is flat: `regrow_raw` 5.5% (~1.3M
    first allocations of small lists, ~105 Ir each, mostly checked-mode overhead), lexer ~8%.
  - Cold self-build: 443 units, ~150 s of clang CPU (biggest unit 2.2 s), 44 s wall on 4
    cores; the fixed 50 KB runtime header costs ~22 ms/unit, so splitting is not the cost.
  - Package checksums cover only the dirs a program uses (`pkg/resolve.gm` `verify`):
    `gamma check` of an app using a 400 KB `subdir` package of a 174 MB repo 0.96 -> 0.02 s
    (the old whole-checkout rehash ran on every command). Initial fetch still mirrors the
    whole repo (all refs, full history).
- **Measured and dropped (do not re-try without new evidence):**
  - A direct path for `{}` of an integer in `@write` (no descriptor, no `gm_format_view`): at best
    -18% on a program that only formats integers, for a change in every back end.
  - Keeping `vm_run` un-outlined (`LONG_BODY` 1,000,000): interp spectralnorm 1000 5.43 ->
    5.31 s (-2%), fannkuch 9 and binarytrees 15 within noise.
  - Frame `memset` in interp; constants-as-immediates in VM; nested helper outlining;
    `#simd` deflate in `std/compress`; `rsqrt` via `vsqrtps + vdivps + Newton` in `n-body`
    (slower than direct `vsqrtpd + vdivpd` without hardware `_mm_rsqrt_ps`).
  - Whole-program effect-escape analysis (drop `gm_unw` tests after calls whose effects no
    exiting handler can reach; the `llvm` branch's `spec.gm`): an unsound upper bound
    (every all-`fn`-op effect treated as non-unwinding) was within noise on all 10
    benchmarks and on `gamma check compiler`.
  - Direct LLVM IR back end (`llvm` branch, unmerged reference): ~1.02× geomean over Clang C
    with LLVM 20, 1-5% on spot checks with LLVM 18; miscompiles 16 conformance tests in
    Checked/Fast (C struct returns, `!invariant.load` on mutable handler fields).
  - PGO of the `gamma` binary (Clang 18 `-fprofile-instr-generate`/`-use`, ThinLTO, Fast;
    trained on check/emit-c/fmt/lint of `compiler` plus interp benchmarks; needs
    `libclang-rt-18-dev`): 15 alternating runs gave medians 1.007 (`check compiler`), 1.012
    (`check tests/harness`), 1.011 (interp spectralnorm), i.e. noise; `Ir` −2%, but
    conditional mispredicts +18%. Not adopted.

## Benchmarks Game baseline (2-core Xeon 2.30 GHz Haswell, `-march=ivybridge`, best of 3)
Compilers: Gamma (Clang 18.1 `-O3`), C (GCC 13.3 `-O3`), C++ (G++ 13.3 `-O3`), Rust (`rustc`
1.100 `--release`). Full details in `bench/game/README.md`.

| Benchmark | Gamma | C | C++ | Rust | vs C | vs C++ | vs Rust |
|---|---:|---:|---:|---:|---:|---:|---:|
| n-body (50M) | 2.60 s | 2.86 s (#9) | 2.82 s (#0) | 2.74 s (#9) | 0.91× | 0.92× | 0.95× |
| spectral-norm (5500) | 1.07 s | 2.15 s (#6) | 2.00 s (#6) | 1.35 s (#6) | 0.50× | 0.53× | 0.79× |
| mandelbrot (16000) | 3.19 s | 3.94 s (#6) | 3.23 s (#4) | 3.21 s (#7) | 0.81× | 0.99× | 0.99× |
| fannkuch-redux (12) | 9.78 s | 6.25 s (#6) | 14.74 s (#6) | 13.32 s (#6) | 1.57× | 0.66× | 0.73× |
| fasta (25M) | 0.95 s | 0.97 s (#3) | 0.95 s (#9) | 0.95 s (#7) | 0.98× | 1.00× | 1.00× |
| revcomp (100M) | 0.99 s | 0.79 s (#7) | 0.97 s (#2) | 0.72 s (#2) | 1.26× | 1.02× | 1.37× |
| k-nucleotide (25M) | 5.41 s | 7.75 s (#1) | 3.93 s (#2) | 5.54 s (#7) | 0.70× | 1.38× | 0.98× |
| binary-trees (21) | 2.84 s | 3.38 s (#2) | 2.91 s (#7) | 3.22 s (#5) | 0.84× | 0.98× | 0.88× |
| pidigits (10000, `std/big`) | 1.25 s | 0.86 s (#1) | 1.01 s (#4) | 0.66 s (#4) | 1.45× | 1.24× | 1.87× |
| regex-redux (5M, `std/regex`) | 2.09 s | 1.92 s (#5) | 2.08 s (#2) | 1.77 s (#7) | 1.09× | 1.00× | 1.18× |
| **Geomean (8 self-contained)** | — | — | — | — | **0.90×** | **0.90×** | **0.95×** |
| **Geomean (all 10)** | — | — | — | — | **0.96×** | **0.94×** | **1.04×** |

## Native back end vs Clang 18 C (`--mode=fast`, SSE2 both, 4-core Xeon 2.1 GHz, loaded host, CPU time)
- Run time: revcomp 0.45, fannkuch 0.84, most others 0.95-1.1, knucleotide 1.13, binarytrees 1.27; geomean 0.95x.
- Handler clones: binarytrees 2.0 -> 1.5x, distinct-address folding + `#cold` arena refill -> 1.3x.
  Cloning everything that reaches a perform made the compiler 15.7 instead of 9.9 MB and no
  faster: hence `performs_soon`. `AddC`/`SubB`: pidigits 2.1 -> 0.95x (pairing `mul` alone: little).
  `INLINE_SIZE` 40 instead of 32: +6% size, no gain.
- Build: ten benchmarks + hello 8.5x less CPU (0.07-0.13 s vs 0.22-3.2 s); Debug vs `gcc -Og`,
  cold unit cache, 8.4x. The compiler: 285 s of clang CPU vs 7 s; 9.8 vs 12.7 MB; `check compiler`
  0.80 vs 0.64 s. RSS building the compiler: 1.27 GB Fast, 1.55 GB Debug (0.67 for `check`); was 2.23.
- What moved run time (2.59x before): inlining callees-first with 3 rounds (the most), whole
  SSE registers for `#simd`, constant aggregates as static data, following decided branches in
  one pass, 16-byte moves in one piece (two 8-byte ones stall store forwarding: mandelbrot
  2.4x), no stack check in leaves.
- Optimizer round 2 (`bench/kernels.gm`, geomean vs Clang `-O3`): 1.51 -> vectors/LICM/loops tested at
  the end 1.19 -> switches, bools 1.17 -> tail calls to loops, no stack probe unless checked 1.15 ->
  register hints, loop alignment 1.13 -> carried loads 1.12 (`levenshtein` 2.0 -> 1.0) -> copies for function
  values 1.08 (`std_sort` 1.31 -> 0.79) -> byte vectors 1.05. -> flattened rounds (conditional stores, wide
  sums, min/max, early exits, checked lanes) 0.995 (`floyd` 1.51 -> 0.53). Checked 1.32 -> 1.09 ->
  0.92 (`blur` 48 -> 5 ms, `floyd` 34 -> 9; Clang cannot vectorize checked loops). Benchmarks Game
  0.98 -> 0.95. Compiler: `check` -15%, its native build +6%, size +9%. Worst left: `words` 1.5,
  `shapes` 1.37, `fib` 1.23, `matmul`/`particles` 1.13, `life` 1.12.
- Dropped: folding loads into more x86-64 operands (no gain); e-graphs (Cranelift reports ~2% run time
  for 7-8% build time). Cloning for function arguments together with inlining follows Ayers et al. 1997.

## Native Safe mode (`--mode=safe` vs `--mode=checked`, Clang `-O2`, median of 3)
- Native back end vs C (Clang), both Safe: `nbody` 1.0×, `fannkuchredux` 0.8×, `binarytrees` 0.85×,
  `spectralnorm` 1.6×, `pidigits` 2.0×; the compiler built so checks itself in 4.1 s (C 3.8 s) and
  builds in 19 s of CPU (C > 600 s). Calling the runtime for each check instead: `spectralnorm` 5.6×,
  `pidigits` 4.5×, compiler 7.4 s, half the code size. Inline 64-bit case of checked 128-bit
  multiplication: Checked `pidigits` 1.25 to 0.40 s.
- `nbody` (5M) 0.98×, `mandelbrot` (3000) 1.05×, `fannkuchredux` (10) 1.0×, `fasta` (2.5M)
  1.0–1.1×, `spectralnorm` (1500–3000) 1.7–1.9× (was 2.7×), `binarytrees` (15) 13–21× (was
  ~60×, first 650×).
- What helped `binarytrees`: lists of 512 table slots per thread handed over in O(1) under the
  global lock (it was the main cost), pieces of arena chunks instead of a `malloc` block each,
  shadow room inside small blocks. One malloc arena: 5× slower.
- What helped `spectralnorm`: views (bounds kept in locals between polls). No gain: opening
  views before loops, trap-only slow paths. `preserve_all` slow paths are wrong with AVX
  callers; `preserve_most` is right (`GM_SAFE_COLD`).
- gcc: a `#simd` value whose C struct has only `T a[N]` is split into N scalars (SRA), written
  one by one and read back as a vector: a failed store forward each time. A union with a
  vector member (`make_typed`) fixed it: gcc `spectralnorm` 3000 Safe 1.90 to 0.61 s, `nbody` 10M
  Checked 1.83 to 0.78 s, Fast 1.62 to 1.01 s; Clang unchanged.
- The access checks must be `always_inline` (`GM_SAFE_ACCESS`): when they grew by one test,
  Clang stopped inlining them in functions with many accesses (`spectralnorm` 0.4 s to 1.0 s
  of CPU). Forcing only `check_r`/`check_w` is worse than nothing; force the load and store
  helpers too.
