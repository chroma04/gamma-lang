# Back ends: C, native and the interpreter

The `gamma` tool has three ways to run a program: the **C back end**, which translates the
program to C and compiles it with the system C compiler, the **native back end**, which
writes x86-64 or AArch64 machine code or WebAssembly itself, and the **interpreter**, which runs the checked program
and needs no C compiler. `--backend=c`, `--backend=native` and `--backend=interp` choose one
for `gamma build`, `gamma run`, `gamma test` and `gamma bench` (`build` makes an executable, so it
has no interpreter; `gamma repl` always uses it). Without the option:

- **Debug builds for x86-64 Linux** use the native back end. A program that needs something it
  lacks goes through C instead, and so does a build with `CFLAGS`, `GAMMA_C_UNITS` or `--emit-c`.
  Nothing says so: the program does the same.
- **All other builds** go through C: Checked, Fast and Safe builds, and builds for other targets.
  `--backend=native` builds natively in any mode, for x86-64 and AArch64 Linux, macOS and
  Windows, and for WASI.

```sh
gamma run main.gm                      # a Debug build, native on x86-64 Linux, and run it
gamma run --backend=interp main.gm     # interpret
gamma build --mode=fast main.gm        # an executable, optimized by the C compiler
gamma build --mode=fast --backend=native main.gm   # the same without the C compiler's time
gamma test src/                        # one executable with the tests, a Debug build too
gamma test --backend=interp src/       # each test interpreted, in a process of its own
```

All give the same results: the same output, the same trap messages and locations, the
same exit status. A program that behaves differently on one of them is a bug in the
compiler. The conformance suite runs each `run` test through all three.

## When to use which

- **The C back end** is the one for programs that others run. Builds take as long as the C
  compiler takes (Checked and Fast builds are optimized fully, and large ones are compiled in
  parallel), and the code is as fast as C. Use it for benchmarks, release builds and Safe
  builds. Later runs of the same program reuse the executable kept in the cache directory.
- **The native back end** is for the loop of editing, running, testing and debugging. Most
  programs build in a fraction of a second in every mode, and Checked and Fast code is optimized:
  on x86-64, it is as fast as Clang's at `-O3` on average on the Benchmarks Game (0.4 to 1.3 times
  the time, by program) and on the loops of
  [`bench/kernels.gm`](../../bench/kernels.gm) (0.5 to 1.5 times).
- **The interpreter** starts at once and needs no C compiler, which suits a quick check of
  a small program and machines without a toolchain. It is much slower than compiled code
  (compute-heavy programs run tens to hundreds of times slower), and it cannot run a
  program that calls foreign C code or uses inline assembly: with `--backend=interp`,
  `gamma run` compiles such a program and runs that instead, and `gamma test` does the same
  for the tests that need it.

The build modes (`--mode=debug|checked|safe|fast`) work on all: Debug and Checked builds
keep every check, and Fast builds remove them (§18). Safe builds (`--mode=safe`) enforce full
runtime memory safety, with the same checks and messages through C and by the native
back end; the interpreter treats Safe as Checked.

## The native back end

`--backend=native` builds for x86-64 and AArch64 Linux, macOS and Windows (there with MinGW-w64's
GCC or Clang), and for WASI (`wasm32-wasi`). Only Debug builds for x86-64 Linux use it without
being asked. The C compiler (`CC`) has two jobs left: it
compiles the runtime the first time a build needs it (the object is kept in the cache
directory), and it links. `foreign` functions, `#export`, and the C sources and libraries of
packages work as with the C back end. The C compiler also makes a function of each `@asm`,
which the program calls. These do not work yet, and are errors that say to use `--backend=c`
if the build asked for the native back end:

- `--emit-c`;
- foreign functions and calls through pointers with `#callconv(.Win64)`;
- other targets, and freestanding programs.

`CFLAGS` apply to the runtime and `LDFLAGS` to the link; neither changes the code of the
program, which runs on every x86-64 or ARMv8-A processor.

With a cross compiler for the runtime and the link, one machine builds for the other:

```sh
CC=aarch64-linux-gnu-gcc CFLAGS=-static GAMMA_RUNNER=qemu-aarch64 \
    gamma run --target=aarch64-linux-gnu --backend=native main.gm
gamma build --target=x86_64-w64-mingw32 --backend=native main.gm   # main.exe, with MinGW-w64
gamma build --target=wasm32-wasi --backend=native main.gm   # main.wasm, with clang and wasi-libc
```

A module for WASI may use the 128-bit vector instructions of WebAssembly (`simd128`), in optimized
builds also for ordinary loops over arrays. Wasmtime, Node.js 16.4 and later, and browsers since 2021 (Safari:
2023) have them.

## Where the C back end runs

Linux and macOS on x86-64 and AArch64, and Windows with MinGW-w64, as well as
cross targets (`--target`), freestanding programs (on 64-bit machines and, built with clang,
on 32-bit Arm and RISC-V), 32-bit Arm and RISC-V Linux (with clang) and WebAssembly (`wasm32-wasi`). A C
compiler is needed on the machine that builds: it compiles the C runtime that every Gamma
program links (once, then cached in the cache directory) and the generated code. `CC`,
`CFLAGS`, `LDFLAGS`, `--target` and `GAMMA_RUNNER` are described in
[chapter 1](01-getting-started.md), so a cross compiler for a supported target and an
emulator run programs for another architecture:

```sh
CC=aarch64-linux-gnu-gcc CFLAGS=-static GAMMA_RUNNER="qemu-aarch64 -L /usr/aarch64-linux-gnu" \
    gamma run main.gm
```

## C interoperability

Everything in [chapter 14](14-interop.md) works through C. All of it works with the native back
end too, except freestanding programs and the `#callconv(.Win64)` cases above:

- Foreign calls follow the platform's C calling convention, including structs, tuples,
  arrays and untagged `union`s passed and returned by value, `#callconv(.Win64)` functions, and variadic
  functions with any mix of integer, pointer and floating-point arguments.
- `#export` functions can be called from C with the same convention, structs by value
  included.
- The C sources and libraries of a package's `[build]` settings are compiled and linked
  ([chapter 15](15-packages.md#build-settings)).
- `@asm` is passed to the C compiler, and its template, constraints and clobbers mean what
  they mean to GCC and Clang.

## Debugging

`gamma build -g` (and `gamma run -g`) adds debug information that maps the executable to
the Gamma source, so a debugger such as gdb or lldb stops at `.gm` lines and shows Gamma
locals ([chapter 1](01-getting-started.md)). In a Debug build of the native back end each local has
its own name, type and scope; a closure also shows the locals of the functions around it.
Checked and Fast builds of the native back end have the lines and the functions but no locals.
Through C, the locals of a function are the members of the variable `F`. The interpreter has no debug information; its
Debug mode reports the calls that led to a trap instead.

A WASI module has its debug information in it. Wasmtime translates it for a debugger of the
machine it runs on; lldb shows lines, calls and locals, while gdb misses the locals of blocks:

```sh
gamma build -g --target=wasm32-wasi --backend=native main.gm
lldb -o 'settings set plugin.jit-loader.gdb.enable on' -- \
    wasmtime run -D debug-info -O opt-level=0 main.wasm
```

In a program that switches fibers, only the lines and calls survive `wasm-opt`.

## How it works

The generated C is ordinary C: the same representation of values as the specification
describes, and the runtime in `runtime/gm_rt.c` for allocation, traps, fibers and
effects. `gamma build --emit-c` writes it instead of compiling it. See
[the architecture of the C back end](../architecture.md#the-c-back-end) for the design.
