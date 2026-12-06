# The Computer Language Benchmarks Game in Gamma

The ten problems of the [Benchmarks Game](https://benchmarksgame-team.pages.debian.net/benchmarksgame/),
written in Gamma to see how close idiomatic Gamma gets to the fastest C programs, and to
find what is slow. Each program follows the problem's rules (the same algorithm, the same
output) and uses every core where the C programs do.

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

Build them in Fast mode, for the processor the C programs assume:

```sh
CFLAGS=-march=ivybridge gamma build --mode=fast bench/game/fannkuchredux.gm
```

The inputs of revcomp, k-nucleotide and regex-redux are outputs of fasta: 100,000,000
(1 GB), 25,000,000 and 5,000,000. `data/fasta1000.txt` is the output of `fasta 1000`. The
examples suite runs every program on small inputs (`tests/examples/game_*.run`) and
compares its output with that of the C programs.

## Results

Wall-clock seconds, the best of three runs, on a 4-core Xeon at 2.1 GHz. The C programs
are the fastest C programs from the site (named by their number there), compiled as
there with GCC 13: `gcc -O3 -fomit-frame-pointer -march=ivybridge`, plus `-fopenmp` or
`-pthread`. Gamma is `gamma build --mode=fast` (clang 18 at `-O2`), for plain x86-64 and
with `CFLAGS=-march=ivybridge`.

| Program | Gamma | Gamma, ivybridge | C | Ratio (ivybridge) |
|---|---|---|---|---|
| n-body | 2.84 | 2.61 | 1.94 (#9) | 1.35 |
| spectral-norm | 0.21 | 0.22 | 0.27 (#5) | 0.81 |
| mandelbrot | 1.03 | 0.74 | 0.87 (#6) | 0.85 |
| fannkuch-redux | 30.1 | 3.91 | 2.34 (#6) | 1.67 |
| fasta | 0.85 | 0.83 | 0.76 (#3) | 1.09 |
| reverse-complement | 0.64 | 0.67 | 0.46 (#7) | 1.46 |
| k-nucleotide | 2.79 | 2.83 | 2.20 (#1) | 1.29 |
| binary-trees | 2.30 | 2.19 | 1.19 (#2) | 1.84 |
| pidigits | 1.24 | 1.27 | 0.66 (#2) | 1.92 |
| regex-redux | 1.23 | 1.19 | 0.69 (#5) | 1.72 |

fannkuch-redux keeps each permutation in a 16-byte vector and flips it with
`v.swizzle(idx)`, which is one `pshufb` on x86 processors with SSSE3 and a loop on plain
x86-64, which has no byte shuffle: build it for a processor you have.

Writing these programs made several parts of Gamma faster: the lazy DFA of `std/regex`
(regex-redux took 12.6 s), 64-bit limbs and in-place division in `std/big` (pidigits took
3.6 s), named constants compiled to their values, an allocator `remap` that lets a list
grow without copying, `str.find` on one byte (reverse-complement took 2.8 s), and
`v.swizzle` (fannkuch-redux took 8.6 s with ivybridge).
