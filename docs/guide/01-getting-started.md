# 1. Getting started

[Contents](README.md) · [Next: Basics](02-basics.md)

This chapter shows the smallest Gamma program, explains what you can do with the `gamma` tool today, and sketches how source files and modules fit together.

One idea runs through everything that follows: in Gamma, **everything a function depends on appears in its signature**. You will see it in the very first program, whose `needs Out` says that it writes output.

## Hello, world

```gamma
main :: fn() needs Out {
    print("hello, world\n")
}
```

Four things are happening here, and each one comes back in later chapters.

- `main :: ...` **binds a name**. In Gamma, `::` introduces an immutable binding, and everything at the top level of a file is one: functions, types, constants, imports. There is no separate "function declaration" syntax; a function is a value written as `fn(...) { ... }` and given a name with `::`.
- `fn()` is a function with no parameters and no `-> T`, so it returns `()` (the unit value).
- `needs Out` is the function's **effect set**. It says "this function may perform output, and the caller must provide something to handle it". `print` performs the `Out` effect, so any function that calls `print` must either list `Out` or handle it. For `main`, the runtime installs a default handler that writes to standard output, so `needs Out` is all it takes. Leave it off and the program is rejected: Gamma does not allow I/O to happen without the signature saying so. [Chapter 7](07-effects.md) explains effects fully.
- `print("hello, world\n")` writes the string. There is no implicit newline, and adjacent string literals are never concatenated.

`print` takes a template with `{}` placeholders, followed by one value for each placeholder:

```gamma
square :: fn(x: i32) -> i32 => x * x

main :: fn() needs Out {
    n :: 12;
    print("{}\n", square(n));
    print("{} squared is {}\n", n, square(n))
}
```

The placeholder count is checked at compile time against the values. (`print` is not a C-style variadic function: its values are a *rest parameter*, a typed tuple, as [chapter 6](06-functions.md) explains.) Every type has a fixed, structural display format (integers in decimal, structs as `Name(field: value, ...)`, enums as `.Name`, and so on); see §21.6.1 of the [specification][s21].

A placeholder can carry a format spec after a colon, for tables and numbers: a width and alignment (`{:>8}`, `{:<12}`, `{:^5}`, with a fill character as in `{:*>8}`), a sign or zero padding (`{:+}`, `{:05}`), an integer base (`{:x}`, `{:#X}`, `{:b}`, `{:o}`, and `{:d}` for decimal), and for floats a precision or scientific notation (`{:.2}`, `{:e}`, `{:.3e}`):

```gamma fragment
print("{:<8}|{:>6}|{:8.2}\n", "apples", 12, 0.8333);    // apples  |    12|    0.83
print("{:#06x} {:+} {:b}\n", 255, 5, 5)                  // 0x00ff +5 101
```

A spec that does not fit the argument (`{:x}` on a float) is a compile error.

A `string` is a slice of bytes (`[]const u8`), and `{}` writes a byte slice as text. To see bytes as numbers, give an integer kind: on an array or slice of integers, `d`, `x`, `X`, `o` and `b` apply to each element, with the rest of the spec:

```gamma fragment
digest :: [_]u8(0xde, 0xad, 0x41, 0x42);
print("{:d}\n", digest[..]);       // [222, 173, 65, 66]
print("{:02x}\n", digest[..])      // [de, ad, 41, 42]
```

`{:q}` writes a string quoted, with escapes, as it is written inside a struct or array: `print("{:q}", "a\tb\n")` writes `"a\tb\n"`, which shows whitespace and control bytes that would otherwise be invisible; a byte that is not part of valid UTF-8 is written `\xHH`. A placeholder may also name its value by position, counting from zero, to write a value more than once or in another order: `print("{1} {0} {1}", a, b)`. A template numbers all its placeholders or none, and every value must be written by at least one of them. The values are evaluated once, in order, however often they are written.

### Returning a status

`main` has three permitted shapes (§3.7 of the [specification][s3]). The effect set may be anything drawn from the ambient effects (`Alloc`, `Out`, `Err`, `In`, `Clock`, `Rand`, `Fs`, `Net`, `Proc`, `Env`, `Sys`):

