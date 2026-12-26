# Gamma

Gamma is a systems programming language built to replace C. It combines C memory layout
and manual control with **algebraic effects and handlers**, so every dependency of a
function lives in its signature: inputs in parameters, failures in `E!T`, absence in `?T`,
and context (allocation, I/O, clock, randomness, scheduling, the OS) in `needs`.

```gamma
fs    :: import "std/fs"
arena :: import "std/arena"

// Counts the lines of a file. The signature declares everything it touches.
count_lines :: fn(path: string) -> IoError!usize needs Fs + Alloc {
    text := try fs.read_all(path);         // allocates from the active Alloc handler
    defer free(text);
    n: usize = 0;
    for b in bytes(text) { if b is '\n' { n += 1 } }
    n
}

main :: fn() -> IoError!() needs Fs + Alloc + Out {
    scratch := arena.new();                // choose where memory comes from
    defer scratch.deinit();
    with &scratch {
        print("{} lines\n", try count_lines("README.md"))
    }
}

test "counts lines" {                      // tests run against an in-memory filesystem
    ok(fs.write_all("notes.txt", "one\ntwo\n"));
    expect_eq(ok(count_lines("notes.txt")), 2)
}
```

## Why Gamma

- **Explicit effects, zero boilerplate.** Allocation, I/O, clocks, iteration (`Yield`),
  early exit (`esc`), and cooperative fibers (`ctl`) are effects supplied by `with`
  handlers—no hidden globals, no allocator parameters threaded by hand, and built-in test
  fakes (in-memory `Fs`, fake `Clock`, leak-checked `Alloc`).
- **C control with modern types.** C struct layout, bitwise value semantics, `defer` and
  `errdefer`, no garbage collector, no hidden allocations, tagged `enum`s with exhaustive
  `match`, `?T` optionals, `E!T` results, portable `#simd` vectors, generics with closed
  `where` bounds, and direct C interop (`foreign "c"` / `#export`).
- **Graduated safety without a borrow checker.** Overflow and bounds checks in Debug and
  Checked builds, compile-time dead-value analysis catching dangling pointers and slices,
  and `--mode=safe`, which checks every memory access of Gamma code at run time, on every
  target, fibers included, with any standard C compiler.
- **Self-hosting, batteries-included toolchain.** One binary (`gamma`) provides the native
  compiler (through C, or in a fraction of a second straight to x86-64 Linux machine code with
  `--backend=native`), an instant interpreter and REPL (`--backend=interp`, `gamma repl`), formatter,
  linter, auto-fixer, test runner with coverage, benchmark runner, doc generator, package
  manager, language server, and a 49-module standard library.

## Performance

