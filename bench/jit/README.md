# A baseline JIT for the interpreter: measurement

This branch adds a prototype compiler of the register machine's code to x86-64
(`compiler/interp/jit.gm`, on with `GAMMA_JIT=1`, x86-64 Linux only) and measures whether
it is worth developing. It is kept unmerged for reference.

## What the prototype does

Each body is compiled when it is assembled into one native function that starts at any
instruction (through a table of native addresses) and works on the interpreter's own
register file in the frame's storage. Nothing is converted when the loop and the native
code hand a body to each other, so:

- an instruction with a compiled form (moves, constants, integer and `f64` arithmetic with
  their overflow checks, comparisons and branches, loop back edges, frame loads and stores,
  checked loads and stores through pointers and slices, shifts, division, bounds checks,
  small copies) becomes a `Jit` instruction in `Code.bc`, which the loop runs by calling the
  native code at that index;
- when an instruction's common case does not apply (an overflow, a bounds failure, an access
  the memory does not allow), the native code returns its index and the loop runs it from
  its `Ins` (`vm_free`), which does every case and raises the trap;
- calls, returns, generic (`Gen`) and framed instructions are not compiled: the native code
  stops before them, the loop runs them, and the next `Jit` enters the native code again.

Loads and stores through pointers call `jit_view` (`Memory.view`). Back edges check the
number of threads inline and call `vm_tick_fast` only when there are several.

The branch also adds a fast form for converting an integer to `f64` (`IntToF` / `CvtIF`),
which the interpreter ran through the generic builtin path. It is independent of the JIT.

## Results

4-core x86-64 container, best of 3 wall-clock runs, `bench/jit/run.sh`. All outputs agree.
"main" is the interpreter built from `main`; "branch" adds the `f64` conversion; "+JIT"
runs the branch with `GAMMA_JIT=1`.

| Program | main | branch | +JIT | JIT vs branch | C Checked | C Fast |
|---|---:|---:|---:|---:|---:|---:|
| binarytrees 14 | 1.688 | 1.720 | 1.485 | 1.16× | 0.008 | 0.007 |
| fannkuchredux 9 | 3.114 | 3.119 | 3.094 | 1.01× | 0.015 | 0.004 |
| spectralnorm 400 | 0.861 | 0.876 | 0.918 | 0.95× | 0.007 | 0.007 |
| mandelbrot 1000 | 1.408 | 1.426 | 1.416 | 1.01× | 0.006 | 0.005 |
| nbody 200000 | 1.063 | 1.064 | 1.113 | 0.96× | 0.009 | 0.008 |
| fib(32) | 0.147 | 0.145 | 0.159 | 0.91× | 0.011 | 0.008 |
| intloop (Collatz) | 2.352 | 2.441 | 0.869 | 2.81× | 0.232 | 0.142 |
| floatloop | 1.435 | 0.369 | 0.361 | 1.02× | 0.030 | 0.030 |
| sieve | 0.933 | 1.013 | 0.457 | 2.22× | 0.076 | 0.070 |
| structs | 0.132 | 0.129 | 0.095 | 1.36× | 0.005 | 0.004 |

Geometric mean of JIT vs branch: 1.01× on the five Benchmarks Game programs, 1.51× on the
five scalar programs.

## Why the gains are small

- **The dispatch loop is not where the time goes.** Under callgrind, `vm_run` and the memory
  checks are 5% of fannkuch's instructions, 11–13% of spectral-norm, n-body and mandelbrot,
  and about half of binary-trees (with `vm_push`). The rest is generic instructions
  (`vm_gen`, `float_lanes` for `#simd` vectors), builtins and `vm_free`'s general cases,
  which a JIT that only replaces dispatch leaves as they are. On those programs the JIT pays
  an exit and a re-entry around each generic instruction and comes out even or slower.
- **The slow paths are cheaper to fix in the interpreter.** In floatloop, `i.to(f64)` went
  through the generic builtin path and took ~80% of the time; a fast form for it made the
  interpreter 3.9× faster, after which the JIT added nothing.
- **Values stay in memory.** The native code loads and stores the register file around every
  operation, like the interpreter. On a loop bound by the latency of its float chain
  (floatloop), removing dispatch removes the work the processor was already overlapping:
  4.3× fewer instructions, the same time. Gaining there needs register allocation across
  instructions, and with it deoptimization that writes registers back at every exit: an
  optimizing code generator, not a template one.
- **Calls leave the native code.** Each call and return goes through the loop (`vm_push`,
  `vm_ret`), so call-heavy code (fib) is slightly slower with the JIT.

The C back end stays far ahead: from 3.7× (intloop with the JIT, against Checked) to
hundreds of times (the Benchmarks Game programs, which also use every core). A small program
edited and rerun with `gamma run` (Debug, cache warm) takes about 0.1 s end to end.

## Costs

- ~800 lines of x86-64 encoding in `jit.gm` plus hooks in the loop, for one architecture
  and one OS: arm64 (all macOS hardware now) needs a second encoder and `MAP_JIT` with
  write-protect toggling; Windows needs `VirtualAlloc`; WASI and the freestanding hosts
  cannot run generated code at all.
- Executable memory is mapped read-write-execute per body and never freed, which hardened
  systems (SELinux `execmem`, PaX, iOS-style policies) refuse.
- Every new `Bc` operation needs a template, and its exits must match the loop's own slow
  paths exactly: two implementations of each operation's common case to keep in step.