```gamma fragment
// 1. no result: exit status 0
main :: fn() needs Out { ... }

// 2. an exit status
main :: fn() -> u8 needs Out {
    print("something went wrong\n");
    return 2
}

// 3. a result: success exits with 0, an error prints its type and variant
//    to standard error and exits with 1
main :: fn() -> E!() needs Out { ... }
```

(Only one `main` can exist in a module, of course; the three are alternatives.) Chapter 5 covers the `E!()` form.

## Installing

Prebuilt releases for Linux and macOS (x86_64 and arm64) and Windows (x86_64) are attached to each [GitHub release](https://github.com/chroma04/gamma-lang/releases). On Linux and macOS:

```sh
curl -fsSL https://github.com/chroma04/gamma-lang/releases/latest/download/install.sh | sh
```

The script checks the download against its checksum and installs the compiler as `~/.gamma/bin/gamma` and the standard library in `~/.gamma/lib/gamma/std`; set `GAMMA_INSTALL` to use another prefix and `GAMMA_VERSION` (such as `v0.8.0`) to install a particular release. Add `~/.gamma/bin` to your `PATH` (the script prints the line to use). The compiler finds the standard library relative to its own location, so nothing else needs configuring; set `GAMMA_STD` to a directory of `std` modules to use a different copy. Building and running programs (`gamma build`, `run`, `test`, `bench`) needs a C compiler (`cc`, `gcc` or `clang`); only `--backend=interp` (of `run`, `test` and `bench`) and `gamma repl` do without one. [Windows](#installing-and-using-it-on-windows) has its own installer.

To build from source instead, you need only a C compiler: the repository holds the compiler as C, generated by an earlier version of itself.

```sh
bootstrap/build.sh
target/bootstrap/gamma help
```

A binary built this way finds the standard library in the `lib/std` directory of the source tree it was built from.

## The `gamma` tool

```text
gamma run hello.gm         compile the program and run it (--backend=interp: interpret it)
gamma build hello.gm       compile it to a native executable `hello` (-o picks the name; for a directory `app`: `app/app`)
gamma check hello.gm       type-check without running
gamma fix hello.gm         apply the fixes the compiler's errors suggest, where there is one
gamma lint hello.gm        warn about code that is probably a mistake or has a simpler form
gamma test hello.gm        run the `test` declarations (see Tests below)
gamma bench hello.gm       run the `bench` declarations and report the time per run
gamma fmt file.gm          format a source file in place (a directory: every .gm file in it)
gamma fmt --check file.gm  list the files that formatting would change, without writing
gamma doc dir              write API documentation from `///` and `//!` comments (--format=html, -o dir, --all, --brief)
gamma repl                 start an interactive session
gamma new dir              create a package (also init, add, remove, fetch, update; chapter 15)
gamma lsp                  run the language server for editors (docs/editors.md)
gamma primer               print a short briefing on the language and the tool
gamma spec 10.2            print a section of the specification (see below)
gamma lex file.gm          print the tokens of a source file
gamma parse file.gm        check the syntax of a source file
gamma parse --dump file.gm check the syntax and print the syntax tree
gamma modules file.gm      list the modules a program loads and what each imports
gamma decls file.gm        print what each top-level declaration of a program denotes
gamma tir file.gm          check a program and print the typed form of its functions
gamma lir file.gm          check a program and print its functions lowered for the back ends
gamma help                 print usage
gamma version              print the compiler version
```

A program is a single `.gm` file or a directory of `.gm` files (one module). Arguments after the file name of `gamma run` are passed to the program. `--diag-format=human|short|json` chooses how diagnostics are printed (`json` is one object per line, with locations, suggested fixes and the cited spec sections, for tools); they go to standard error, and the tool exits with status 1 if there were errors. `gamma fix` applies the suggested fixes that leave no choice, such as `&&` → `and` or adding an effect a function performs to its `needs` clause, and repeats until none are left; editors get the same fixes as quick fixes from `gamma lsp`. `gamma lint` goes further than the compiler: it warns about variables, parameters, imports and functions that nothing uses, comparisons whose result is known and code with a simpler form, and `gamma lint --fix` applies the fixes it suggests ([`gamma lint`](../lint.md) lists the rules). When a running program traps (for example on integer overflow), the tool prints the reason and the source location and exits with status 134.

The specification and a primer come with the tool. Diagnostics cite the rule they apply by its section number, as in `(§7.6)`, and `gamma spec 7.6` prints that section; `gamma spec` alone lists the chapters and sections, `gamma spec --toc 12` the sections inside one, and `gamma spec --search "effect set"` the lines about a subject, best first: those that contain every word, in any order, as the start of a longer word (`trap` finds `traps`) or as a common synonym (`minimum` finds `smallest`), or else the closest lines. A query with other characters than letters, digits and spaces, such as `--search "args:"`, finds that text exactly. `gamma primer` prints [a few pages](../primer.md) that cover the rules most likely to surprise a programmer who knows other languages, the idioms used all the time and the commands of the tool; it is written so that a coding agent can read it before working on Gamma code, and `gamma new` adds an `AGENTS.md` to a package that points such agents at it.

`gamma run` compiles the program and runs it. A Debug build (the default mode) for x86-64 Linux goes straight to machine code, by the native back end, in a fraction of a second. Other targets and modes go through C, and so do builds that set `CFLAGS` and programs that need something the native back end lacks. There the first run pays for a C compilation (around a second), and later runs of the same program reuse the executable, which is kept in the cache directory described below. `gamma run --backend=interp` interprets the program instead: it needs no C compiler and starts at once, but runs roughly 10 to 100 times slower than compiled code, and it cannot run a program that calls foreign C code or uses inline assembly. `--backend=native` asks for machine code in any mode (on x86-64 and AArch64 Linux, macOS and Windows, and for WASI), and `--backend=c` asks for C. All [back ends](native-backend.md) give the same output.

### The REPL

`gamma repl` reads inputs from standard input, one at a time, and runs them with the interpreter (so it needs no C compiler). On a terminal it prints a banner and the prompts `>> ` and `.. `; when standard input is a pipe or a file, or with `--quiet`, it prints only what the inputs print, so sessions can be scripted. `gamma repl lib.gm` first loads the declarations of `lib.gm` (see `:load`).

```text
>> 1 + 2
3
>> sq :: fn(n: i32) -> i32 => n * n
>> x := 12
>> sq(x)
144
>> x = x + 1
>> sq :: fn(n: i32) -> i32 => n * n * n
>> sq(x)
2197
>> math :: import "std/math"
>> math.sqrt(2.0)
1.4142135623730951
```

An input is one of three things:

- **A definition**: a function, a struct, union or effect, an import, a handler, or a constant such as `N :: 3`. Definitions are visible to everything, including earlier functions. Defining a name again replaces the old definition. `main` is reserved.
- **A statement**: a variable (`x := 12`, `y :: x + 1`), an assignment, a loop and so on. Variables persist from one input to the next, and can be defined again, even with another type. An input that is a plain `name :: value` is a constant if its value can be computed at compile time and a variable otherwise.
- **An expression**: its value is printed with the display rules of `print` (§21.6.1). An expression of type `()` prints nothing.

An input continues on the next line while a bracket is open or the input ends where more is expected, and the prompt becomes `.. `. A blank line ends an input that only lacks its end, so the error is shown; `:cancel` discards the input so far. Diagnostics use the normal format, with positions relative to the input (`<repl>:1:6`). An input with an error changes nothing. A trap prints its reason and location, and the session continues. Ambient effects work as in `main`: a statement can print, read files and so on.

Commands start with a colon:

```text
:help           list the commands
:quit           leave (end of input also leaves)
:type <expr>    print the type of an expression, without running it
:list           print the definitions and variables of the session
:load <file>    add the declarations of a file (its `main` is ignored)
:reset          forget everything
```

Because there is no incremental compiler, each input is checked and run as a whole program made of the session's definitions, a `main` that holds the variables, and the new input. Variables cannot outlive a run of the interpreter, so the statements that define them are run again, with their output hidden, before every input. Three consequences follow:

- Only statements that can be repeated unnoticed are kept: those that need no effect except `Alloc`, and the definitions of variables. A statement that prints, reads or writes files, or uses the clock or random numbers, runs once and is not kept. If a variable is defined from such an expression (`data := load_file(path)`), the REPL says so, and the expression is evaluated again before every later input (its output stays hidden, and the cost is that of running it again). A statement that changes a variable by a call that has effects is not kept either.
- An expression whose value is printed is kept only if it may change variables: it takes an address or calls a method (`it.next()`). A call like `f(x)` that changes nothing is not.
- A variable defined again is renamed internally, because locals cannot be shadowed; diagnostics may show a name like `x__3`. Declarations loaded by `:load` and imports with `./` paths are resolved relative to the directory the REPL was started in.

The REPL does not resolve package dependencies, and a program that needs the C back end (foreign code, inline assembly) is not supported in it.

### Build modes

The specification defines three build modes: **Debug** (all checks, plus extra diagnostics such as poisoning freed memory), **Checked** (all checks, optimized) and **Fast** (checks removed, optimized), and an optional fourth, **Safe** (all checks, and every memory access checked natively via invisible capabilities). They are covered in [chapter 13](13-safety.md). How you select a mode is up to the implementation; the tool takes `--mode=debug|checked|safe|fast` (debug is the default) on `build`, `run`, `test`, `bench` and `repl`. The mode selects which checks are compiled in and whether frees are checked. The C back end optimizes Checked, Safe and Fast builds fully; Debug builds are optimized lightly so that they compile quickly (and not at all with debug information, below). Debug builds also reuse a precompiled copy of the runtime, and `gamma run` reuses the executables of programs it has built, both kept in `~/.cache/gamma` (set `GAMMA_CACHE_DIR` to use another directory, or to an empty value to turn the cache off; `gamma cache dir` prints the location and `gamma cache clean` empties it). A package can also set a mode and C compiler options per build in `gamma.toml` and pick them with `--profile=<name>` ([chapter 15](15-packages.md)).

### Debugging native code

`gamma build -g` adds debug information that maps the executable to the Gamma source, so a debugger such as `gdb` or `lldb` stops at `.gm` lines and shows them, and backtraces, profilers and sanitizers name them too. In a Debug build on x86-64 Linux, which the native back end makes, a debugger knows the locals by their Gamma names: `print count`, `print p.x`. A build through C keeps the generated C next to the executable (`hello.c`; a large program is split into several files, `hello.1.c` and so on, compiled in parallel), and there the locals of the current function are fields of the frame `F`: `print F.count`, `print F.p.x`. Values show with their Gamma structure: tuple elements as `_0`, `_1`… (or their names), a tagged union as its `tag` and a member per variant (`shape.Rect.w`), a slice as `ptr` and `len` (`print *xs.ptr@xs.len`), an optional as `value` and `present`, a result as `is_err`, `ok` and `err`. On Linux the executable also carries pretty printers that gdb loads once it trusts the file (`add-auto-load-safe-path <dir>` in `~/.gdbinit`, or `gdb -iex 'add-auto-load-safe-path .'`): they print `Shape_Rect = {w = 2, h = 3}`, slices as their elements, strings as text, optionals as their value or `null` and results as their value or `!error`. `gamma build -g` also writes `gamma_lldb.py` next to the executable, the same formatters for lldb (the default debugger on macOS): `lldb -o 'command script import gamma_lldb.py' ./hello`, then `frame variable shape` or `print xs` show the same Gamma-style values. A Debug build with `-g` is compiled without optimization, so every local is there; Checked and Fast builds stay optimized. `-g` also works with `gamma run` and `gamma test`.

```text
gamma build -g hello.gm
gdb ./hello
(gdb) break hello.gm:12
(gdb) run
(gdb) print total
(gdb) print shape
$2 = Shape_Rect = {w = 2, h = 3}
```

### Installing and using it on Windows

`gamma` runs on x86_64 Windows 10 and later. In PowerShell, `irm https://github.com/chroma04/gamma-lang/releases/latest/download/install.ps1 | iex` installs the compiler and the standard library in `%USERPROFILE%\.gamma` (`GAMMA_INSTALL` and `GAMMA_VERSION` work as for `install.sh`) and adds its `bin` directory to your `PATH`. `gamma run --backend=interp` and `gamma repl` need nothing else. Everything that builds (`gamma build`, `run`, `test`, `bench`) needs a **MinGW-w64** C compiler, gcc or clang, as `cc`, `gcc` or `clang` on `PATH` (that is the order `gamma` tries when `CC` is unset): the generated C is GNU C, which MSVC's `cl.exe` does not accept, so `cl` is not supported. Two easy ways to get one:

```powershell
winget install MSYS2.MSYS2          # then, in the "MSYS2 UCRT64" shell:
pacman -S mingw-w64-ucrt-x86_64-gcc  # and add C:\msys64\ucrt64\bin to PATH
```

or unpack an [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) release and add its `bin` directory to `PATH`. Executables are named `<name>.exe`, are linked statically against the compiler's own runtime libraries (so they run anywhere), and use the Win32 API and Winsock 2 for threads, files and sockets; the cache of compiled runtime objects is `%LOCALAPPDATA%\gamma`. File names and arguments are UTF-8 inside Gamma programs. Source file names in diagnostics always use `/`. Paths that programs pass to `std/fs` may use either separator.

Two differences are visible to programs. `@target.os` is `.Windows` and `c_long` is 32 bits wide, as in the C library there. And some C functions are missing from the Windows C library (`qsort_r`, `memmem`, `gmtime_r`, …), so a program that declares them in a `foreign` block needs the right ones for the platform with `when @target.os is .Windows`.

### The C compiler and cross-compiling

Compiled builds use the C compiler named by the environment variable `CC`, which may include arguments. (The native back end needs it too, to compile the runtime and to link.) Without `CC`, Debug builds use `cc`, and Checked, Safe and Fast builds use `clang` if it is installed (except on Windows), since it compiles large programs faster and the result usually runs faster too; otherwise they use `cc` as well. `CFLAGS` adds compiler options after the tool's own, so they can override them, and `LDFLAGS` adds linker options. Quotes and backslashes work as in a shell, so a path with spaces can be quoted. On Windows a backslash is an ordinary character (so `C:\msys64\ucrt64\bin\gcc.exe` works as written) except before a double quote, as in the Windows command line.

When `CC` or `CFLAGS` selects another target, the program is compiled for that target: the tool asks the compiler which machine it targets, and `@target` (`@target.arch`, `@target.os`, `@target.endian`, `@target.ptr_bits`) and the layouts of types follow it. Any C compiler that can cross-compile works:

```text
CC="zig cc -target aarch64-linux-musl" gamma build hello.gm
CC="clang --target=aarch64-linux-gnu --sysroot=/path/to/sysroot" gamma build hello.gm
CC=aarch64-linux-gnu-gcc LDFLAGS=-static gamma build hello.gm
```

`gamma check` and `gamma run` follow the same target, so `CC=… gamma check` checks the target-specific branches of `when`. The C back end needs a target with `__int128`: a 64-bit one, WebAssembly (see [below](#webassembly-wasi)), or with clang any 32-bit target other than x86, for which `gamma` passes clang `-fforce-enable-int128` (gcc has `__int128` only on 64-bit targets). A hosted program also needs threads: POSIX threads, or the Win32 API on Windows. `--target=x86_64-w64-mingw32` with a MinGW-w64 cross compiler builds Windows executables from any host. Little- and big-endian targets both work (`s390x` is tested), and so do 32-bit Arm and RISC-V Linux with clang (`CC="clang --target=arm-linux-gnueabihf"`, or `CC="zig cc -target riscv32-linux-musl"`); `f16` also needs a C compiler with `_Float16`, which GCC lacks for s390x.

**`--target=<triple>`** (accepted by `check`, `build`, `run`, `test`, `bench`, `lint` and `fix`) names the machine to compile for and picks the compiler for it:

- With `CC` unset, the compiler is `<triple>-gcc` if that is on `PATH` (as installed by Debian's `gcc-s390x-linux-gnu` and similar packages), and otherwise `clang --target=<triple>` if `clang` is.
- With `CC` set, it is used as written, except that `--target=<triple>` is appended when it is clang (`-target <triple>` for `zig cc`) and names no target itself. A gcc in `CC` has to be the cross compiler for the triple already.
- `CFLAGS` and `LDFLAGS` apply as usual.

Either way the compiler is asked which machine it targets, and the build stops with an error if that is not the triple's architecture, byte order and operating system (`gamma build --target=s390x-linux-gnu` with a compiler for AArch64 is an error, not a wrong executable).

```text
LDFLAGS=-static gamma build --target=s390x-linux-gnu hello.gm
```

An executable built for another machine cannot run on this one by itself. `gamma run` and `gamma test` start the program behind the command in `GAMMA_RUNNER`, an emulator or a remote-execution wrapper (split into words like `CC`), when that is set:

```text
GAMMA_RUNNER="qemu-s390x -L /usr/s390x-linux-gnu" LDFLAGS=-static \
    gamma run --target=s390x-linux-gnu hello.gm
```

The program is then named by its path in `argv[0]` rather than by the source file.

### WebAssembly (WASI)

`--target=wasm32-wasi` compiles a program to a WebAssembly module for [WASI](https://wasi.dev), which runtimes such as [Wasmtime](https://wasmtime.dev) run on any operating system:

```text
gamma build --target=wasm32-wasi hello.gm      # writes hello.wasm
wasmtime run hello.wasm
```

It needs three tools:

- **clang** with the WebAssembly target and a **WASI sysroot** (the C library for WASI). [wasi-sdk](https://github.com/WebAssembly/wasi-sdk) has both: with `CC` unset and `WASI_SDK_PATH` naming an unpacked wasi-sdk, `gamma` uses its clang and sysroot. On Debian and Ubuntu, `apt install clang lld wasi-libc libclang-rt-dev-wasm32` (the last one versioned, such as `libclang-rt-18-dev-wasm32`) makes the system's clang work as well.
- **Binaryen's `wasm-opt`**, for programs that use fibers (below); `WASM_OPT` names it if it is not on `PATH`.
- A **WASI runtime** to run the modules. `gamma run` and `gamma test` start them with `wasmtime run --dir=. -S inherit-env`, which lets the program see the current directory (and everything below it) and the environment variables; `GAMMA_RUNNER` replaces that command.

`@target.os` is `.Wasi` and `@target.arch` is `.Wasm32`, with 32-bit pointers (so `usize` and `c_long` are 32 bits wide). The program has `main` and every ambient effect as usual. Standard input and output, files and directories, clocks, random numbers, arguments and the environment work. WASI has no threads, child processes or sockets, so every operation of `Proc` and `Net` fails with `IoError.Unsupported`, and so does `thread.spawn` (spec §3.7.2). A program sees only the directories the runtime grants it (Wasmtime's `--dir`); paths are those of the runtime's view, and relative paths start at the current directory when it is granted as `.`.

Fibers work as everywhere else. WebAssembly cannot switch stacks itself, so a module whose program uses fibers goes through Binaryen's [Asyncify](https://github.com/WebAssembly/binaryen/blob/main/src/passes/Asyncify.cpp) transformation after linking: `wasm-opt --asyncify` rewrites every function that may be running when a fiber switches so that it can save its locals and return, and be resumed later. The module grows (often by half) and runs slower around fiber code; a program without fibers is not transformed. When a fiber suspends, its saved state goes onto its own stack below its frames, so a fiber needs somewhat more stack on WASI than elsewhere; running out is reported as a stack overflow. A switch also takes time in proportion to the depth of the stacks involved (Asyncify unwinds the frames of the suspending fiber and rewinds those of the resumed one, including the frames below the scheduler's `with`), so a program that switches often should run its scheduler near the top of the stack, as `main` itself usually does.

An `#export`ed function (spec §19.4) is an export of the module, under its symbol, so the host can call it: before `main` has run (with `wasmtime run --invoke name module.wasm`, for instance), after it, or instead of it. The first call, of an export or of `main`, prepares the program's constants, and an export of a program that uses fibers runs under the same fiber support as `main`.

The program's own stack is 64 MiB, as on other systems, and stack overflows are caught in Debug, Checked and Safe builds. Wasmtime limits the native stack its WebAssembly frames use to much less, so deep recursion would end in Wasmtime's own "call stack exhausted" first; the command `gamma` runs passes `-W max-wasm-stack=268435456`, and you should pass it too when you start a deeply recursive module with `wasmtime` yourself. A trap ends the module with Wasmtime's exit status for a trap (134 on Unix), after the program's own report.

## Source files

Gamma source files are UTF-8 text with the extension `.gm`. Some basics of the lexical rules, all of which will be unsurprising to a C programmer except where noted:

```gamma
// a line comment

/// a doc comment attaches to the declaration that follows it
answer :: 42
```

- Identifiers are ASCII letters, digits and `_`, case-sensitive. A lone `_` is the *discard* and cannot be read.
- Tabs and spaces are whitespace. No other Unicode whitespace is allowed outside comments and strings, and a stray carriage return is an error.
- There are no block comments: `/*` is an error. To comment out several lines, put `//` before each, as editors do with one key.
- **Newlines are whitespace.** `;` separates the statements of a block and `,` the items of a list, and an expression may be broken across lines anywhere; [chapter 2](02-basics.md) has the details.
- By convention, functions, variables and modules are `snake_case`, types and variants `PascalCase`, and constants `SCREAMING_CASE` (`MAX_EXPONENT: i64 : 100_000`). Layout is `gamma fmt`'s business: it decides every line break and space from the syntax, so there is one way to lay out a program ([`gamma fmt`](../fmt.md)).

## Modules at a glance

A **module is a directory**. Every `.gm` file directly inside the directory belongs to the module, and all files of a module share one top-level namespace. The order of files, and of declarations within a file, means nothing, so you can use a function before the line that defines it. Subdirectories are separate modules.

A **package** is a directory tree with a `gamma.toml` manifest at its root; the manifest names the package and lists its dependencies. The **root module** is the one you name on the compiler's command line, and it must declare `main`.

Suppose a package looks like this:

```text
hello/
    gamma.toml
    main.gm
    greet/
        greet.gm
```

`greet/greet.gm` defines a public function:

```gamma
pub hello :: fn(name: string) needs Out {
    print("hello, {}\n", name)
}
```

and `main.gm` imports the directory as a module:

```gamma fragment
greet :: import "./greet"

main :: fn() needs Out {
    greet.hello("Ada")
}
```

Points worth knowing:

- `import` is an expression that may only be the initializer of a top-level `::` binding. The name on the left (`greet`) is chosen by the importer and has nothing to do with the path.
- A path starting with `./` or `../` is relative to the importing module. Any other path starts with a package name: `std` is the standard library, and every other name must be a dependency listed in `gamma.toml`.
- Everything is **private to its module unless marked `pub`**. A private name is visible from every file of the same module, and from nowhere else. `pub(package)` makes a name visible to every module of the same package (the directory tree under its `gamma.toml`) but not to the package's users: use it for what the modules of a library or program share among themselves. Struct fields have the same rules, and a private function is not a method of its type outside its module (§3.3).
- A module binding is not a value: you cannot store it, pass it or compare it. The import graph must be acyclic.
- Keep one concern in each module, and split a large one into several files of its directory: they share one namespace, so no file imports another. Each file imports what it uses at its top, and the files of a module may repeat an import with the same name and path. Document what is `pub` with `///` comments, saying what a function gives and expects rather than how it works, and the module with `//!` lines at the top of one of its files.
- A binding that just names another declaration is an alias for it: `Shape :: geom.Shape`, `area :: geom.area`, `Seq :: List`. Generic types and functions work through aliases and qualified names alike (`geom.Pair(i32)`). A `pub` alias re-exports the declaration, and a `pub` import is itself a member, so a module can gather others: with `pub geom :: import "./geom"` in module `lib`, `lib.geom.area(s)` works.
- The manifest is a small TOML file with a `[package]` section and a `[dependencies]` section. A dependency is a directory given relative to the manifest, or a git repository with a version requirement ([chapter 15](15-packages.md) covers git dependencies, the lockfile and `gamma new`):

  ```toml
  [package]
  name = "hello"

  [dependencies]
  json = { path = "../json" }      # import "json" or "json/sub/dir"
  ```

  A directory tree without a manifest is a package of its own, rooted at the root module's directory.
- Beyond the names that are always available (the *universe scope*: `string`, `print`, `List`, `range`, and the rest listed in §21.1), the chapters before the last mention a few `std` modules where they help, such as the hash map of `std/collections/hash_map` and `std/c`. The `std/...` modules are outside what the language itself defines; [chapter 16](16-standard-library.md) tours them and the [standard library reference](../std.md) lists them.

## Tests

A top-level `test` declaration is compiled only when building tests. Its body can perform the ambient effects, which the test runner replaces with fakes (captured output, an in-memory file system, a leak-checking allocator):

```gamma fragment
test "squares" {
    expect(square(7) is 49);
    expect_eq(square(-3), 9)          // on failure, shows both values
}
```

A test passes if it finishes, and fails if `expect` or `expect_eq` fails, a trap occurs, or the test allocator detects a leak (the report lists each leaked block and, for `new`, `make` and `dupe`, the line that allocated it). `ok(x)` takes the value out of a result, or fails the test reporting the error; a test returns nothing, so `try` is not used in one. More on tests in [chapter 13](13-safety.md).

`gamma test file.gm` (or a module directory) runs the tests of the root module, which then needs no `main`, and of every module of the same package that it imports, directly or indirectly. The tests of the standard library and of dependency packages are not run. Each test runs on its own; its output is captured and shown only if it fails:

```text
$ gamma test squares.gm
test "squares" ... ok
test "cubes" ... FAILED
    expected: 10
    actual:   8
    expectation failed: the values differ
      at squares.gm:9:5 in test "cubes"
        expect_eq(cube(2), 10)
1 passed, 1 failed
```

The last line of a failure is the source line that failed. A test outside the root module is reported with its module's directory, relative to the package root: `test "parses" in util/json ... ok`. The command exits with status 1 if any test failed.

Options of `gamma test`:

- `--filter=text` runs only the tests whose name or module directory contains `text`; the summary line then also counts the tests left out (`2 passed, 0 failed, 5 filtered out`).
- `--all` also runs the tests of the package's modules that nothing imports.
- `--package=name` runs the tests of the dependency `name` instead, with the versions your package locks ([chapter 15](15-packages.md#commands)).
- `--show-output` prints the output of passing tests too, and `--time` reports how long each test took.
- `-j n` (or `--jobs=n`) runs `n` tests at a time, `0` meaning one per processor; the report stays in order.
- `--timeout=seconds` fails a test (or benchmark) that runs longer than that, with `timed out after N s`; there is no limit unless you give one. Tests are killed, along with the processes they started.
- `--coverage` counts the lines of the package that the tests run and prints a table; `--coverage=out.lcov` also writes an LCOV file.
- `--backend=interp` runs the tests in the interpreter, without a C compiler (see below); `--seed=N` then lets `N` choose the schedule of threads and cut reads and writes short ([threads](16-standard-library.md#threads-and-fibers)).

`gamma bench` takes the same file or directory and runs the top-level `bench` declarations the same way, reporting the time per run; it compiles through C in Fast mode unless you pass `--mode`.

By default tests are compiled: the compiler builds one executable and runs it once per test. With `--backend=interp` each test runs in the interpreter instead, in a process of its own, so a test that traps or runs out of time ends only itself; this needs no C compiler and skips the compilation (on Linux each test's process is a copy of `gamma`, so the program is checked only once), which suits a quick edit-and-test loop, but compute-heavy tests run much slower, and `--coverage` needs compiled tests. A test that calls foreign C code or uses assembly cannot be interpreted: those tests are compiled and run natively, so they still need a C compiler. The report is the same either way.

## Where to go next

[Chapter 2](02-basics.md) covers the everyday vocabulary: bindings, literals, numeric types and operators.

For more detail on the topics in this chapter, see [§3 Programs, modules and top-level declarations][s3] and [§2 Lexical structure][s2] of the specification.

[s2]: ../../gamma-spec.md#2-lexical-structure
[s3]: ../../gamma-spec.md#3-programs-modules-and-top-level-declarations
[s21]: ../../gamma-spec.md#21-the-core-library
