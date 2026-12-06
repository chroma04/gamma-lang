# 086 Benchmarks Game programs and the fixes they forced (s102)

User task: write the Computer Language Benchmarks Game problems in Gamma, time them against
the fastest C programs on this machine, aim for at most 2× slower, fix what is sluggish.
Programs: `bench/game/*.gm`; how to run and the table: `bench/game/README.md`.

## Measuring setup (scratch, rebuild if lost)
- C programs from the site, `gcc -O3 -fomit-frame-pointer -march=ivybridge` (+ `-fopenmp`
  / `-pthread`, as the site). Gamma: `gamma build --mode=fast` (clang -O2); compare with
  `CFLAGS=-march=ivybridge` too, since the C side uses it (Gamma defaults to baseline
  x86-64 = SSE2: no pshufb, no AVX).
- Inputs: fasta output of 5M (regex-redux), 25M (k-nucleotide), 100M (revcomp, 1 GB).
- Timing: best of 3 wall times; 4-core Xeon 2.1 GHz.

## What was slow, and the fix kept (numbers are Gamma fast, before → after)
- regex-redux 12.6 s → 1.1 s: std/regex lazy DFA (forward leftmost-first finds the end,
  reverse longest DFA over a reversed program finds the start; Pike VM only for groups,
  assertions, non-ASCII). Byte classes, premultiplied tagged transitions, cache reset with
  thrash fallback to the Pike VM, start-state skip loop disabled adaptively when runs
  average < 16 bytes. Fuzzed against the Pike VM (forced via `(?:\b|\B)(?:pat)`), also with
  a tiny cache. Code: lib/std/regex/regex.gm (Dfa, dfa_*), doc "Performance".
- Named scalar constants were mutable globals filled at startup (clang could not fold):
  LIR lowering `const_word` (compiler/lir/lower.gm) now emits their values.
- pidigits 3.6 s → 1.2 s: std/big 64-bit limbs, u128 intermediates, in-place Knuth D
  (`divrem_mag`), Karatsuba threshold 32 limbs (measured: school wins at 31, K. from 47).
- revcomp 2.77 s → 0.64 s (C 0.47 s): allocator `remap` (realloc; Zig precedent), list
  `regrow_raw` tries resize → remap (unless the tail lies in the block) → alloc+copy;
  `io.read_to_list` reads into spare room; `str.find` one-byte needle 32 lanes at a time
  (index_of was 3.3 GB/s); program streams one record at a time reusing its buffer and
  swaps in place by runs between line feeds (per-base newline branches cost 2×).
- fannkuch 8.6 s → 3.8 s with ivybridge (C 2.3 s): new vector method `v.swizzle(idx)`
  (byte lanes, run-time indices, 0 past the end = wasm/NEON semantics; pshufb under
  `__SSSE3__` for 16 lanes, byte-array loop otherwise). Without SSSE3 the loop makes the
  vector program 28 s: SSE2 has no byte shuffle; documented in guide ch. 4.
  Tried and dropped: a `match` of 15 constant shuffles (jump table mispredicts, 9.0 s);
  pshufb from a mask table alone (5.6 s): the win needs the arithmetic reverse mask and
  the next-first broadcast computed before the flip (as C #6).
- `@heap_remap` is a new prelude intrinsic → two-stage build + seed refresh (done).

## Left as is (with reason)
- binary-trees ~2.1×: arena allocation goes through `Alloc.current()` vtable calls; a
  devirtualization experiment gave ~1.86×. Not done: needs a general mechanism.
- nbody 1.35-1.5×: C uses hand-written SSE rsqrt tricks; ok under 2×.
