# Contributing

Bugs and proposals go in GitHub issues (the issue forms ask for what helps); security
problems are reported privately, as [`SECURITY.md`](../SECURITY.md) describes. Coding
agents working on this repository follow [`AGENTS.md`](../AGENTS.md), which starts them
on the [primer](primer.md) and the checks below.

## Building

`gamma` is written in Gamma (`compiler/`) and builds itself. From a checkout you need only
a C compiler (`cc`, gcc or clang):

```sh
bootstrap/build.sh               # writes target/bootstrap/gamma (about a minute)
```

The script compiles the C seed in `bootstrap/seed/` and builds the compiler of the
current sources with it (see [The bootstrap seed](#the-bootstrap-seed)). After changing
`compiler/`, `lib/` or `runtime/`, rebuild with the compiler you have:

```sh
target/bootstrap/gamma build compiler -o <out>
```

## Checks

Everything builds and tests with a C compiler alone. Continuous integration builds `gamma`
from the seed in every job and runs, on Linux and macOS (and the conformance tests and
examples on x86-64 Windows with MinGW-w64 gcc and on ARM64 Windows with MSYS2's clang):

```sh
tools/test.sh                   # all the suites, with target/bootstrap/gamma
gamma fmt --check compiler lib examples tests/harness
gamma test compiler             # the compiler's own unit tests
```

Run them before sending a change. CI also has jobs for the Safe, big-endian, AArch64, 32-bit Arm and
RISC-V and WASI lanes (see Tests), the Safe tests with musl, 32-bit freestanding machines (the `freestanding` suite, with clang, lld,
`gcc-arm-none-eabi`, `gcc-riscv64-unknown-elf`, `qemu-system-arm` and `qemu-system-misc`), differential testing and fuzzing (below), the proofs (below), the editor grammars (see below
and [`editors.md`](editors.md)), the `etc` libraries (below) and, on pull requests, benchmarks. Building and testing
the compiler needs no Rust toolchain; the Zed editor extension (`editors/zed`) is Rust, because
Zed requires it, and CI builds it with the Rust toolchain.

## Invariants

Some facts hold only because two places agree, or because code stays below a size, and
nothing would fail on its own if they stopped holding: the program would get slower, a
list would go stale, a release would break. Each such fact has a check, so that it fails in
CI the day it stops holding. When you write a new one (a number the runtime and the compiler
both use, a list that must name everything of a kind, a limit some code must stay under),
add its check and a row here.

| Invariant | Checked by |
| --- | --- |
| No function of the compiler is marked `GM_LONG_FN` or `GM_HUGE_FN` (`cgen/func.gm`), which Clang 19 and later compile without optimization: the interpreter's loop `vm_run` ran 10 to 20 times slower when it grew past the limit | `selfhost/the_compiler_compiles_itself_to_a_fixed_point` |
| The compiler's C splits into one unit per source file (`cgen.split_by_file`, which otherwise falls back to one unit without a word) | `selfhost/the_compiler_splits_into_units_by_file` |
| The runtime's `gm_` names are listed in `sema/runtime_names.gm`, so that a program cannot define a symbol that clashes with one | `invariants/reserved_runtime_names_are_the_runtimes` |
| `GM_MIN_STACK`, `GM_STACK_RESERVE`, `GM_SHALLOW_FRAME` and `GM_MAIN_STACK_SIZE` of the runtime equal the compiler's `MIN_STACK`, `STACK_RESERVE` (`sema/frame.gm`), `SHALLOW_FRAME` and `WASI_STACK_SIZE` (`cgen/`) | `invariants/runtime_constants_match_the_compiler` |
| `bootstrap/build.sh` compiles the seed with the flags that `gamma` compiles C with (`driver/native.gm`) | `invariants/the_bootstrap_uses_the_compilers_c_flags` |
| The frames that skip their stack probe fit in a fiber stack's reserve | `@static_assert` in `cgen/func.gm` |
| Every file that states the compiler's version (the language server, the editor packages and their lock files, the install instructions, the `etc` package) states `compiler/gamma.toml`'s | `invariants/every_version_is_the_compiler_version`; the tag and `CHANGELOG.md` at release (`release.yml`) |
| The types of the runtime's functions in `native/runtime_types.gm` are those that C gives them on WASI, in Safe builds too, where a call names the type | `wasi/the_types_of_runtime_functions_are_right`, and the linker for each function a program calls |
| Every reserved keyword is in each editor grammar and highlighting query | `invariants/editor_grammars_know_every_keyword` |
| The Zed extension's pinned grammar commit (`rev` in `editors/zed/extension.toml`) has the working tree's tree-sitter parser, which its queries are checked against | `editors/zed/check-queries.sh` (CI) |
| The interpreter's `Bc` is 16 bytes | `@static_assert` in `interp/bc.gm` |
| The memory of the check that a `match` is exhaustive does not grow with its search (`check/exhaust.gm`) | `long_expressions/exhaustiveness_search_releases_its_memory` (Linux) |
| Every lane of the `lanes` suite is run by a workflow and described here; every fuzz target is built and run by default | `invariants/every_lane_runs_in_ci`, `invariants/every_fuzz_target_is_run` |
| No test runs close to its time limit (a slower runner or a sanitizer would kill it) | a warning from the harness for every program that takes more than half its limit, an annotation on GitHub Actions |
| The largest frame that the native back end leaves unchecked fits in the stack reserve with room for the runtime | `@static_assert` in `native/emit.gm` |
| The layouts of the runtime's structs that natively compiled code reads and writes | `_Static_assert`s in `runtime/rt_native.c` |
| The native back end makes the same bytes from the same program, and compiles the compiler to a fixed point | `native_build/native_back_end_builds_are_reproducible`, `selfhost/the_native_back_end_compiles_the_compiler_to_a_fixed_point` |
| The unwind information of native code for Windows leads through every kind of frame | the conformance test `windows_stack_walk` |
| The thread-local block that native code for Windows reads is the program's | a check in `gm_nt_main` as each program starts |
| The native back end's optimizations of loops, branches, tail calls and function values still happen, which the output of a program does not show | `native_build/native_back_end_optimizes`, on the conformance tests `optimized_*` |
| Each pass of the native back end leaves a function well formed (`check_fn` in `native/dump.gm`) | the conformance tests and the `native` lane, which set `GAMMA_NATIVE_CHECK=1` |
| `docs/architecture.md` names every module of `compiler/`; every target of `fuzz/` type-checks | `selfhost/architecture_names_every_module`, `selfhost/fuzz_targets_type_check` |
| The theorems about the core language and about two of the compiler's analyses hold (`proofs/README.md`), with no unfinished step; the machine they are about does what the compiler does | `lake build` in `proofs/`; `proofs/compare.sh` ("Proofs" in CI) |
| Safe builds reuse no memory that a thread may still access, in any interleaving of a small model of the protocol, and each part of the protocol is needed | `proofs/reclaim/check.sh` ("Proofs" in CI) |
| The evaluator replaces the bodies of `index_of_ptr` and `align_offset` (`lib/core/slice.gm`), which it finds by name (`eval/eval.gm` `pointer_question`) | `conformance/run/pointer_questions.gm`, whose constants cannot be evaluated otherwise |
| `docs/std/` is what `gamma doc` generates; every `§N.M` citation names a section | `doc/std_reference_is_current`, `cli/section_citations_name_sections` |
| The code of the guides, the primer and the doc comments compiles and runs | the `doc_examples` suite |
| The bounds checks left in the examples and benchmarks do not grow | `lir/floors` |
| Loops of Checked builds keep their second version without checks (`lir/versions.gm`), and only where every round is known to pass | `lir/golden/versions.gm`; `versioned_loops` and `versioned_loops_trap` in `conformance/run/` compare what the two versions do |
| The runtime's CRC-32 and SHA-256 with the processor's instructions give what the definitions do | `test_hash` in `runtime/rt_test.c`, `conformance/run/hash_blocks.gm` |
| The bootstrap seed is the C its compiler generates for the sources it names; the tree-sitter parser is generated from its grammar | `bootstrap/verify.sh`, `git diff --exit-code` after `tree-sitter generate` (CI) |

## Formatting Gamma code

`gamma fmt <file or directory>...` rewrites `.gm` files in the canonical style;
`gamma fmt --check` only lists the files that would change (exit status 1 if
there are any), and `gamma fmt -` filters standard input to standard output. The
formatter (`compiler/fmt/`) works on tokens and never changes meaning: it keeps the
line breaks of the source, collapses runs of blank lines, indents by bracket
nesting (four spaces), normalizes the spacing inside a line, puts the lines of a `\\`
string in one column and copies comments and other literals verbatim. Trailing comments and the columns of aligned `::`/`=>`
keep their spacing. Files with lexical errors are not formatted. The `fmt` suite
checks that formatting keeps the tokens and is idempotent for every `.gm` file in the
repository and on variants of each that the formatter must change (no indentation, collapsed
or added spaces, CR LF line ends, cut off in the middle). The library itself is kept formatted (the same test fails
otherwise): run `gamma fmt lib` after editing it. Conformance tests are not
reformatted, since some pin columns in their expected output.

## Lint rules

`gamma lint` ([`lint.md`](lint.md)) is kept clean on `lib/std`, `examples/`, `compiler/`,
`tests/harness/` and `tools/difftest/`: the `lint` suite fails if any has a warning. A
declaration of the compiler that is `pub` only for the test harness or a fuzz target,
which the linter does not see, carries `#allow("needless-pub")`. To add a rule, give it an entry in
`LINT_RULES` (`compiler/load/manifest.gm`) with a one-line summary and, if it is off by default,
`allow_by_default`, then
report it from the AST walk (`compiler/lint/syntax.gm`) if the syntax tree is enough, or
as a `Finding` from `compiler/lint/checked.gm` if it needs types or name resolution. Attach a
fix only when it cannot change what the program does; `gamma lint --fix` undoes a
fix that stops the program compiling, but not one that changes its behavior. Add a
conformance test for it under `tests/conformance/lint/`, with the cases it must not
report, and a row to the tables of `docs/lint.md`.

## API documentation

`gamma doc` (`compiler/doc/`) writes Markdown or HTML documentation for the `pub`
declarations of a module from the syntax tree, their `///` comments and the `//!`
comments at the top of the module's files. It copies signatures from the source text,
so a module needs to parse but not to type-check. Document the standard library in
those comments.

The reference in `docs/std/` is generated, not written by hand. After changing a doc
comment or a public declaration in `lib/std`, regenerate it:

```
gamma doc lib/std --all -o docs/std
```

`tools/test.sh doc/` fails with this command in its message while the checked-in files
differ from the output. `gamma doc lib/std --all --missing -o /tmp/std` also lists the
public declarations that have no doc comment. The generator's own tests compare against
the files in `tests/doc/golden/`, which are rewritten by
`BLESS=1 tools/test.sh doc/` after an intended change to the output.

## Tests

There are two kinds of tests.

**Unit tests** are `test` declarations next to the code they test; `gamma test compiler`
runs those of the compiler.

**Harness tests** run an executable of the compiler, and are written in Gamma: the test
harness in `tests/harness/` (package `harness`, which depends on the compiler's modules for
what it shares with it). `tools/test.sh` builds both and runs them:

```sh
tools/test.sh [-j N] [-v] [--list] [--slowest N] [--filter TEXT] [PREFIX...]
```

It builds `target/bootstrap/gamma` from the current sources (from the seed the first time,
then incrementally with the previous one, and only when `compiler/`, `lib/` or `runtime/`
changed), builds the harness with it, and runs the harness. Each test has a name
`suite/test`, such as `conformance/run/std_process.gm` or `cli/every_command_takes_help`. A
`PREFIX` selects the tests whose name starts with it, so `tools/test.sh conformance/` runs one
suite and `tools/test.sh conformance/run/std_` a part of it; with no prefix every test runs.
`--filter TEXT` (or `GAMMA_TEST_FILTER=TEXT`) keeps the tests whose name contains `TEXT`,
`--list` prints the names instead of running, `-v` lists every test as it passes or is skipped, and
`-j N` sets the number of tests that run at once (default: one per processor). Tests run in
parallel on threads, those that took longest in the previous run first. The summary gives the
wall time and the sum of the tests' times, whose ratio is how many ran at once on average;
`--slowest N` also lists the `N` slowest tests. The exit status is 0 if no test failed.

```sh
tools/test.sh                              # every suite
tools/test.sh conformance/ examples/       # two suites
tools/test.sh --filter parse/match         # a subset by name
GAMMA_TEST_COMPILER=$PWD/target/bootstrap/gamma target/bootstrap/harness cli/   # a compiler and a harness you built yourself
```

### Suites

`suites()` in `tests/harness/main.gm` lists the suites; each is a module directory of
`tests/harness/` with a function that adds its tests. The header comment of each module says
what it checks, what it needs and when it skips itself.

| Suite | Tests |
| --- | --- |
| `conformance` | every file of `tests/conformance/` (below) |
| `examples`, `doc_examples` | the programs in `examples/`; the code blocks of the primer, the guides and the doc comments of `lib/` (below) |
| `cli`, `testing_cli`, `repl`, `lsp` | the command line (with `gamma primer`, `gamma spec`, and a check that every `§N.M` citation in `compiler/`, `lib/` and the documentation names a section of the specification), `gamma test` and `gamma bench`, `gamma repl`, the language server |
| `fmt`, `lint`, `fix`, `doc` | the formatter, `gamma lint`, `gamma fix` and the documentation generator (the checked-in `docs/std/` must be current) |
| `lir` | the lowered form of function bodies: golden dumps of `tests/lir/*.gm` (`BLESS=1` rewrites them), every conformance program and example lowers with no fault the verifier finds, `--notes` and `GAMMA_KEEP_CHECKS` work, and the bounds checks left in the examples and benchmarks, overall and in loops, are no more than `tests/lir/floors.txt` records (`floors`; after a change that removes more, or a change to an example, `BLESS=1` records the new counts) |
| `pkg`, `build_profiles` | the package manager (needs `git`), build settings in `gamma.toml` |
| `native_build`, `debug_info`, `runtime` | how native builds link the runtime, debug information, the C runtime (`runtime/rt_test.c`) |
| `cross`, `freestanding`, `wasi`, `lanes` | the C toolchain variables and cross compilation, freestanding targets, WebAssembly for WASI, the lanes of other platforms (below) |
| `long_expressions`, `long_functions` | very long expressions, a `match` that is hard to check, functions with thousands of statements |
| `selfhost` | the compiler reaches a fixed point compiling itself with every function optimizable, its unit tests pass, its sources are formatted, the split C units build, and a packaged release runs from its installed layout (see [`self-hosting.md`](self-hosting.md)) |
| `invariants` | facts that one file states about another: the runtime's names and constants as the compiler knows them, the version in every file, the keywords in every editor grammar (see Invariants) |
| `harness` | the harness itself |

### Environment

| Variable | Meaning |
| --- | --- |
| `GAMMA_TEST_COMPILER` | the `gamma` executable under test; `tools/test.sh` sets it to the one it builds, and respects a value you set |
| `GAMMA_TEST_HARNESS` | a prebuilt harness executable, instead of building one (for example one cross-built for Windows) |
| `GAMMA_TEST_C` | `0` skips the lanes that need a C compiler; `1` makes a missing C compiler a failure (CI sets it) |
| `GAMMA_TEST_SAFE` | `1` adds the Safe lane to the conformance tests; `0` turns the Safe tests off |
| `GAMMA_TEST_LANE` | the lane of the `lanes` suite: a name in the table of ["Other lanes"](#other-lanes) |
| `GAMMA_TEST_TIMEOUT` | seconds a program may run (default 600); the program and everything it started are killed, and one that takes more than half of it is reported with a warning |
| `GAMMA_TEST_TMPDIR` | where tests keep their files (default `target/test-tmp`) |
| `GAMMA_TEST_FILTER` | the same as `--filter` |
| `GAMMA_TEST_DEBUG_INFO` | `1` builds every compiled test program with `-g` |
| `BLESS` | `1` rewrites golden files from the output instead of comparing; check `git diff` afterwards |
| `CC`, `CFLAGS`, `LDFLAGS`, `GAMMA_RUNNER`, `WASI_SDK_PATH`, `WASM_OPT` | the C toolchain the suites use, and an emulator for executables built for another platform |

`GAMMA_STD` points the compiler at another standard library directory; by default it uses
the one next to the installed binary, else, for a compiler built in the source tree
(`target/<dir>/gamma`), the tree's `lib/std`.

### CI jobs

A job of `.github/workflows/` is named for what it does and to what: `Test: linux-aarch64
(emulated)`. The first word is one of

| | |
|---|---|
| `Build` | makes `gamma`, or the website, for others to use |
| `Bootstrap` | builds `gamma` from the seed, and checks that it is a fixed point |
| `Test` | runs the tests, with the C back end unless a test says otherwise |
| `Native` | runs them with the native back end, in more modes than `Test` does |
| `Safe`, `UBSan`, `ASan` | run them as Safe builds, or with a sanitizer |
| `Fuzz` | runs random inputs or programs |
| `Check` | checks something else: the proofs, the benchmarks, the editor grammars |
| `Publish` | puts a release or the website where people get it |

A target is written as in the names of the release files, system first: `linux-x86_64`,
`windows-aarch64`. What is in parentheses says how the job gets there: `cross` (built on
another system), `emulated` (run under QEMU or Wine), or the runner, where a target has several.

### Writing a test

A test is a function `fn(t: ^kit.T) -> kit.Fail!() needs kit.Run`, registered in the `tests`
function of its suite. A check that fails records its message in `t` and returns `Fail`, so a
test reads as a list of `try`s. Each test runs on a thread of its own with an arena that is
freed when it ends, so tests allocate freely. The module `tests/harness/kit` has the pieces:

- checks: `t.check(cond, template, args…)`, `t.expect_text(what, expected, actual)` (a diff on
  failure), `t.expect_contains(what, text, needle)`, `t.fail(…)` and `t.skip(…)`;
- commands: `t.gamma(argv)` is a command that runs the compiler under test (`t.gamma_in(dir,
  argv)` in the directory `dir`); `kit.command(prog)`
  runs another program; `c.set(name, value)`, `c.stdin(bytes)` and `c.dir` adjust it;
  `t.run(c)` runs it with the time limit and returns its `status`, `out` and `err`,
  `t.run_ok(c)` also fails the test if it did not succeed, and `t.try_run(c)` returns `null`
  when the program is not installed;
- files: `t.scratch(name)` is a fresh directory for the test, `t.write(path, text)`,
  `t.read(path)`, `t.repo(rel)` a path in the repository, `kit.list_dir(dir)` the entries
  of a directory sorted by name (with copied names);
- output: `t.json_lines(text)` parses each line of `--diag-format=json` output (or other
  JSON Lines);
- golden files: `t.golden(what, file, actual)` compares `actual` with the file (a missing file
  counts as empty) and returns a message with the diff, or null if they agree; with `BLESS=1`
  it rewrites the file instead. Use it, rather than comparing by hand, for any expected output
  kept in a file.

This is a suite with a test that every command takes `--help` (adapted from
`tests/harness/cli/cli.gm`):

```gamma
kit :: import "../kit"
str :: import "std/str"

pub tests :: fn(cfg: ^const kit.Config, out: ^List(kit.Test)) needs Alloc {
    out.push(kit.Test(name: "every_command_takes_help", run: every_command_takes_help))
}

every_command_takes_help :: fn(t: ^kit.T) -> kit.Fail!() needs kit.Run {
    for cmd in ([_]string("check", "run", "fmt")) {
        out := try t.run(t.gamma([_]string(cmd, "--help")));
        try t.check(out.success(), "`gamma {} --help` failed:\n{}", cmd, out.err);
        try t.expect_contains("the help", out.out, "usage: gamma")
    }
    return
}
```

A new suite is a directory of `tests/harness/` with a module like this one, imported and added
to `suites()` in `main.gm`.

### Conformance tests

Conformance tests are Gamma source files under `tests/conformance/`, grouped into directories
by area (`lex/`, `parse/`, `run/`, …). The suite `tests/harness/conformance` runs each file
through the compiler under test and checks the outcome against expectations written in the
file itself, such as `//! stage: parse` for how far to run the compiler and `//~ ERROR text`
at the end of a line for a diagnostic expected there. The directives (stage, golden dumps,
build mode, architecture, byte order, operating system, requirements, expected exit status and
output, annotations), the layout of a test of several modules (`name.test/`), and the rules
for which tests run where are documented in the header comment of
[`tests/harness/conformance/conformance.gm`](../tests/harness/conformance/conformance.gm).

```gamma
//! stage: parse
//! dump

main :: fn() {
    x := 1 + 2 * 3;
    y := a & b | c          //~ ERROR cannot mix
}
```

Every error and warning the compiler reports must be expected by an annotation, and every
annotation must be matched. Only bless (`BLESS=1 tools/test.sh conformance/`) after checking
that the new output is correct.

A `run` test that expects no errors runs twice and must give the same output and exit status
both times: first in the interpreter (`--backend=interp`), then compiled through C. A `test`
test runs through C. On x86-64 and AArch64 Linux, macOS and Windows both also run through the native back end. The C lane needs a C compiler (`$CC` or `cc`);
without one it is skipped, unless `GAMMA_TEST_C=1` is set (as in CI), which makes that a
failure. The C runtime has its own tests (`tools/test.sh runtime/`, in `runtime/rt_test.c`).

To find a mistake in the native back end (`--backend=native`), two variables help:
`GAMMA_NATIVE_CHECK=1` checks the form of each function after each pass and names the pass
that broke it, and `GAMMA_NATIVE_DUMP=TEXT` writes the functions whose symbol contains `TEXT`
to standard error after each pass. A program that goes wrong only in some build mode, or only
with this back end, is usually found soonest by comparing it with `--backend=c`.

Large builds are split into several C files compiled in parallel (see
[`architecture.md`](architecture.md#the-c-back-end)). Test programs are too small to be split,
so CI runs the conformance tests and the examples with `GAMMA_C_UNITS=3` as well, which splits
every build except Safe ones into three units (and fails a build that cannot be split):

```sh
GAMMA_C_UNITS=3 tools/test.sh conformance/ examples/
```

All back ends translate function bodies from LIR (see
[`architecture.md`](architecture.md#the-lowered-form-lir)), so a lowering bug shows in all of them
the same way: the conformance tests' expected output, which comes from the specification,
is what catches it. `gamma lir FILE` prints what a program lowers to.

When adding a feature, add conformance tests that follow the specification section by
section: valid programs that exercise each rule, and invalid programs that check each compile
error the section requires.

### Other lanes

The `lanes` suite builds every conformance `run` test for a platform the host is not (or,
for `ubsan` and `asan`, with a sanitizer), and checks the output and exit status. `GAMMA_TEST_LANE` names the lane, and without it the suite
does nothing:

| `GAMMA_TEST_LANE` | What it does | Needs |
| --- | --- | --- |
| `safe` | builds each test as a Safe build and runs it (standard error is not compared) | any C compiler (`CC`) |
| `s390x` | cross-compiles for big-endian s390x, runs under qemu-user | `s390x-linux-gnu-gcc`, `qemu-s390x` |
| `aarch64` | cross-compiles for AArch64 Linux, runs under qemu-user | `aarch64-linux-gnu-gcc`, `qemu-aarch64` |
| `arm` | cross-compiles for 32-bit Arm Linux (glibc), runs under qemu-user | clang, `gcc-arm-linux-gnueabihf` (its C library and `libgcc`), `qemu-arm` |
| `riscv32` | cross-compiles for 32-bit RISC-V Linux (musl), runs under qemu-user | Zig as the Python package `ziglang` (`pip install ziglang==0.17.1`), `qemu-riscv32` |
| `wasi` | builds for `wasm32-wasi`, runs under Wasmtime | clang with the WASI C library, `wasmtime` |
| `ubsan` | builds for the host with `-fsanitize=undefined -fno-sanitize-recover=undefined`, in each test's own mode: a report stops the program | gcc or Clang (`CC`) with the sanitizer runtime |
| `asan` | builds for the host with `-fsanitize=address -fno-omit-frame-pointer`, in each test's own mode, with leak checking and also for the Safe builds of `tests/conformance/safe` (`ASAN_OPTIONS=detect_leaks=1:allocator_may_return_null=1`): a report stops the program | gcc or Clang (`CC`) with the sanitizer runtime (`libclang-rt-*-dev` on Debian and Ubuntu) |
| `native` | builds with the native back end, in Checked mode for the tests in the default mode, so that it optimizes them | x86-64 or AArch64 Linux or macOS |
| `native-safe` | makes Safe builds with the native back end, as `safe` does through C, also of the tests in `tests/conformance/safe` | x86-64 or AArch64 Linux or macOS |
| `aarch64-native`, `aarch64-native-debug`, `aarch64-native-safe` | build with the native back end for AArch64 Linux, in Checked mode as `native` does, in each test's own mode and as Safe builds, and run under qemu-user | as `aarch64` |
| `windows-native`, `windows-native-debug`, `windows-native-safe` | build with the native back end for x86-64 Windows, in Checked mode as `native` does, in each test's own mode and as Safe builds, and run under Wine, which has to move each program to another address, as Windows does | `x86_64-w64-mingw32-gcc`, `wine` |
| `wasi-native`, `wasi-native-debug`, `wasi-native-safe` | build with the native back end for `wasm32-wasi`, in Checked mode as `native` does, in each test's own mode and as Safe builds, and run under Wasmtime | as `wasi` |

```sh
GAMMA_TEST_LANE=aarch64 tools/test.sh lanes/
```

CI also runs the tests of the `etc` libraries as Safe builds, which covers C libraries that
keep pointers and call back: `GAMMA_TEST_FLAGS=--mode=safe tools/test.sh` in `etc/`.
`etc/tools/test-asan.sh` tests SQLite and libyaml once more, built with AddressSanitizer, which
checks the C code (it needs gcc, `tclsh` and the package sources of Debian or Ubuntu).

`GAMMA_TEST_SAFE=1 tools/test.sh conformance/` also adds the Safe lane to the conformance
suite itself: every `run` and `test` test in the default or Checked mode also runs as a Safe
build and must match. Mark a test that differs by design (for example one that depends on a
Debug-only trap or on the size of a stack) with `//! safe: skip <reason>`. A test of what only
one system does names it with `//! os: linux`, and one of what only 64-bit systems do has
`//! ptr_bits: 64`. Write tests so that
they print the same on both byte orders: use `@target.endian` in a `when` where a program
inspects its own memory, or mark the test `//! endian:`. The generated C and the runtime must
have no undefined behavior in any build mode; a test that does on purpose what C calls
undefined (calling a function through a pointer re-typed to its C ABI split, which Clang's
sanitizer reports) is marked `//! ubsan: skip <reason>`. Nor may they have memory errors or
leaks; a test whose behavior AddressSanitizer changes by design (a stack overflow, which it
reports itself instead of the trap, as these builds have no stack probes) is marked
`//! asan: skip <reason>`. On x86-64 and AArch64 Linux, macOS and Windows the `run` and `test` tests also run through the
native back end, in their own mode; a test of something it does not have yet is marked
`//! native_backend: skip <reason>`. The runtime tells the sanitizer of every switch between fibers
(`__sanitizer_start_switch_fiber`), so fibers on stacks of any kind are checked like the
thread's own. CI has a job for each lane (the s390x one also runs the C runtime tests, the
WASI one the `wasi` suite, the `ubsan` one both gcc and Clang and the runtime tests under
the sanitizer), except `asan`: it is slow, so the release workflow runs it (with gcc and
Clang, the runtime tests, and a sanitized compiler building itself and running the
`conformance` suite) before it publishes a release. Run that workflow by hand to run it on any branch.

The `cross` suite checks the toolchain variables and target detection; most of it needs
`clang`. `CC` and `CFLAGS` select the C compiler the suites use, and `GAMMA_RUNNER` names an
emulator that starts executables built for another platform.

### Windows

The Windows jobs cross-build `gamma.exe` and `harness.exe` on Linux and run the harness on a
Windows runner (`GAMMA_TEST_COMPILER` and `GAMMA_TEST_HARNESS`). x86-64 uses MinGW-w64 gcc
(`gcc-mingw-w64-x86-64`); ARM64 uses Zig's Clang through `tools/zig-cc-windows-arm64.sh`
(`pip install ziglang`), since MinGW-w64 gcc does not target ARM64:

```sh
gamma build compiler --target=x86_64-w64-mingw32 -o gamma.exe
CC=tools/zig-cc-windows-arm64.sh gamma build compiler --target=aarch64-w64-mingw32 -o gamma-arm64.exe
```

Where the heap of Windows puts blocks differs from run to run. `tools/windows-heap-runs.sh`
runs the tests of C's heap in Safe builds many times on the x86-64 runner, and prints the
stacks of a run that takes too long.

Without a Windows machine, the x86-64 executables run under Wine (`apt-get install wine64`)
with the interpreter, which covers the Windows system calls of the runtime and the library
but not the C back end (no C compiler runs inside Wine): wrap `wine harness.exe` in a script
and run

```sh
GAMMA_TEST_C=0 GAMMA_TEST_COMPILER='Z:\path\to\gamma.exe' GAMMA_TEST_HARNESS=./wine-harness \
    tools/test.sh conformance/
```

The tests that need a C compiler (foreign code, `stage: test`) then fail with "cannot run the
C compiler". Wine needs `$XDG_RUNTIME_DIR` (or `/run/user/<uid>`) to exist; without it, it
aborts at start with `free(): invalid pointer`.

### Examples

The programs in `examples/` are run by the `examples` suite on every back end (the
interpreter, C and, on x86-64 and AArch64 Linux, macOS and Windows, the native one). Each run of an example is a file
`tests/examples/<case>.run`, naming the example and giving its arguments, standard input and
expected exit status, next to the expected output `<case>.stdout`; the format is described
in the header of
[`tests/harness/examples/examples.gm`](../tests/harness/examples/examples.gm). A new example
needs at least one case (a test checks this) and must be formatted with `gamma fmt`.
Programs run with `examples/` as their working directory, so a case's paths are the ones the
example's doc comment tells readers to type. A case for an example that runs other programs
(`sh`, `sleep`) takes `os: unix`, and is skipped on other systems. `BLESS=1` rewrites the
`.stdout` files:

```sh
tools/test.sh --filter wordfreq examples/
```

### Documentation examples

The code blocks of the primer (`docs/primer.md`, printed by `gamma primer`) and of the guide
(the numbered chapters and the guides for C, Rust and Zig programmers in `docs/guide/`),
and those in the doc
comments (`///`, `//!`) of every `.gm` file under `lib/`, are checked by the
`doc_examples` suite. In a doc comment every code block must be fenced and name its
language (```` ```gamma test ````, ```` ```text ````, ...): an indented or untagged block is
an error, so no library example goes unchecked. Prefer a `gamma test` block that shows a
call and its result with `expect_eq`; for an API that cannot run in a test (the network,
say), a `gamma` block without `main` still type-checks the functions in it. Regenerate
`docs/std/` afterwards. A block tagged `gamma` is a whole program that must be formatted
(`gamma fmt --check`) and must run with `gamma run --backend=interp` and with
`gamma run --backend=c`, printing what the `output` block after it shows; one that declares no
`main` is a library, which must be formatted and pass `gamma check`; `gamma test` blocks
must pass `gamma test` (through C); `gamma error` blocks must be rejected with errors exactly
on the lines marked `// error:`. A block that uses an earlier block's declarations is tagged
`gamma continued` (or `gamma error continued`): it is checked with the code of every earlier
library block of its document in front of it. `gamma fragment` blocks are not checked, so use
them only for code that cannot stand alone: statements, sketches that assume code the page
does not show, and code for another target. The format is
described in the header of
[`tests/harness/doc_examples/doc_examples.gm`](../tests/harness/doc_examples/doc_examples.gm),
and tests are named `<document>:<line>`:

```sh
tools/test.sh --filter for-rust doc_examples/
tools/test.sh --filter lib/std/fiber doc_examples/
```

## Benchmarks

`bench/benches.gm` holds `bench` declarations, run with `gamma bench bench/` (see
`bench/README.md`); `bench/programs/` holds small programs that exercise the call, effect and allocation paths. On pull requests CI runs `tools/bench-compare.sh` to compare the
benchmarks of the branch with those of its base; the job only reports, it never fails.

### Profiling the compiler

The compiler's work is spread over many small functions, so measure before changing it.
Wall times of a second or two vary by 5 to 10% between runs; instruction counts under
`valgrind --tool=callgrind` do not, and they show small gains reliably:

```sh
gamma build -g compiler -o /tmp/prof/gamma        # debug information for function names
valgrind --tool=callgrind --callgrind-out-file=/tmp/prof/check.out /tmp/prof/gamma check compiler
callgrind_annotate /tmp/prof/check.out | head -40
```

`check compiler`, `lint compiler` and `build --emit-c compiler -o FILE` exercise the front
end, the lint rules and the C back end without the C compiler's time. With `-g` the
functions are listed by the Gamma file and line where they are defined; functions of the
core library (`lib/core`) have no line information and appear under their C names
(`gm_f_<name>_<hash>`, which start with the Gamma name). Inclusive costs
(`--inclusive=yes`) are not meaningful for recursive functions, which most of the
compiler's passes are: compare the totals of two builds instead. A change to the code
generator shows in the compiler's own speed only one generation later, in a compiler built
by a compiler that has the change.

A build without `-g` can be profiled too, and it is the code that is shipped: a build as
large as the compiler is split into a unit per source file, which gives every function an
external symbol named after it (`gm_f_<name>_<hash>`), so the profile is readable without
debug information. The number of calls of each function is in the profile as well
(`callgrind_annotate --tree=caller`, or the `calls=` lines of the output file): cost per
call tells a function that is slow from one that is called too often, and a single call
with a large cost of its own is usually a loop over all pairs of something.

## Generated files

`lib/std/text/tables.gm` and the conformance test `tests/conformance/run/std_text_ucd.gm`
are generated from the Unicode Character Database by `tools/gen_text_tables.py` (Python 3,
standard library only). To move to a new Unicode version, download the files the script
lists from `https://www.unicode.org/Public/<version>/ucd/` and run it from the
repository root with the download directory as its argument. It checks the assumptions
`std/text` makes about the properties and fails if a new version breaks them.

The table of powers of ten in `gm_shortest` (`runtime/rt_format.c`, the shortest-digits float
printer) is generated by `tools/gen_float_table.py` (Python 3, standard library only), which
also checks the integer approximations of the logarithms the C code uses. The
interpreter (`compiler/interp/`) computes the same table at start-up. The algorithm is
Schubfach; both implementations are tested against a slow search over the exact decimal
expansion, which defines the result (spec §21.6.1).

## The bootstrap seed

`bootstrap/seed/` is the C that `gamma` generates for itself, from which
`bootstrap/build.sh` builds `gamma` with only a C compiler (`bootstrap/README.md`). It is
generated, never edited: `bootstrap/seed/SOURCE` names the git trees of `compiler/`,
`lib/` and `runtime/` it comes from, and the CI job "Bootstrap: linux-x86_64 (ubuntu-latest)" fails if the
seed is not exactly what the compiler of those trees generates for them
(`bootstrap/verify.sh [GAMMA0]`), if it no longer builds the current compiler, or if that
build is not a fixed point.

Refresh the seed when the compiler's sources stop building with it, or when the build
from it has become slow (the seed's objects are reused for the source files that have not
changed since, so an old seed means compiling much of the compiler twice): commit the change to
`compiler/`, `lib/` or `runtime/`, then run `tools/refresh-seed.sh [GAMMA]` and commit
`bootstrap/seed/`. The script builds the compiler from the current seed (or with the
`gamma` given as its argument, such as one built by `gamma build compiler`), has it build
itself, and writes the units that compiler generates for itself, each named after the
hash of its text. Because a refreshed seed has
to be built by the previous one, a change that has the compiler's own sources use a new
language feature comes in two steps: first teach the compiler the feature and refresh the
seed, then use the feature in `compiler/`. The core library counts as the compiler's own source
here: a new intrinsic that `lib/core/prelude.gm` calls (for a new operation of `Fs` or
`Proc`, say) cannot be built by a compiler that lacks it. Build such a change in two
stages locally: first a compiler from a tree that has the intrinsic in `compiler/` and
`runtime/` but leaves the prelude as it was, then, with that compiler, the full change;
refresh the seed with the second compiler (`tools/refresh-seed.sh path/to/it`) in the same
change. Other changes leave the
seed alone, which keeps the repository from growing with every change. Each seed is
exactly what the previous seed's compiler generates, which ties the chain to the last
compiler built by the Rust reference implementation (see
[self-hosting.md](self-hosting.md#retiring-the-reference)).

## Releases

A release is a tag `vX.Y.Z` on `main` whose version matches `version` in
`compiler/gamma.toml`. Pushing the tag runs `.github/workflows/release.yml`, which:

1. builds `gamma` for linux-x86_64, linux-aarch64, macos-x86_64 and macos-aarch64. On each
   runner `bootstrap/build.sh` builds it from the seed, and that compiler then builds the
   release binary in Fast mode (`gamma build --mode=fast compiler`). The Linux binaries
   are built on Ubuntu 22.04 so that they run with older glibc versions. The Windows
   binary (windows-x86_64) is cross-compiled on Linux by the Linux release `gamma` with
   MinGW-w64 (`gamma build compiler --target=x86_64-w64-mingw32`);
2. packages each with `tools/package-release.sh <asset> <gamma binary> <dir>` as
   `gamma-<asset>.tar.gz` (a `.zip` on Windows) plus a `.sha256` file. The archive is an
   installation prefix: `bin/gamma`, `lib/gamma/std`, `lib/gamma/core`, `lib/gamma/runtime`
   (`gm_rt.c`, `gm_rt.h`, `rt_*.c` and the debugger scripts) and `lib/gamma/doc` (the
   specification and the primer), which an installed compiler finds relative to its own path,
   `LICENSE` and `README.md`;
3. smoke-tests each archive with `tools/smoke-release.sh`: it starts the unpacked `gamma`
   through `PATH` from another directory, with the source tree's libraries and runtime
   hidden, checks `gamma spec` and `gamma primer`, and runs a program on the interpreter,
   through C, with the native back end on x86-64 Linux, and as a built executable;
   the Windows archive is checked on a Windows runner with MinGW-w64 gcc. See
   [architecture.md](architecture.md#installation-layout);
4. checks that the CI workflow passed on the tagged commit (a tag on a commit whose CI
   failed or never ran publishes nothing), records a build provenance attestation for each
   archive (`gh attestation verify <archive> --repo chroma04/gamma-lang` checks one), and
   creates the GitHub release with the archives, their `.sha256` files, `SHA256SUMS`, `tools/install.sh` and
   `tools/install.ps1`. It does so only if the AddressSanitizer job passes too.

To cut a release, follow [`versioning.md`](versioning.md): in short, update
`CHANGELOG.md`, bump `version` in `compiler/gamma.toml` and in the files that
`invariants/every_version_is_the_compiler_version` names (it fails until they agree), merge that, then
`git tag vX.Y.Z && git push origin vX.Y.Z`. Running the workflow by hand
(workflow dispatch) builds and checks the archives without publishing anything, which is a
good test after changing the workflow or the packaging script.

`tools/install.sh` downloads the archive for the machine it runs on, checks its checksum and
installs it under `$GAMMA_INSTALL` (default `~/.gamma`). `GAMMA_VERSION` picks a release and
`GAMMA_DOWNLOAD` a different download directory; `GAMMA_DOWNLOAD=file:///path/to/dist` tests
the script against archives built locally. To try it: `bootstrap/build.sh`, then
`tools/package-release.sh linux-x86_64 target/bootstrap/gamma dist` and
`GAMMA_DOWNLOAD=file://$PWD/dist GAMMA_INSTALL=/tmp/prefix sh tools/install.sh`.
`tools/install.ps1` does the same on Windows.

## The etc libraries

`etc/` is the package `etc`: libraries that are not part of the standard library, several
of them over C libraries (SQLite, OpenSSL, libyaml, PCRE2, liblzma, libbz2, SDL 2). Programs
depend on it as `etc = { git = "https://github.com/chroma04/gamma-lang", subdir = "etc", foreign = true }`,
and it is released with Gamma, so `etc/gamma.toml` has the compiler's version. It has its
own rules in `etc/AGENTS.md` and its own test script: from `etc/`,
`GAMMA=../target/bootstrap/gamma tools/test.sh [MODULE...]` runs the modules' tests, their
doc examples and `tools/check-conventions.sh`. The `etc` CI job installs the C libraries and
runs that, `gamma fmt --check`, and the tests of the programs in `etc/examples/`, so run it
before changing anything the libraries use. A library that needs only libc and is general
enough may belong in `lib/std` instead (see the scope of the standard library in the
specification).

## The editor grammars

`editors/vscode` (TextMate grammar and its scope tests) and `editors/tree-sitter-gamma`
need Node.js; CI runs `npm ci && npm test` in both, checks that the generated tree-sitter
parser is up to date (`npx tree-sitter generate`) and that it parses the standard library and
every conformance test the compiler accepts. Change the grammars along with the language's syntax; see
`editors/README.md`.

## Fuzzing

`fuzz/` holds the libFuzzer targets of `gamma`. Fuzzing needs a built `gamma` and clang with
libFuzzer (on Debian and Ubuntu, `apt install clang libclang-rt-dev`). Each target is a Gamma
program that imports the modules of `compiler/` through a path dependency (`fuzz/gamma.toml`)
and feeds arbitrary input to one part of the compiler:

| Target | Input and checks |
| --- | --- |
| `parse` | text, lexed and parsed |
| `fmt` | text the parser accepts is formatted, and the result must format to itself |
| `check` | text as a single-file program through the whole front end (name resolution, type checking, lowering), with the real standard library from `lib/std` of the source tree |
| `lower` | as `check`, and a program that checks cleanly also through the back end: preparation for code generation and the C it generates, in a Debug and a Fast configuration |
| `manifest` | text as a `gamma.toml` and as a `gamma.lock` (an accepted lock must name no path outside the package store) |
| `archive` | bytes unpacked as a package archive into a scratch directory; nothing may be written outside it |

Diagnostics for invalid input are expected; traps, stack overflows, hangs and quadratic
blowups are bugs.

How a Gamma program becomes a libFuzzer target: `gamma build --emit-c` writes the C of the
program, and `build.sh` compiles it with `-fsanitize=fuzzer-no-link` (coverage
instrumentation, plus `address` for every target but `check` and `lower`) and links it with libFuzzer's
driver library without its `main`. The generated C defines `main`, which `build.sh` renames
(`-Dmain=gm_program_main`) so that `shim.c` can own the real one. It starts the Gamma program,
whose `main` sets up the runtime and the ambient handlers and then calls
`LLVMFuzzerRunDriver`; libFuzzer calls an `#export`ed Gamma function (§19.4) for every input.
`harness/harness.gm` runs each input in a fresh arena under the default handlers and fixes the
environment variables the compiler reads (`GAMMA_STD`, `GAMMA_CORE`, `GAMMA_RUNTIME`). A trap
ends the process with status 134 through `exit`, which libFuzzer reports as "fuzz target
exited" and records as a crash input like any other; a stack overflow is a signal and a hang
is libFuzzer's timeout.

```sh
GAMMA=target/bootstrap/gamma fuzz/build.sh        # every target; or name some: build.sh parse fmt
fuzz/seed.sh                                      # corpus: the repository's sources, manifests and sample archives
fuzz/run.sh parse -max_total_time=600             # options of the kind of target, then yours
fuzz/run.sh check -max_total_time=600 -jobs=4 -workers=4
fuzz/run.sh parse fuzz/artifacts/parse/crash-0123 # reproduce an input
fuzz/smoke.sh 30                                  # build all, run each for 30 s; fails on a crash
```

`build.sh` reads `GAMMA` (default `gamma` on `PATH`), `CLANG`, `MODE` (default `checked`),
`SAN` and `OPT`; `run.sh` reads `GAMMA_STD` and `GAMMA_RUNTIME` (default: those of the source
tree) and passes everything after the target to libFuzzer. `seed.sh` runs `seed-sources.sh`,
which copies the Gamma sources (the library, the examples and the conformance tests) and the
manifests and lockfiles of the repository into `fuzz/corpus/TARGET`, and adds a few package
archives for the `archive` target (a valid one and the kinds the unpacker must refuse). The
`check` and `lower` targets load and check the standard library for every input, so they are
slow (tens of inputs per second); `-jobs` and `-workers` use several cores, and `build.sh`
builds them without a sanitizer by default.

Seeds are in `fuzz/corpus/TARGET`, new inputs go to `fuzz/found/TARGET` and crashing inputs to
`fuzz/artifacts/TARGET`; none of them is checked in. `build.sh selftest` builds a target that
traps, overflows the stack and hangs on purpose, to check that each is recorded (see
`selftest.gm`). To turn a crash into a regression test, shrink it with `-minimize_crash=1`,
fix the bug, and add the small input as a conformance test (for example
`tests/conformance/parse/<name>.gm` with `//! stage: parse` and `//~ ERROR` annotations, or
`tests/conformance/check/<name>.gm` with `//! stage: check`) or a unit test in the module
concerned. CI builds every target and runs each for 30 seconds on the seed corpus
(`fuzz/smoke.sh 30`).

## Differential testing

`tools/difftest/` is a small Gamma program (a package of its own) that generates random programs and checks that every back end gives the
same result. A seed determines a program: well-typed, terminating (loops have constant
bounds, calls only go to earlier functions, recursion is bounded by a depth argument),
and covering integers of all widths from 8 to 64 bits with checked, wrapping, saturating
and optional-result operators and conversions, comparisons, boolean logic, `if`, `while`
and `for`, local variables and assignment, functions and bounded recursion, structs,
arrays, enums and `match`, optionals and results with `try`, and `print`. Checked
operations may trap; the back ends must then trap in the same way.

Ten optional areas are switched on per program by the seed (so some programs stay small and
focused), and the generator keeps them well typed and terminating:

- **Generics**: generic functions with inferred or written type arguments instantiated at
  many integer types (`g_pick(T: type, a: T, b: T, c: bool)`, constrained `Ord` and `Int`
  functions, a generic function that takes a closure capturing variables) and the generic
  struct `Pair(T)` with functions taking pointers to it.
- **Strings**: literals (empty, UTF-8, escapes), `.len`, `first`, `get`, `index_of`,
  in-bounds slicing, comparison and `is`, `starts_with`, `std/str` (`find`, `count`, `trim`,
  `parse_int`, ...), and strings built in a growable buffer with `write` templates (padding,
  alignment), also in loops, which needs the `Alloc` effect. A string that points into such a
  buffer is never reassigned or returned, since its scope frees the buffer.
- **Effects and handlers**: a user-defined effect `Ev` with a `fn` operation, an `esc`
  operation (the handler prints and breaks out of the `with` with a value) and a counter
  captured by the handler, and an effect `Co` with `ctl` operations whose handler resumes
  with values or cancels the suspended code and leaves the `with`, running on a fiber stack
  (`with h on stack { ... }`). Functions declare `needs Ev` / `needs Co`, and are only called
  where the effect is available or after `main` installs handlers; `with` blocks nest, so
  exits cross fibers and handlers perform `Ev` handled further out.
- **Fibers**: producer and consumer tasks that talk through `std/fiber/channel` under the
  cooperative scheduler of `std/fiber` (`fiber.spawn`, `fiber.Sched.yield_now`, `fiber.Sched.join`).
  Scheduling is round-robin and uses no clock, so the output is deterministic.
- **Memory**: a function over heap and arena slices, element pointers, a list and a
  struct with a slice field (`tools/difftest/memory`): allocations, copies, sub-slices,
  `free`, `push`, `a.deinit()`, reads and writes, fields replaced directly or in a call,
  calls whose result is `#tied` to an argument or that `#invalidates` one, under `if`,
  `for`, nested `with a.allocator()` and `with h0` (a heap allocator), `with`s whose
  handler leaves them, goes on with or leaves a loop, and `defer free(..)`. The generator simulates every run of it and leaves out each statement
  that would use memory that has ended, so the function is correct; `main` calls it first.
  It has a random source of its own, so the rest of a seed's program does not depend on it.
- **Enums and tags**: a simple enum `Dk` with an explicit tag type and gaps between its tag
  values, its tags (`T(d)`), `?Dk(x)` from integers of any type, an array indexed by it,
  `@variants` and `@variant_name`, `match` on it with alternatives, `match` on integers with
  ranges, alternatives and `where` guards, compile-time value parameters (`const K: u8`,
  `const N: usize` sizing an array, `const D: Dk`), and `for` and `while` loops with `=>`
  bodies. Like memory, it is chosen by a random source of its own, so a seed without it
  gives the same program as before it existed.
- **Control flow and bit structs**: a `#bits` struct `Bf` with a nested `#bits` field and a
  layout chosen by the seed (construction, `Bf(..u)`, field reads and assignments, `U(m)`,
  `m.bits(U)`, `&`, `|`, `~`); arrays of `P` sliced and passed to functions that fold and
  update the elements (`[]const P`, `[]P`); labeled loops whose inner `while` or iterator
  loop leaves by `break` and `continue` to the outer label; an iterator `it_walk` with a
  result and `defer`s, left by `break` with a value; and a function `dfr` of random nested
  blocks and loops (ranges and `it_walk`) with `defer`, `errdefer`, `try`, `return`,
  `break` and `continue` (labeled or not), each cleanup folding its id or a variable's
  current value into a log, so the result shows the order cleanups run in. `main` calls
  `dfr` first, with several keys. It also has a random source of its own.
- **Vectors, floats and closures**: a `#simd` vector of integer lanes (2, 4 or 8 lanes of a
  type the seed picks) built from lanes or a fill, with wrapping and checked lane operators,
  `min`/`max`, shuffles of one and two vectors, comparison masks with `select`, `count`,
  `any` and `all`, and reductions; a `#simd` vector of four float lanes (arithmetic, `abs`,
  `sqrt`, `min`/`max`, reductions, conversion to integer lanes); a `#vec` math vector of
  three integers (checked `+`/`-`, `min`, `abs`, `dot`); a `#soa` array of a struct with an
  integer and a float field, written element by element and field by field and folded
  through `#soa []const` slices; the float methods `sqrt`, `abs`, `min`, `max`, `is_nan`,
  `is_inf`, `is_finite`, `sign_bit` (never of a NaN, whose sign is unspecified), and the conversions `sat`, `checked`, `trunc`,
  `round`, `floor` and `ceil` to integers; closures made in a loop that capture its variable
  and a local and are called twice; and labeled `with` expressions left by `break` to the
  label from a loop in the body, by an `esc` clause of their own handler, and by an `esc`
  clause of a nested `with`'s handler. It has a random source of its own too.
- **Edges of bounds checks**: probes that compare an index with a length and then change
  what the comparison was about, the index (directly, through a pointer, in a callee or in
  a loop), the slice, or the meaning of the test (`<=`, the failing branch, `or`, a signed
  comparison, another slice's length), with indices from `main` near the lengths
  (`tools/difftest/edges`). They test the removal of checks that comparisons prove
  (`compiler/lir/checks.gm`). `main` calls them last, since they often trap; the area has
  a random source of its own.
- **Loops over arrays**: functions with one loop over slices of integers or floats
  (`tools/difftest/arrays`) that computes elements, stores some of them, counts, adds up, picks
  the smallest or the largest, stops early or goes over the rows of a table, with random
  expressions and conditions over the elements. Each is called with several lengths and offsets,
  also on overlapping slices of one array. They test the loops that the native back end does on
  vector registers (`compiler/native/vectorize.gm`). It has a random source of its own too.

**The dead-value oracle.** For every seed, the whole memory function, statements that use
ended memory included, is also written to `oracle.gm` and checked with `gamma check`,
which tests the rules of spec §15.6 and §15.7 (`docs/design/compile-time-memory-safety.md`,
section 10). The generator holds a model of those rules, written from the spec, and a
simulation of every run of the function, for each value of its parameters (two
conditions, a loop count of 0, 1 or 2). The errors `gamma check` reports must be at
exactly the lines the model rejects, and every reported line that runs must use ended
memory each time it runs (a pointer into a list ends at any `push`, as its contract
says): what the rules reject must be wrong on every path. A failure names the lines and
what is wrong with each; decide from the spec whether the model, the checker or the spec is
wrong. `--oracle-only` checks only the oracle programs (10,000 seeds take about half a minute on four cores);
`--print-oracle SEED` prints one.

Each program runs with the interpreter (`gamma run --backend=interp`) twice, and with the
C back end (`gamma run --backend=c`) compiled by every C compiler listed in `--cc` (default:
gcc and clang; compilers that are not installed are skipped) and, on x86-64 and AArch64 Linux, with the
native back end (`native` in the same list). `native-aarch64`, only if listed, is the native back
end for AArch64, under `qemu-aarch64`, `native-windows` for x86-64 Windows, under Wine, and `native-wasi` for WebAssembly, under Wasmtime. Standard output, standard
error (with the program's path replaced by `FILE`) and the exit status must be equal. The
reference, `interp`, runs with `GAMMA_KEEP_CHECKS=1`, which keeps every bounds and slicing
check; `interp-elided` and the compiled runs have the checks that comparisons prove removed. All
back ends run the same lowered code, so a check removed wrongly makes them agree with each
other: only the reference shows it.

```sh
bootstrap/build.sh                        # the gamma executable it tests
target/bootstrap/gamma build tools/difftest -o target/difftest
target/difftest --start 0 --count 1000      # seeds 0..1000, in parallel
target/difftest --print 17                  # show the program of seed 17
target/difftest --save 17 /tmp/p.gm         # write it to a file
target/difftest --oracle-only --count 10000 # only the dead-value oracle
target/difftest --reduce /tmp/p.gm          # shrink a program that disagrees
```

Programs on which the back ends disagree are kept in the work directory (`--work`, by
default `difftest/` in the system temporary directory) and reported with every
configuration's output; `--reduce` deletes lines while the same back ends keep disagreeing and writes
`<file>.min.gm`. A program that the compiler rejects is reported too, since the
generator should never produce one. `--mode=checked` tests Checked builds, `--gamma`
(or `$GAMMA`, else `bootstrap/gamma` next to the `difftest` executable, else
`target/bootstrap/gamma`) selects the executable. To turn a disagreement into a regression test, decide
from the specification which side is wrong, fix it, and add the reduced program as
`tests/conformance/run/<name>.gm`, which runs on both back ends. Like fuzzing,
differential testing is not part of the main test job, but CI runs it in its own job
("Fuzz: back ends", Ubuntu only): it builds `gamma` from the seed and `difftest` with it,
runs fixed seeds 0..600 (reproducible anywhere), and then seeds starting at a point that moves
with the run number, so successive runs cover new programs. Some batches compare the
interpreter, gcc, clang and the native back end; the others test the native back end's Checked
and Safe builds. A failure prints the seed and every configuration's output; `difftest --print
SEED` shows the program and `--reduce` shrinks it. The job takes a few minutes. The generated
programs also go through a second parser: the "Check: editor grammars" job parses 300 of them
(a different range on each run) with the tree-sitter grammar, which must accept every one
(`editors/tree-sitter-gamma/README.md`).

## The proofs

`proofs/` has proofs in Lean 4 about a core of Gamma (its type system is sound, deferred
expressions run once, handlers do not intercept by accident, an empty effect set means pure) and
about two analyses of the compiler (the removal of bounds checks, dead values); a TLA+ model of
how Safe builds reclaim memory; and `proofs/compare.sh`, which checks on random programs that
the machine of the proofs and the compiler do the same.
[`proofs/README.md`](../proofs/README.md) says what is proved, what is assumed, and how to run
all three. They need Lean and TLC, which nothing else does; the CI job "Check: proofs" runs them. Change
the model and its proof together with

- a rule that the core has (second-class functions, effects and handlers, loops, `defer`,
  continuations, pointers): `GammaCore/Syntax.lean`, `Machine.lean`;
- `compiler/lir/checks.gm`: `GammaCore/Checks.lean`;
- `compiler/check/dead*.gm`, or spec §15.6 and §15.7: `GammaCore/DeadValues.lean`;
- "Reclaiming memory" in `runtime/rt_safe.c` or the access check in `runtime/gm_rt.h`:
  `reclaim/Reclaim.tla`.

## The website

`web/` holds the website: a generator that renders the guide, the specification, the
library reference and these documents into pages, and a playground that runs the
interpreter, compiled to WebAssembly, in the browser. Both are built with `gamma`
(`web/gen`, `web/play`; see below). The *Website* workflow builds `gamma` from the seed, then the site, on
every pull request (failing on a broken internal link, on a `|` inside code in a table row,
or on a playground example that does not run) and publishes it from `main`. [`web/README.md`](../web/README.md) explains
how to build and preview it locally.

The interpreter in `compiler/` must keep building for `wasm32-wasi`, since the playground
is built from it: code that needs threads or the C compiler must not be reached from the
playground's `main` (`web/play/main.gm`). `web/check.mjs` runs every example of the
playground's menu in the built module.

## The specification

`gamma-spec.md` is the definition of the language. If an implementation question
reveals a contradiction, gap or impractical rule in the specification, fix the
specification in the same change (keeping it self-consistent and updating its
examples), rather than letting the implementation silently diverge.

The specification says what Gamma is. Why it is that way belongs in the design documents
in [`docs/design/`](design/README.md), one per topic: when a change settles a design
question or rejects an alternative, record the reasoning there, under the topic it
belongs to, and keep the specification to the rule and at most a short *Rationale* aside.

## Code style

- Follow the existing structure of `compiler/` (see [`architecture.md`](architecture.md)).
- Public items get doc comments; other comments explain *why*, not *what*.
- Diagnostics follow chapter 23 of the specification: every compile error is a rule
  of the specification (an implementation limit says so), and hints come from the
  program and the specification only, never from guesses about other languages or
  look-alike characters beyond those §23.4 lists. They are lowercase, name the
  construct involved, and suggest a fix when the rule leaves one. When the fix is a mechanical edit that is right whenever
  the diagnostic is, attach it too (`add_fix` in `compiler/diag/`), so that `gamma fix` and
  the language server can apply it; when there are several reasonable edits, attach
  each (`gamma fix` then leaves the choice to the programmer). Test it in
  the `fix` suite.
- No trap on user-controlled input: report a diagnostic instead.
