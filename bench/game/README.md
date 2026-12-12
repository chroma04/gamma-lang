# The Computer Language Benchmarks Game in Gamma

The ten problems of the [Benchmarks Game](https://benchmarksgame-team.pages.debian.net/benchmarksgame/),
implemented in idiomatic Gamma and measured against the top C (`gcc`), C++ (`g++`), and Rust
(`rustc`) entries from the 25.03 Benchmarks Game archive. Every program follows the problem's
rules, uses the same algorithms, produces byte-identical output, and uses all available cores
where the reference programs do.

| Program | Problem | Run as |
|---|---|---|
| `nbody.gm` | n-body simulation of the Jovian planets | `./nbody 50000000` |
| `spectralnorm.gm` | spectral norm of an infinite matrix | `./spectralnorm 5500` |
| `mandelbrot.gm` | Mandelbrot set as a PBM bitmap | `./mandelbrot 16000 > out.pbm` |
| `fannkuchredux.gm` | pancake flips over all permutations | `./fannkuchredux 12` |
| `fasta.gm` | random DNA sequences | `./fasta 25000000 > fasta25m.txt` |
| `revcomp.gm` | reverse complement of FASTA sequences | `./revcomp < fasta100m.txt` |
| `knucleotide.gm` | k-nucleotide frequencies in hash tables | `./knucleotide < fasta25m.txt` |
| `binarytrees.gm` | allocating and walking binary trees | `./binarytrees 21` |
| `pidigits.gm` | digits of π with big integers (`std/big`) | `./pidigits 10000` |
| `regexredux.gm` | regular expressions over DNA (`std/regex`) | `./regexredux < fasta5m.txt` |

Build them in Fast mode for the same target ISA the Benchmarks Game uses:

```sh
CFLAGS=-march=ivybridge gamma build --mode=fast bench/game/nbody.gm
```

The inputs of `revcomp`, `k-nucleotide`, and `regex-redux` are outputs of `fasta` at
100,000,000 (1 GB), 25,000,000, and 5,000,000. `data/fasta1000.txt` is the output of
`fasta 1000`. The examples suite runs every program on small inputs (`tests/examples/game_*.run`)
and checks its output against the reference C outputs.

## Results

Wall-clock seconds, best of three runs on a 2-core Intel Xeon at 2.30 GHz (Haswell, Linux
x86-64). All four languages target `-march=ivybridge` (matching the Benchmarks Game site):

- **Gamma**: `CFLAGS=-march=ivybridge gamma build --mode=fast` (Clang 18.1.3 at `-O3 -fomit-frame-pointer`).
- **C**: top `gcc` entries compiled with GCC 13.3.0 (`-O3 -fomit-frame-pointer -march=ivybridge`, plus `-fopenmp`/`-pthread`/`-lgmp`/`-lpcre2-8`/`-lapr-1` as listed on the site).
- **C++**: top `g++` entries compiled with G++ 13.3.0 (`-O3 -fomit-frame-pointer -march=ivybridge`, plus `-fopenmp`/`-pthread`/`-ltbb`/`-lgmp`/`-lboost_regex` as listed).
- **Rust**: top `rustc` entries built with `rustc 1.100.0` (`--release`, `-C target-cpu=ivybridge`).

Ratios are `Gamma / reference` (below `1.00×` means Gamma is faster).

| Benchmark | Gamma | C (gcc) | C++ (g++) | Rust (rustc) | vs C | vs C++ | vs Rust |
|---|---:|---:|---:|---:|---:|---:|---:|
| n-body | **2.60 s** | 2.86 s (#9) | 2.82 s (#0) | 2.74 s (#9) | **0.91×** | **0.92×** | **0.95×** |
| spectral-norm | **1.07 s** | 2.15 s (#6)¹ | 2.00 s (#6) | 1.35 s (#6) | **0.50×** | **0.53×** | **0.79×** |
| mandelbrot | **3.19 s** | 3.94 s (#6) | 3.23 s (#4) | 3.21 s (#7) | **0.81×** | **0.99×** | **0.99×** |
| fannkuch-redux | 9.78 s | 6.25 s (#6) | 14.74 s (#6) | 13.32 s (#6) | 1.57× | **0.66×** | **0.73×** |
| fasta | **0.95 s** | 0.97 s (#3) | 0.95 s (#9)² | 0.95 s (#7)² | **0.98×** | 1.00× | 1.00× |
| reverse-complement | 0.99 s | 0.79 s (#7) | 0.97 s (#2) | 0.72 s (#2) | 1.26× | 1.02× | 1.37× |
| k-nucleotide | 5.41 s | 7.75 s (#1) | 3.93 s (#2) | 5.54 s (#7) | **0.70×** | 1.38× | **0.98×** |
| binary-trees | **2.84 s** | 3.38 s (#2) | 2.91 s (#7) | 3.22 s (#5) | **0.84×** | **0.98×** | **0.88×** |
| pidigits³ | 1.25 s | 0.86 s (#1) | 1.01 s (#4) | 0.66 s (#4) | 1.45× | 1.24× | 1.87× |
| regex-redux³ | 2.09 s | 1.92 s (#5) | 2.08 s (#2) | 1.77 s (#7)⁴ | 1.09× | 1.00× | 1.18× |
| **Geomean (8 self-contained)** | — | — | — | — | **0.90×** | **0.90×** | **0.95×** |
| **Geomean (all 10)** | — | — | — | — | **0.96×** | **0.94×** | **1.04×** |

1. C #5 (OpenMP + SSE2) runs in 1.76 s on this machine (`0.61×`).
2. C++ #9 and Rust #7 spawn 4+ spin-waiting threads; their best uncontended times on this machine are 0.95 s (under 2-core preemption they regress to 2.58–3.56 s). The geometric means above use the conservative 0.95 s figure.
3. `pidigits` and `regex-redux` in Gamma use pure-Gamma standard library modules (`std/big` and `std/regex`), whereas the C, C++, and Rust reference entries link native C/assembly libraries (GMP, PCRE2, Boost.Regex).
4. Rust #6 (pure-Rust `regex` crate) runs in 1.46 s (`1.43×`).

## Notes on code generation and tuning

- `nbody.gm` beats all three reference winners using portable `#simd [4]f64` vectors and exact IEEE-754 double-precision `sqrt`, without x86-specific approximate `rsqrt` intrinsics.
- `binarytrees.gm` beats C #2, C++ #7, and Rust #5 while allocating nodes through Gamma's effect system (`with &arena { new(Node(...)) }`): `handler Alloc for ^Arena` specializes direct calls inside `with`, immutable `static const` vtables let the C optimizer devirtualize `ARENA.alloc`, and `chunk_alloc` inlines straight into `make_tree`.
- `fannkuchredux.gm` keeps each permutation in `#simd [16]u8` and flips it with `v.swizzle(idx)` (two instructions on SSSE3: saturating add + `pshufb`).
- Compiler and standard library improvements driven by these benchmarks include: `-O3 -fomit-frame-pointer` in Fast mode, `-fno-math-errno`, direct wrapping integer arithmetic in Fast mode, unrolled vector `.reduce_sum()` and `.sqrt()`, 2-instruction SSSE3 `vec.swizzle`, immutable `static const` constant data emission, skipping unnecessary pointer-tag masks on plain indirect calls, handler declaration specialization (`with &a`) with `may_unwind_spec` unwind elision, single-probe `HashMap.entry`, O(1)-expected same-length division in `std/big`, and SIMD literal-byte skip prefiltering in `std/regex`.