Compiled to native executables with `gamma build --mode=fast`, Gamma matches or outperforms
the top C (`gcc`), C++ (`g++`), and Rust (`rustc`) entries on the
[Computer Language Benchmarks Game](https://benchmarksgame-team.pages.debian.net/benchmarksgame/):
**0.90× C**, **0.90× C++**, and **0.95× Rust** geometric mean across the eight
self-contained benchmarks (**0.96× / 0.94× / 1.04×** across all ten, including pure-Gamma
`std/big` and `std/regex` against GMP and PCRE2).

| Benchmark | Gamma | C (gcc) | C++ (g++) | Rust (rustc) | vs C | vs C++ | vs Rust |
|---|---:|---:|---:|---:|---:|---:|---:|
| n-body | **2.60 s** | 2.86 s | 2.82 s | 2.74 s | **0.91×** | **0.92×** | **0.95×** |
| spectral-norm | **1.07 s** | 2.15 s | 2.00 s | 1.35 s | **0.50×** | **0.53×** | **0.79×** |
| mandelbrot | **3.19 s** | 3.94 s | 3.23 s | 3.21 s | **0.81×** | **0.99×** | **0.99×** |
| fannkuch-redux | 9.78 s | 6.25 s | 14.74 s | 13.32 s | 1.57× | **0.66×** | **0.73×** |
| fasta | **0.95 s** | 0.97 s | 0.95 s | 0.95 s | **0.98×** | 1.00× | 1.00× |
| reverse-complement | 0.99 s | 0.79 s | 0.97 s | 0.72 s | 1.26× | 1.02× | 1.37× |
| k-nucleotide | 5.41 s | 7.75 s | 3.93 s | 5.54 s | **0.70×** | 1.38× | **0.98×** |
| binary-trees | **2.84 s** | 3.38 s | 2.91 s | 3.22 s | **0.84×** | **0.98×** | **0.88×** |
| pidigits\* | 1.25 s | 0.86 s | 1.01 s | 0.66 s | 1.45× | 1.24× | 1.87× |
| regex-redux\* | 2.09 s | 1.92 s | 2.08 s | 1.77 s | 1.09× | 1.00× | 1.18× |
| **Geomean (8 self-contained)** | — | — | — | — | **0.90×** | **0.90×** | **0.95×** |
| **Geomean (all 10)** | — | — | — | — | **0.96×** | **0.94×** | **1.04×** |

<sub>Best of 3 wall-clock runs on a 2-core Intel Xeon @ 2.30 GHz (Linux x86-64, all four
languages targeting `-march=ivybridge`, Clang 18.1 / GCC 13.3 / rustc 1.100). Lower is
better. \*Gamma runs pure-Gamma `std/big` and `std/regex`; reference C/C++/Rust entries
link GMP, PCRE2, or Boost.Regex. Notably, `n-body` beats all three using portable
`#simd [4]f64` without x86 intrinsics, and `binary-trees` beats all three while allocating
through Gamma's effect system (`with &arena`). Full methodology and program details in
[`bench/game/README.md`](bench/game/README.md).</sub>

## Quick Start

### Install

Prebuilt binaries for Linux and macOS (`x86_64`, `arm64`) and Windows (`x86_64`) are
published on each [release](https://github.com/chroma04/gamma-lang/releases):

```sh
curl -fsSL https://github.com/chroma04/gamma-lang/releases/latest/download/install.sh | sh
```

Windows (PowerShell):

```powershell
irm https://github.com/chroma04/gamma-lang/releases/latest/download/install.ps1 | iex
```

Native builds require a C compiler on `PATH` (`clang` or `gcc`; on Windows, MinGW-w64 such
as MSYS2 UCRT64 or [llvm-mingw](https://github.com/mstorsjo/llvm-mingw)). Cross-compilation
supports Linux, macOS, Windows, `aarch64`, big-endian `s390x`, `wasm32-wasi`, 32-bit Arm and
RISC-V Linux, and freestanding 32-bit Arm and RISC-V microcontrollers.

### Everyday Commands

```sh
gamma new hello                     # create a package (gamma.toml, main.gm, test)
gamma run hello                     # compile and run (--backend=interp skips cc)
gamma test hello                    # run tests (--all, --jobs=N, --coverage)
gamma build --mode=fast hello       # modes: debug (default), checked, safe, fast
gamma fmt hello && gamma lint hello # format and lint (--fix applies fixes)
gamma doc std/fs                    # module API docs (--brief, --format=html)
gamma spec 12.3                     # inspect the language spec (--search WORDS)
gamma repl                          # interactive interpreter REPL
```

Run `gamma help` for the full CLI (including package management: `add`, `fetch`, `update`,
`remove`, `cache`, debugging with `-g` for gdb/lldb, `gamma bench`, `gamma lsp`, and
`gamma primer` for coding agents).

## Documentation

- [Website & Playground](https://chroma04.github.io/gamma-lang/) — browse the docs or run
  Gamma in your browser.
- [Language Guide](docs/guide/README.md) — full tutorial, plus migration guides for
  [C](docs/guide/for-c-programmers.md), [Rust](docs/guide/for-rust-programmers.md), and
  [Zig](docs/guide/for-zig-programmers.md) programmers.
- [Language Specification](gamma-spec.md) — complete normative specification.
- [Proofs](proofs/README.md) — machine-checked proofs that the core of the type system is
  sound, and about cleanup, handlers, purity and two of the compiler's analyses.
- [Design](docs/design/README.md) — why the language is the way it is, and the alternatives
  it rejected, by topic.
- [Standard Library](docs/std.md) — overview and generated API reference in [`docs/std/`](docs/std/index.md).
- [Editors](editors/) — `gamma lsp` plus extensions and grammars for VS Code, Zed, Emacs,
  TextMate, and tree-sitter.
- [etc](etc/README.md) — libraries beyond the standard library: SQLite, TLS and HTTPS,
  compression, regular expressions, YAML and XML, cryptography, terminal and SDL windows,
  data structures and graphs (`etc = { git = "https://github.com/chroma04/gamma-lang", subdir = "etc", foreign = true }`).
- [Architecture](docs/architecture.md), [Self-Hosting](docs/self-hosting.md),
  [Contributing](docs/contributing.md), [Versioning](docs/versioning.md), and
  [Changelog](CHANGELOG.md).

## Building from Source

Only a C compiler (`cc`, `gcc`, or `clang`) is required—`bootstrap/seed/` contains the
compiler's self-generated C seed:

```sh
bootstrap/build.sh                  # builds target/bootstrap/gamma (~1 min)
tools/test.sh                       # runs the full test suite
```

## License

MIT — see [`LICENSE`](LICENSE).
