# Changelog

All notable changes to the Gamma language, its standard library and the `gamma` tool.
Versions and what each kind of change means are described in
[`docs/versioning.md`](docs/versioning.md).

## Unreleased

### Testing

- **`std/testing` tests many inputs at once.** `testing.property(200, fn() => { … })` runs a
  body on random cases drawn through `Rand`, and reports the smallest case that fails.
  `testing.fail_each_allocation(fn() => { … })` makes each allocation of a body fail in turn
  and checks that what was allocated before it is released. A `Tracker` counts allocations.
  Testing is the standard library's tenth domain (§22.2), with `examples/runlength.gm`.
- **A failed test shows the source line** of the `expect`, `expect_eq` or `ok` that failed,
  below its location.
- **`unnecessary-parens`** leaves an `if` expression in the head of a `match` or an `if` alone,
  which must have its parentheses.
- **New lint `test-without-check`**: a test that passes whatever the code it runs returns.
- **`#allow` before a `test`, a `bench` or a handler declaration** is part of the grammar, and
  any other attribute there, which the compiler ignored, is an error.
- **Facts that one file states about another are checked.** A new `invariants` suite fails
  when the compiler's list of the runtime's reserved names, the stack sizes it shares with
  the runtime, the version in the language server, editor packages and install
  instructions, or the keywords of the editor grammars stop matching. The self-host test
  fails if any function of the compiler (not only the interpreter's loop) would be compiled
  without optimization by Clang 19 and later, or if the compiler's C stops splitting into
  a unit per source file. A layout that speed depends on (the interpreter's 16-byte
  instructions) is a `@static_assert`, and the harness warns about every
  program that takes more than half its time limit. `docs/contributing.md` lists every such
  invariant with its check.

### Performance

- **Small allocations are about three times faster.** The heap allocator serves blocks of up
  to 256 bytes itself in Checked and Fast builds, from spans of 64 KiB that each thread owns, without a
  header, as `free` is given the size. A thread takes and returns its own blocks without a
  lock, also after they were freed by another one. Freeing such a block twice still traps in
  the usual cases. Building and freeing a tree of 48-byte nodes takes 22 ms instead of 64,
  and with four threads 55 ms instead of 133.
- **`HashMap` compares 16 slots at a time.** A byte of each key's hash lies beside the slots, so
  that a lookup reads few slots of other keys. With a million `u64` keys, insertion is
  about 40% faster, looking up a key that is there 20%, and one that is not four times. The order of
  `entries`, which is unspecified, changes.
- **Checked builds run counting loops without checks where a test before the loop proves them.**
  A loop such as `for j in 0..n { c[i * n + j] += x * b[k * n + j] }` checked two products,
  two sums and two indices in every round, which also kept the C compiler from using vector
  instructions. A Checked build through C now tests the first and the last round before the loop, and runs
  a copy of it without the checks if they pass; otherwise the loop runs as before, and traps in
  the same place. Multiplying matrices takes 17 ms instead of 61, no longer than in a Fast build.
- **`sort` is about five times faster on random integers**, and more on slices that are nearly in
  order or have many equal elements: 500,000 random `u64`s take 9.5 ms instead of 48, with 16
  distinct values 1.9 instead of 24, and 200,000 strings 16 instead of 41. It compares without a call
  and partitions and merges without branches that depend on the elements, as Rust's `sort_unstable`
  does. It still allocates nothing, and leaves a permutation of the elements also where `<`
  does not order them (NaN). `sort_by`, `sort_by_key` and the stable sorts are as they were.
- **CRC-32 is about 25 times faster and SHA-256 about 6 times** on processors with instructions for them
  (x86-64 with PCLMULQDQ and SHA, AArch64 with CRC and SHA2), which a program finds out as
  it runs. Elsewhere `std/hash/crc32` takes eight bytes at a time.
- **Integers are formatted two digits at a time**, `u128` values without a division of 128
  bits for each digit: writing `u64`s into a list takes 30% less time.

### Added

- **A mistake in the arguments of `gamma` gives one line** and points to `gamma help`, instead of
  printing all of the help below the message.
- **A native back end for x86-64 Linux, the default for Debug builds there.** It makes machine
  code itself instead of generating C: a small program builds in about 0.2 s, and the compiler
  in 7 s of processor time instead of 285 s. `--backend=native` uses it for Checked and Fast
  builds too: those of the ten Benchmarks Game programs run as fast as Clang's `-O3`
  on average. The C compiler is still what compiles the runtime, once, and links. Pointers
  with `#callconv(.Win64)`, other targets, and builds with `CFLAGS` go through C, as do
  Checked, Safe and Fast builds by default; `--backend=c` asks for it. With `-g`, a native Debug build
  shows each local under its own name and type in gdb and lldb (`print total`, where it is
  `print F.total` through C), also those of the functions around a closure
  ([guide](docs/guide/native-backend.md)).
- **Checked and Fast builds by the native back end run faster.** Loops over arrays use vector
  registers, also ones that store only some elements, count, add up, look for the smallest, the
  largest or the first of something, and in Checked builds ones with checked arithmetic, which traps
  where it did; what does not
  change in a loop is computed before it; chains of comparisons become jump tables; a function that
  calls itself last is a loop; and a function that is given a function value, such as `sort_by`, is
  compiled for that value, with its call inlined. The 25 programs of `bench/kernels.gm` take as
  long as with Clang at `-O3` on average, where they took 1.5 times as long, and 8% less time than
  with it in Checked builds; `sort` and `sort_by_key` are faster than it. The compiler checks itself in 15% less time, and
  builds by the native back end take 5% longer.
- **The native back end makes Safe builds for x86-64 Linux** with `--mode=safe
  --backend=native`: every check of a Safe build through C, with the same messages, in programs that
  build in a fraction of the time (a program of 2,000 lines in 0.7 s of processor time instead of
  31 s).
- **The native back end builds for AArch64 Linux** with `--backend=native`, on such a machine or
  with a cross compiler as `CC`. Debug builds there still go through C unless they ask for it.
- **The native back end builds for x86-64 Windows** with `--backend=native`, on Windows or with
  MinGW-w64 elsewhere: Debug, Checked, Fast and Safe builds, with `-g` and with the unwind
  information that Windows needs to walk the stack. Without the option builds for Windows still go
  through C.
- **`-g` through C on Windows** names source files with `/`, as everywhere else, not with `\`.
- **The native back end builds for macOS** on Apple silicon and Intel with `--backend=native`:
  Debug, Checked, Safe and Fast builds. With `-g`, `dsymutil` gathers the debug
  information in `<program>.dSYM`. Without the option builds for macOS still go through C.
- **The native back end makes Safe builds for AArch64** Linux, macOS and Windows and for WASI too.
- **The native back end builds for WASI** (`--target=wasm32-wasi --backend=native`): Debug, Checked,
  Safe and Fast builds, with fibers, exports and `-g`. Loops over arrays use the 128-bit
  vectors of WebAssembly, which current browsers and Wasmtime have: the programs of
  `bench/kernels.gm` take 0.88 times as long as with Clang at `-O3`, which uses no vectors unless told to,
  and 0.96 times as long as with Clang and `-msimd128`. Clang compiles only the runtime and links. Without the
  option these builds still go through C.
- **The native back end builds for ARM64 Windows** with `--backend=native`: Debug, Checked and Fast
  builds, with `-g` and the unwind information, on such a machine with MSYS2's Clang or elsewhere with
  `tools/zig-cc-windows-arm64.sh` as `CC`. Without the option these builds still go through C.
- **The `etc` libraries ship in this repository.** The package `etc` (SQLite, TLS and
  HTTPS, xz and bzip2, YAML, PCRE2 regular expressions, POSIX terminal handling, a line
  editor, SDL windows, and pure-Gamma cryptography, encodings, MessagePack, XML, templates,
  INI, dotenv, semantic versions, string utilities, collections and graphs) moved here from
  its own repository, with its history, as `etc/`. Depend on it with
  `etc = { git = "https://github.com/chroma04/gamma-lang", subdir = "etc", foreign = true }`; it is
  released with Gamma and has its version. CI tests it, with its C libraries, on every
  change.

- **32-bit Arm and RISC-V Linux.** Programs build for them with clang (or `zig cc`), and the
  conformance tests run in CI for both. This fixed indirect calls of functions with
  effects on 32-bit Arm, files that 32-bit glibc refused to open (`EOVERFLOW`), waits
  with a time limit, and rounding (`round`, `{:.2}`) with musl.
- **Fibers on 32-bit Arm and RISC-V**, from Cortex-M0 to 64-bit RISC-V, in freestanding
  programs and on Linux.
- **64-bit atomics on Cortex-M and 32-bit RISC-V.** Freestanding objects bring the routines
  that bare-metal toolchains lack; they turn interrupts off for a few instructions. Cores
  without atomic instructions (Cortex-M0) get the smaller ones as well.
- **Safe builds check users' allocators** (§18.7, §20.3). `@heap_part`, `@heap_part_end` and
  `@heap_parts_end`, which `std/arena` uses, are public: with them an arena or a pool tells
  Safe builds about each object it hands out, so an overrun into the next object and a use
  after its release trap.
- **Safe builds know the bounds of memory that C allocates** with musl, on macOS and, for C
  code linked into the program, on Windows, as they did with glibc.

- **Errors and results convert** (§6.5, §10.6). `LoadError(e)` lifts an `e: ParseError` where `try`
  would, by payload or by spread, and `E2!T2(x)` converts an `x: E1!T1` when `E1` converts to `E2`
  and `T1` to `T2`: `u16!u16(x)` with `x: u8!u8`. As after the other type operators, the call
  applies to the whole type (§A.7 rule 12).
- **More conversions that lose nothing** (§6.5). `?u16(x)` converts an `x: ?u8`; `?f64(n)` and
  `E!f64(n)` convert an `n: i32` and wrap it, as `?LoadError(e)` lifts an error and wraps it;
  `f64(flag)` converts a `bool`; and a `#bits(u8)` struct converts to wider integers than `u8`.
- **`const` is gained behind `const`** (§5.5): a `[][]u8` may be passed for a `[]const string`,
  and a `^^T` for a `^const ^const T`.

### Changed

- **Block comments are gone** (breaking, §2.2): `/*` is an error that says to write `//`.
  With this and the next change every line of a program can be read without the lines above
  it.
- **Raw strings of several lines start each line with `\\`** (breaking, §2.5.4), and a raw
  string in backticks ends on its line. Every line shows that it is text, the string is
  indented with the code (`gamma fmt` lines it up), and a missing backtick no longer
  swallows the rest of the file. Every line ends in a newline, the last one included, and a
  `;`, `,` or `)` after the string goes on the next line. `gamma fix` converts a string whose
  last line ends in a newline; else write a regular string or remove the newline where the
  string is used.
- **Compile-time `#bits` conversions and bitwise operators** (§5.10.5, §6.6, §17): converting
  between a `#bits` struct and its underlying integer (`u8(flags)`, `Flags(..raw)`), bitwise
  operators on `#bits` structs, and `.bits(T)` reinterpretation now evaluate at compile time.
- **Fixed: `#soa` errors in generic instantiations** were reported a second time at an
  earlier, unrelated generic call; `#soa` type checking now reports errors directly at the
  active instantiation site without a side-channel error queue.
- **What `never` rules out needs no code** (§5.17). A type that cannot be made without a value
  of type `never` has no values, and the rules on patterns and errors now take that into
  account: `match r { x! => … }` is exhaustive on a `never!T` and `match o { null => … }` on a
  `?never` (before, `match` asked for an arm that it then reported as impossible); `x! := r`
  needs no `else` on a `never!T`; and `never!T` lifts into `F!T` for every `F`, so `try` works
  on it in any function that returns a result. A `_` arm written to get past the old error is
  now reported, since earlier arms cover every value.
- **A binding takes any pattern that cannot fail**, as §4.5 said: `(a, (b, c)) := t`,
  `Pt(x: px, y: _) := p` and `.V(x) := e` for an enum of one variant were syntax errors.
- **Vector code built with gcc is faster**: `spectralnorm` 3 times in Safe builds, and `nbody`
  2.3 times in Checked and 1.6 times in Fast ones. gcc kept a `#simd` value as separate
  numbers and moved it through memory between instructions.
- **Fixed: Safe builds trapped on pointers kept in byte buffers** (`[N]u8` locals and globals,
  such as the storage of a `fixed_buffer`) that the C compiler had put at an address that is
  no multiple of a pointer's size.
- **Fixed: Safe builds linked statically with glibc trapped on valid programs** when C code used
  `calloc` or `posix_memalign`.
- **A private field keeps a struct from being plain data in other modules** (breaking, §5.19).
  `---`, `make`, `x.bits(T)`, the conversions and operators of `#bits` structs and `Plain(T)`
  could make a value of another module's struct, or read one, whatever its private fields
  promised. They now need every field to be visible, at any depth, as construction does; the
  error names the field. Inside the type's module nothing changes. An array of threads to
  fill later is now `[4]?thread.Thread(..null)`, joined with `t?.join()`.
- **Fixed:** a `#bits` struct with padding fields `_` could not be constructed or matched
  outside its module, and generic code could write `---` for a `#soa [N]T` without `Plain(T)`.
- **`make` of a `#soa []S` needs plain data** (breaking, §5.6.4), as `make` does. It gave
  uninitialized elements of any `S`, also one with a `bool`, a pointer or another module's
  private fields. For those there is `T.make_fill(n, x)`, new, which gives every element the
  value `x`; generic code can also say `where Plain(S)`. A container that keeps unassigned
  elements to itself, as `SoaList` does, uses `T.make_unchecked(n)`.
- **A dependency needs permission to run C code** (breaking, §3.1). `foreign = true` in its
  `gamma.toml` entry (`gamma add … --foreign`) allows a package `foreign` blocks, the effect
  `Sys`, `system_io()` and `system_output()`, and C files and libraries in its `[build]`;
  without it they are errors that name the entry to change. The key also covers what the
  dependency allows its own dependencies. A package without it does only what the types of
  its functions say.
- **The standard library releases what it allocated when memory runs out.** `collect`,
  `str.format`, `std/big`, `std/json`, `std/toml`, `std/regex`, `std/io`, `std/fs`,
  `std/process` (which also left its child process running), `ordered_map` and time zones
  leaked if `Alloc.exhausted` left them half way.
- **Fixed: a child that ended while a large write to its input waited for room ended the
  program too**, with SIGPIPE (Linux): `process.output_within(["sleep", "0.1"], …, input: big)`.
- **A hash map can have a seed of its own.** `std/collections/hash_map` said that each map
  chooses a seed; all start from the same one (`hm.SEED`), so keys an attacker chooses can
  collide. `hash_map` and `hash_map_with` now take an optional `seed`, which the program
  draws from `Rand` where keys come from outside: `hm.hash_map(string, u32, seed:
  random.next_u64())`. A custom `hash` receives it. Maps without one still behave the same
  on every run.
- **A second-class function can no longer outlive what it captures** (breaking, §11.6). It
  could leave its frame as the result of an effect operation, the operand of a `break`, the
  value of a `with` or of a block, the argument of a `ctl` operation, or through an effect
  instantiated with a function type (`Yield(fn() -> i32)`), and then read and wrote dead
  stack memory in every mode, Safe included. These are now compile errors; use a function
  pointer `^fn(…)`, or declare the captured local outside the block.
- **`cast` keeps the effects of a function pointer** (breaking, §6.6): `^fn() needs Log`
  casts to `^fn() needs Log + Out` but no longer to `^fn()`, whose callers would not know to
  handle `Log`.
- **The specification states what Safe builds guarantee** (§18.7): without foreign code and
  `@asm`, a program does what the language defines, traps, or runs forever.
- **An exit out of a deferred statement traps** (§8.8), in every mode. The checker rejects a
  `defer` that performs an `esc` or `ctl` operation, but the clause of an `fn` operation or
  a callback could still exit from inside one. Compiled programs then ran the rest of the
  statement and, during another exit, lost the second one silently; the interpreter reported
  an internal error. The specification no longer claims that a function with only `fn`
  operations is never unwound: a clause may perform an exit of its own (§12.2, §12.11).
- **The core of the type system is proved sound.** `proofs/` has a machine-checked proof (Lean
  4) that a well-typed program of a core of Gamma, with second-class functions, function
  pointers, effects, loops, `defer`, continuations and pointers, never uses a dead local, performs
  an effect without a handler, or exits to a `with` that has ended. CI checks it, and
  compares the proof's model with the compiler on random programs.
- **More of Gamma is proved** (`proofs/README.md`): a program that finishes has run each
  deferred expression once and left no fiber suspended; a callback's unlisted effects reach the
  handler from where it was written, never one inside the function that calls it; a function
  with an empty effect set depends on and changes only what its arguments lead to; removing the
  bounds checks that comparisons prove changes nothing; and what the dead-value check reports is
  a dead value on every run that gets there. A TLA+ model checks how Safe builds reclaim memory,
  over every interleaving of a few threads. CI checks all of it.
- **Constants cannot depend on addresses** (breaking, §6.6, §17.1). `p.addr()` in a compile-time
  evaluation gave an address of the compiler's own memory, different in each build, and so
  did `@hash` of a value that holds a pointer. Both are compile errors now. `s.index_of_ptr(p)`, the index
  of the element of `s` that `p` points to, and `p.align_offset(align)`, the distance to the next
  multiple of `align`, answer the usual questions without the address; the first works at compile
  time too.
- **The dead-value check rejected good programs** (§15.6, §15.7). It now accepts a use after a
  `with` or a loop that a handler's clause left before the `free`; a value taken from a place
  whose pointers were then replaced in a part of it, in an array in it, through a pointer into it,
  through a function value, or in a nested function; what `#tied` gave after another block of
  the same place was freed; and memory from an allocator installed inside another's `with`. It
  now also reports a returned value that a deferred call invalidates when another `defer` with a block
  is registered after it.
- **Fixed: two races in Safe builds.** An access could pass its check while another thread freed the
  object, between the check of its generation and that of its bounds, and a thread that came back
  from a system call could be missed by one waiting to reclaim memory that the call had used.
- **Fixed: Safe builds missed locals that an exit had left behind.** When a clause's `break`
  or a cancelled continuation left a `with` body, a loop or a block, pointers to its locals
  could still be read: by the rest of the clause after `k.cancel()`, by the deferred
  statements that the exit runs, and after the `with`. They trap now (§18.7).
- **Fixed: Safe builds trapped on valid deferred statements** with a loop whose body takes the
  address of one of its variables.
- **Fixed: Safe builds missed some dead locals.** A local of a block ended with its scope only
  if a branch or a loop bounded the block, so `p = { x := 7; f(&x) }` left a pointer that
  could still be read, as did a local or a pattern's variable whose address a nested function
  took. All of them trap now (§18.7).
- **Fixed:** a handler literal inside a function literal, a handler's clause or the body of a
  `for`, whose clause performs an effect handled outside both, was rejected with "performs the effect …, which the function does not
  declare"; and so was a `break` or `return` that uses a local of its block, in a branch
  where a second-class function is expected. A local function declared with its type, `f: fn(i64) -> i64 : fn(x) { … }`, and a
  `with … on` in a `defer` whose block has several ways out did not compile with the C back
  end.
- **Safe builds (`--mode=safe`, §18.7) no longer need Fil-C.** The C back end and the
  runtime check every access of Gamma code themselves, so any GCC or Clang makes a Safe
  build, for every target (also with `--target=<triple>`, freestanding and WASI), and
  ordinary C libraries link into it. Memory errors report their place in the Gamma source.
  What changes for programs that used Safe builds: C code is no longer checked (but C
  libraries built with AddressSanitizer link into a Safe build, and it checks them), and a
  fiber runs on memory of the runtime's rather than on the buffer it is given.
- **Blocks that C allocates have bounds and a lifetime in Safe builds** on Linux with glibc:
  a pointer that a C library returns traps past the end of its block and after the library
  has freed it. Other memory of C's, and all of it on other systems, has neither.
- **Safe builds are faster.** Repeated accesses to one object look up its bounds once
  (`spectral-norm` takes 1.8 times a Checked build instead of 2.7), and arenas give each
  allocation bounds within their own blocks instead of a block each (`binary-trees`: about 17
  times instead of 60). A pointer to an unnamed temporary made in a loop traps after the
  iteration, no longer only after the function.
- **A `ctl` operation no longer reads past its continuation in Safe builds.** The clause got
  stack bytes as the hidden part of the continuation. The `asan` test lane now also runs the
  tests of Safe builds, and found this.
- **A pattern that can fail is matched with `=`, not `:=`** (breaking): `if v? = x`,
  `while .Some(t) = next()`, `v? = x else return` and `.Circle(r) = s else return null`
  (§4.5, §8.2). The names were never variables and never took a type annotation, as `:=`
  suggested. Names, field paths and lists of them before `=` are still assigned to
  (`(x, y) = (y, x)`), so a constant is tested with `if v is m.MAX`, no longer with
  `if m.MAX := v`. `gamma fix` rewrites the old forms. In the tree-sitter grammar the form
  with `else` is a `pattern_binding` node instead of a `short_declaration`.
- **A package in a subdirectory of a repository is hashed without the rest of the
  repository.** The checksum in `gamma.lock` of a git or archive package with `subdir`
  covers its own directory and those of its path dependencies in the same repository, so a
  library that lives inside a large repository no longer costs a read of the whole
  checkout on every build (`gamma check` of a program using a 400 KB library inside a
  174 MB repository went from 0.96 s to 0.02 s). A symbolic link in such a package must
  point inside those directories. A lock written by an earlier `gamma` is still accepted
  and is rewritten with the new checksum, so `--locked` asks for it to be updated once.
- **The editor grammars no longer accept two forms that are not Gamma**: imaginary literals
  (`4j`) and names in a tuple type (`(q: u32, r: u32)`; write `struct { q, r: u32 }`). The
  tree-sitter grammar parses them as errors and has no `imaginary_literal` node any more;
  the VS Code grammar does not highlight `4j` as a number.

### Fixed

- `std/regex` finds what RE2 and Go find in two more cases: `x*` where `x` prefers to match
  the empty string (`(|a)*` in `aa` is now the empty match that `(|a)+` gives, not `aa`), and
  `matches` and `replace_all` after an empty match next to the previous one, which is
  skipped without trying the other alternatives there.
- An error about a type that must be plain data (`---`, `rawptr` reads, `.bits`, `.make(n)`)
  names the field that keeps it from being so, such as a `bool` in it.
- **`gamma build DIR` works without `-o`.** It took the directory's own name for the executable, and the
  linker failed. The executable is now `DIR/DIR`, which the `.gitignore` of `gamma new` covers.
- **A large `#global` array of zeros** was written out in the C of a program, four characters for
  each byte, and copied when it started. It now costs nothing, as through the native back end.
- **`main()` typed in the REPL** ran without end. The name is reserved there, and now says so.
- **A `?^[N]T` given to a `?[]T`** made a slice of a wrong address and length in compiled programs.
  The interpreter was right.
- **Coercions that did not work where the specification has them** (§6.4, §6.5): followed by
  wrapping (an array for a `?[]const T`, a `^Outer` for a `?^S`), inside an optional (`?^Outer` for
  a `?^S`), and written as conversions (`(^S)(&outer)`, `([]const u8)(array)`).
- **An error type written as a value** (`x := u8!u8`) is reported as a type where a value was
  expected, not as something `gamma` cannot check yet, and the message names whatever type is
  written there. `f!(x)`, which calls the function that the result `f` holds, works
  whatever `x` is (it failed when `x` could be read as a type), and so does a local alias
  `R :: u8!u8`.
- **`@write` to a function by its name** (`@write(keep, "{}", 12)`) or through a function pointer
  stopped the compiler; it works now, as the sink may be any `fn(bytes: []const u8)`.
- **Loops that compute a CRC bit by bit hung or gave 0 in Checked and Safe builds with gcc 15**,
  which translates such loops wrongly at `-O2`. Gamma turns the pass of gcc off that does it.
- **The native back end stopped at some loops whose body never goes on**, such as
  `for x in f() { trap("one") }`, in Checked and Fast builds.
- **The interpreter's backtrace of a trap in a `defer` of a cancelled fiber** names the calls that
  led to the fiber, as compiled programs do, not the clause that cancelled it.
- **The native back end could take forever on a long chain of conditions** joined with `&`, `|`
  or `~`, gave a wrong result for some masks of masks (`x & 1 & 255` was `x` where `x` has 8
  bits), and on x86-64 stopped at some comparisons with 64-bit constants.
- **Safe builds on Windows could hang, or stop with "stack overflow", when a DLL had freed blocks
  of C unseen.** The runtime asked Windows for the size of a block whose place another block had
  since taken, and that question can fault where the block is gone. The runtime now forgets a
  block when a new one covers any of its place, and takes a fault as the answer that the block
  is gone. Freeing a block could also search the address space for its end, or take the end of
  another block away.
- **Calling a compile-time function parameter called a top-level function of the same name
  instead**, if the module had one: in `f :: fn(const g: ^fn(x: i32) -> i32) …`, `g(1)` ran the
  module's `g`. The parameter hides it now (§4.6).
- **A compile-time argument may name an instance of a generic function for the parameters of
  the body it is in** (§16.5): `app(add(N), x)` passed `gamma check` but did not compile, and
  `Inner(size(T))`, field defaults, `@static_assert` and `when` conditions with such calls gave an
  internal message. The type of the argument may mention a type parameter too
  (`apply(same(T: T), x)`), and one that would have to determine a type parameter is reported as such.
- **Checking whether a `match` is exhaustive releases its memory as it goes.** A `match` of 82
  arms on a tuple of 30 `bool`s took 2 GB, and one of 133 arms more than 13 GB; they take
  under 100 MB, and a quarter of the time.
- In Safe builds, indexing an enum-indexed array with an enum value forged by `cast` or a
  `union` could access memory outside the array. It now traps.
- `---` was accepted only as the initializer of a variable, a field or an argument. It is now
  what the specification says, a literal for an unspecified value, accepted wherever a value
  of a known plain-data type is expected: `u8(---)`, `x = ---`, a function's result, a branch
  of an `if` or `match`, and an immutable binding (`x: u8 : ---`). In a fill,
  `[4]u8(..---)`, it is one unspecified `u8` for every element. §4.4 is rewritten around the
  value rather than around uninitialized storage.
- Reading an integer or float variable declared with `---` compiled to a read of an
  uninitialized C variable in optimized builds, which C leaves undefined. Such a variable is
  now zero there.
- The parts of an array or struct left unspecified by `---` could read as two different
  values in optimized builds made with Clang (`buf: [8]u32 = ---; x := buf[0]` with
  `x is x` false through a call), since C leaves uninitialized memory undefined. Such
  parts are now zero, or for large values memory the C compiler must treat as holding
  some value; measured programs run no slower.
- The check that values are not used after the memory they refer to has ended (§15.6)
  missed uses after a `with` that a handler can leave: writing an element of a slice in
  its body (`t[0] = x`, `&t[0]`) counted as assigning the slice, so a later
  `free(t); t[1]` went unreported.
- A vector with every lane `-0.0` made from one value (`V(..x)`) had lanes of `0.0` in
  compiled programs. The interpreter was right.
- The Zed extension failed to load its highlighting ("Invalid node type `enum_type`"):
  it built the tree-sitter grammar at a commit older than its queries. It now builds the
  current grammar, and `editors/zed/check-queries.sh` (run in CI) fails when the grammar
  at the pinned commit is not the repository's.
- Six names of the runtime were missing from the names that foreign members and exports
  may not use (§23.5), so a program could declare one and clash with the runtime when
  linked.
- Building a program with a `#thread_local` variable failed in the C compiler ("`gm_gi…`
  undeclared") when the build was split into several C files, as larger Debug builds and
  `gamma test` are: the variable's accessor came before the variable.

## 0.7.0 - 2026-12-19

This release widens what is known at compile time and makes conversions uniform. Constants
may keep slices of the arrays they write; compile-time value parameters take simple enums
and plain `#bits` structs, and arguments computed from a generic body's parameters
(`Inner(N + 1)`); field defaults may name a generic struct's parameters. A parenthesized
type converts or constructs, `?E(x)` and `T(e)` replace `E.from_tag` and `.tag()`, and
`while`, `for` and `with` take `=>` bodies. Four lint rules prefer the short forms, which
all of Gamma's own code now uses. `gamma` builds firmware for 32-bit Cortex-M and RISC-V
machines, `gamma check` checks libraries, `--notes` shows the bounds checks left in loops,
and `--seed=N` makes the interpreter vary thread schedules and short reads reproducibly.
Generated code is faster (smaller `HashMap` slots, vector masks as bits, `static const`
data), the interpreter is 1.6–3× faster with threads and fibers, and every release is now
tested under AddressSanitizer.

### Breaking

- **`?E(x)` replaces `E.from_tag(x)`.** An integer of any type becomes a simple enum through
  the conversion to the optional enum, `null` for a value that is not a tag. `gamma fix`
  rewrites `E.from_tag(x)`.
- **`T(e)` replaces `e.tag()`.** Every enum, payloads or not, converts to its tag type or a
  wider integer type, giving its tag. `gamma fix` rewrites `e.tag()`.
- **`struct`, `enum` and `union` literals in expressions take no postfix operators**, like
  blocks: write `(struct { … })(…)` and `[2](struct { … })(…)`; the error carries the fix.
- **The `std/http` server sends `Date`** on every reply, as RFC 9110 requires of a server
  with a clock, so `handle_connection` and `serve` now need `Clock` (a test's fake clock
  dates replies deterministically). `http.write_date` formats a time the same way, for
  fields such as `Last-Modified`; a handler may not add `Date` itself.

### Language

- **Constants may keep slices of the arrays they write.** A temporary array in a constant's
  initializer (or a `#global` initializer, a default value, or a local evaluated at compile
  time) lives in static memory, so `TOOLS :: [_]Tool((name: "cc", flags: [_]string("-O2")))`
  compiles; before, each array had to be a constant of its own. A function literal in an
  initializer keeps its own temporaries, and returning a slice of one is now reported there
  (§15.1, §17.4).
- **Computed compile-time arguments.** In a generic body, an argument of a compile-time value
  parameter or a generic type may be computed from the body's type and value parameters:
  `Inner(N + 1)` in a field type, `sum(N - 1)`, `Scaled(k * 3)` or `Inner(@size_of(T))` in a
  body. Each instantiation evaluates it, and a failure is a compile error there (§16.5).
- **Simple enums as compile-time values** (§16.5): `const m: Mode`, `Coded(.B)`. The spec
  now lists the types a compile-time value may have, and a parameter of any other type (a
  pointer, a slice, `?u8`, a struct with a `string` field) is an error at its declaration
  instead of "not supported yet" at each use.
- **Plain `#bits` structs are compile-time values**: `Tagged :: struct(m: Mode)` and
  `fn(const m: Mode)` take one, keyed by its underlying integer (§16.5).
- **Field defaults may name a generic struct's parameters**: `buf: [N]u8 = [N]u8(..0)`,
  `cap: usize = N`. Such a default is checked once and evaluated at compile time for each
  instance, including instances that a generic body constructs (§5.10, §17.2); before, it
  was a spurious "unknown name" error or reported as not supported.
- **Conversions take any type and give it as the expected type.** A parenthesized type
  converts or constructs (`(^fn() -> i32)(f)`, `(struct { a: i32 })(a: 1)`,
  `(enum { A, B }).A`), and `Dir(.N)` needs no other context.
- **`=>` bodies for `while`, `for` and `with`**, as for `if`: `while i < n => i *= 2`,
  `for x in xs => total += x`, `with h => run()`. In a head, `=>` after `or name` begins the
  body (`while a or b => step()`) rather than a capture.
- **Byte slices print as numbers with an integer format kind.** The new kind `d` writes
  integers in decimal, and `d`, `x`, `X`, `o` and `b` on an array or slice of integers apply
  to each element: `{:d}` of a `[]u8` writes `[222, 173, 65, 66]` where `{}` writes the
  bytes themselves, and `{:02x}` writes `[de, ad, 41, 42]`. The spec now states which bytes
  a quoted string escapes (`\xHH` for every byte outside valid UTF-8).
- **Generic types:** `T :: Pair(i32)` declares a local alias, and a generic type used
  without its arguments (`Opt.None`, `Pair(a: 1, b: 2)`) or applied where a value is expected
  (`x := Opt(f32)`) is reported as such.
- **A generic type applied to value arguments is reported as a type**, as one applied to
  types is: `x := Buf(10)` says "expected a value, found the type `Buf(10)`" instead of
  suggesting a construction, and `Buf(1, 2)` reports what is wrong with the type's
  arguments. The construction hint remains for `Pair(a: 1, b: 2)`, which names fields.
- **`?T` infers `T` from a non-optional argument** (§16.2): `first(box)` against
  `first :: fn(T: type, b: ?Box(T))` no longer needs `T` written out.
- **Type names show value arguments as constants:** `At(Pt(x: 1, y: 2))`, `Run(.Fast)`,
  `Clamped(0.1, 1.0)`, where an error used to say "expected `At(Pt(…))`, found `At(Pt(…))`"
  and an `f32` argument showed all the digits of its `f64` value.

### Standard library

- **`std/big` gains `bit_and`, `bit_or`, `bit_xor` and `bit_not`**, acting on two's
  complement forms of unbounded width as the built-in operators do on signed integers
  (negative numbers included), like `shr`, and `wrap_u128`, the low 128 bits as `.wrap`
  gives them.
- **`std/big` writes and reads long numbers in halves**: `to_string`/`write` split a number
  of more than 40 limbs at a power of the base and `parse` multiplies the high half by one.
  A 477,000-digit number now prints 3.5× faster (445 ms instead of 1,574 ms) and parses
  4× faster (46 ms instead of 190 ms).
- **`std/ascii` gains `hex_value(c: u8) -> ?u8`**, returning the value of a hexadecimal
  digit (0–15) or `null`.
- **`std/arena` implements `handler Alloc for ^Arena`**, so `with &arena { … }` works as well
  as `with arena.allocator() { … }`.
- **`HashMap.entry`** hashes the key once on a miss, where it hashed it twice.
- **`std/big` divides faster:** an in-place path for divisors as long as the dividend, and no
  allocation of quotient limbs for one-limb and equal-length divisions.
- **`std/regex`** skips ahead 32 bytes at a time to a required literal byte, and replaces with
  a template without `$` by copying it.

### Tooling

- **32-bit freestanding targets.** `gamma build --target=thumbv7em-none-eabi` (Cortex-M4/M7)
  and `--target=riscv32-unknown-none-elf` build firmware objects with clang, which `gamma`
  asks for `__int128` on 32-bit targets (`-fforce-enable-int128`); the object carries the
  128-bit division and conversion routines that 32-bit support libraries lack. `@target.arch`
  gains `.Arm` (32-bit Arm and Thumb) and `.Riscv32`. 32-bit x86 is reported as unsupported
  (its structs align 8-byte values to 4 bytes) rather than as lacking `__int128`. CI runs the
  freestanding test firmware on QEMU's Cortex-M4 and 32-bit RISC-V boards.
- **Four lint rules prefer the short forms**, each with a fix: `needless-return` (`return v`
  at the end of a function, or of a branch that ends it, is `v`), `prefer-arrow` (a function
  body of one expression is `=> e`, and a one-line `if` that gives a value is
  `if c => a else b`), `prefer-or-and` (`if v? := x { v } else { d }` is `x or d`, and
  `if v? := x { f(v) } else { null }` is `x and v => f(v)`) and `prefer-typed-constant`
  (`X :: u32(5)` is `X: u32 : 5`, §6.3). The compiler, the libraries, the examples, the
  tools, the tests and the guide are written in these forms.
- **`gamma check` checks a library.** A root module without `main` is checked as a library,
  with its tests, as `gamma tir` and `gamma test` check it, instead of failing because it has
  no `main`; `gamma fix` does the same. `build` and `run` still require `main`.
- **`--notes` shows the bounds checks that stay in loops.** `gamma check --notes` (also
  `build` and `run`) notes each bounds or slicing check of the package that stays inside a
  loop after comparisons removed the ones they prove, which Debug and Checked builds perform
  on every iteration, and says how many of the package's checks were removed.
- **`--seed=N` varies what the interpreter would do the same way every time.** With
  `--backend=interp`, the seed chooses how long each thread's turn is and which thread runs
  next, wakes futex waiters early now and then, and cuts reads and writes of files, sockets,
  pipes and standard input short, as systems may. Correct programs print the same for every
  seed; a program that races or assumes whole reads shows it, and a seed reproduces its run.

### Speed

- **`HashMap` slots keep their state byte after the key**, in padding the key leaves before
  the value or in the slot's tail padding, so no slot is larger than before and many are
  smaller: `HashMap(u64, u32)` 24 to 16 bytes, `HashMap(string, u32)` 32 to 24.
  k-nucleotide runs about 5% faster.
- **Vector masks of 16 lanes or more read as bits on x86.** `first()`, `any()`, `all()` and
  `count()` gather the mask with one byte movemask per 16 lanes (`pmovmskb`) instead of
  reading its bytes as words, and a mask fresh from a comparison folds to the comparison and
  the movemask. Byte search (`index_of` on bytes, `str.find`) is about 3× faster in Fast
  builds, and `revcomp` from the Benchmarks Game about a fifth faster.
- **Fast mode (`--mode=fast`)** now compiles generated C at `-O3 -fomit-frame-pointer` and
  all native modes pass `-fno-math-errno`.
- **Constants are `static const` data.** Compile-time constants and constant call arguments
  are written as `static const` initializers, in dependency order, so the C compiler can fold
  them, and an indirect call through a constant table of functions (such as an allocator's
  vtable) can become a direct call.
- **Calls in a `with` of one handler go straight to it.** Outside Debug builds, an effect
  operation performed directly in the body of a `with` that installs a single handler
  (including `handler E for T` declarations, as in `with &arena`) calls that handler's clause,
  and skips the check for an exit when no clause can exit.
- **Wrapping arithmetic and vector operations compile directly.** Unchecked integer
  arithmetic in Fast mode is a plain wrapping operation in C; `#simd` `.reduce_sum()` (up to
  16 lanes) and `f32`/`f64` `.sqrt()` stay in vector registers; a 16-lane `.swizzle()` with
  SSSE3 is two instructions (a saturating add and `pshufb`).
- **Interpreted calls stay in the machine's loop on fibers and with threads.** Once a
  program had started a thread or was running on a fiber, every call in the interpreter went
  the general way, through a native call per Gamma call; such calls now take the fiber's
  stack budget and count toward the thread's turn in the loop as well. Threaded programs run
  1.6–3× faster with `--backend=interp` (`binarytrees` 3.1×, `fannkuchredux` 2.1×,
  `spectralnorm` 1.7×, `mandelbrot` 1.6×).
- **Float vector arithmetic in the interpreter** works on whole `#simd` vectors of `f32` and
  `f64` instead of a lane at a time through the general operator: `nbody` 2.7× faster with
  `--backend=interp`.
- **Integer to `f64` conversions in the interpreter** (`f64(x)`, `x.to(f64)` on integers of
  8 to 64 bits) are one instruction of the machine's loop instead of a call of the general
  conversion: a float loop counting with an integer runs 3.9× faster with `--backend=interp`.
- **Loading sources finds line starts with the vectorized byte search** and checks for
  non-ASCII bytes 32 at a time: `gamma check compiler` runs 2% fewer instructions.

### Documentation

- **The design rationale moved out of the specification** into design documents in
  [`docs/design/`](docs/design/README.md), organized by topic (syntax, values and memory,
  numbers and vectors, failure and absence, functions and effects, generics and traits),
  with the rejected alternatives under the topic they belong to. Appendix C of the
  specification now lists them, and the website renders them.
- **Operators with `|` show correctly in tables.** The saturating operators and bitwise or
  in the operator tables of the specification and the guide for Zig programmers broke their
  rows on the website and on GitHub; they are now written `\|`, and the website's build
  fails on a `|` inside code in a table row.
- **`docs/design/string-type.md`** records, with measurements, why `string` stays an alias of
  `[]const u8` rather than a type of its own.
- **The primer** (`docs/primer.md`, `gamma primer`) is tightened into a compact reference for
  coding agents.
- **The README and the Benchmarks Game comparison** (`bench/game/README.md`) are revised,
  measured against the fastest C (`gcc`), C++ (`g++`) and Rust (`rustc`) programs.

### Testing

- **Removing bounds checks has a reference.** `GAMMA_KEEP_CHECKS=1` keeps every bounds and
  slicing check that comparisons prove unneeded. The differential tester runs each program
  in the interpreter that way as its reference, besides the usual interpreter and C runs:
  both back ends run the same lowered code, so a check removed wrongly made them agree, and
  only the reference shows it (a compiler that took `<=` for `<` was caught within 200
  seeds). A new generator area, `edges`, compares indices with lengths and then changes the
  index, the slice or the meaning of the comparison.
- **Floors on removed checks.** The `lir/floors` test counts, by `gamma check --notes`, the
  checks left in every example and benchmark, overall and in loops, and fails if a change
  leaves more than `tests/lir/floors.txt` records. The `lowers` tests now lower the
  `examples/calc` module as a whole; its `main.gm` alone did not check, so it was skipped.
- **The guide's code is checked.** The `doc_examples` suite checks the code blocks of every
  chapter of `docs/guide/`: programs run through both back ends, blocks without `main`
  type-check as libraries, and error examples must fail on their `// error:` lines. This
  found and fixed a use-after-free example that the compiler rejects, a wrong comment on
  pattern alternatives, and unformatted blocks. A ```` ```gamma continued ```` block is checked
  with the library blocks before it, so examples that build on earlier ones are checked
  too; that caught chapter 3 binding an optional's payload with a bare name, which binds
  the optional itself (`name? => name` is the payload).
- **Differential testing of enums and tags.** `tools/difftest` generates simple enums with
  explicit, sparse tags, their conversions to and from integers, enum-indexed arrays,
  `match` on integers (ranges, alternatives, guards) and on enums, compile-time value
  parameters and `=>` loop bodies.
- **Differential testing of control flow and bit structs.** `tools/difftest` generates a
  `#bits` struct with a nested `#bits` field (construction, spreads, field reads and writes,
  conversions, bitwise operators), slices of structs read and updated through functions,
  labeled loops left by `break` and `continue` to the label, an iterator with a result and
  `defer`s left early by `break` with a value, `continue` to an outer loop, `return` and
  `try`, and a function of random nested blocks and loops whose `defer` and `errdefer`
  record the order in which they run.
- **Differential testing of vectors, floats and closures.** `tools/difftest` generates
  `#simd` vectors of integer and float lanes (lane arithmetic, masks and `select`, shuffles,
  reductions), a `#vec` math vector with `dot`, a `#soa` array of a struct, the float
  methods and float-to-integer conversions, closures made in a loop that capture its
  variable, and labeled `with` expressions left by `break` from their body and from a
  clause of a nested `with`'s handler.
- **AddressSanitizer lane.** The `asan` lane of the `lanes` suite (`GAMMA_TEST_LANE=asan`)
  builds every run test with `-fsanitize=address` and leak checking; the release workflow
  runs it with gcc and Clang, with the runtime's own tests and a sanitized compiler building
  itself, before it publishes. The runtime tells the sanitizer of each fiber switch, so
  fibers on any stack are checked without false reports. `//! asan: skip <reason>` leaves
  out a test (stack-overflow traps, which the sanitizer reports itself). The sanitized
  compiler also runs the whole `conformance` suite, its interpreter and compile-time
  evaluator included.
- **Obsolete and duplicate conformance tests removed.** Two lexer tests written in the
  syntax before 0.6.0 (one of them for the newline rule that `match` bodies switched off),
  two parse tests that copied the core library and the allocation model of earlier
  specifications, a parse test of one-line lists (a distinction that newlines as
  whitespace removed), and `run/hello`, which repeats `examples/hello.gm`.

### Fixed

- **A block at the end of a body gives its value**, as §8.1 says: `fn(x: i32) -> i32 { { y
  := x + 1; y * 2 } }` was rejected (the value unused, the end of the body reachable), so a
  value kept inside a block with its own `defer`s had to be written `return v`.
- **`gamma fmt` keeps `!` tight against a string after a block**: `!"too big"` beginning
  the element after a `while … { … }` was written `! "too big"`.
- **`gamma lint` no longer calls `usize(e)` of an enum `e` a needless index conversion**:
  the enum converts through its tag, and an index may not be an enum, so the suggested
  `xs[e]` did not compile.
- **`std/big` multiplication of factors of very different lengths** trapped on a slice
  bound once both were past Karatsuba's threshold and one was at least about three times
  longer (a 1,000-limb number times a 200-limb one): the scratch space was sized for
  similar lengths. The longer factor is now cut into pieces as long as the other.
- **The interpreter's loop is optimized by Clang 19 and later** (and Apple clang 17 and
  later, which builds the macOS release) again. It had grown past the size at which the C
  back end has those compilers build a function without optimization, so
  `--backend=interp` and `gamma repl` ran 10 to 20 times slower with them. The size is now
  4,000 temporaries, where Clang 19 still optimizes the worst case in about a second.
- **An enum with explicit tag values and no tag type** is reported once, at its first
  value, instead of once per variant.
- **A chain of `!` or `?` on a value that is neither an optional nor a result** reported one
  error per link, and rendering them took time quadratic in the chain's length (9.6 s for
  50,000 links); the mistake is now reported once. The message names the sigil written
  (`` `?` unwraps an optional or a result``), where it said `` `!` `` for both.
- **Padding of `#bits` structs stays zero.** `B(..u)` kept the bits of `u` under padding
  fields `_`, so two values with equal fields could differ by `is`, `U(b)` and the bitwise
  operators; it now drops them. `~` left the padding of a nested `#bits` field complemented;
  it now keeps it zero as it does the struct's own.
- **GCC 16 no longer crashes on a constant that points into the middle of another** (a slice
  `XS[1..]` of a constant array, read in a function): such a pointer is written in the C
  static initializer as the address of an element or field (`&xs[1]`, `&xs[0].f2`) instead
  of `(const uint8_t *)xs + n`, which GCC 16 fails on with an internal compiler error from
  `-O1` up.
- **Float-to-integer conversions in freestanding programs** (`.trunc`, `.floor`, `.ceil`,
  `.round` to an integer type) called the C library's `trunc` and its relatives on targets
  without instructions for them (and in Debug builds everywhere), which a freestanding object
  must not need. The runtime now rounds itself there.
- **Stack-depth checks of the interpreter and the compile-time evaluator under
  AddressSanitizer.** They measured the stack by the address of a local, which the
  sanitizer's use-after-return checks move to a heap-allocated "fake stack": deep
  compile-time recursion crashed a sanitized compiler instead of reporting a stack
  overflow. They now read the frame address, which also speeds up interpreted calls
  (recursive `fib` in `gamma run --backend=interp`: 2.8× faster).
- **Compile-time value parameters of float, struct, tuple and array types.** A generic
  body that used one, as `clamp :: fn(const lo, hi: f32, n: f32) -> ?Clamped(lo, hi)`
  does, stopped both back ends with "an expression left over from generic checking".
- **Negative integer value arguments in C builds.** `Ranged(-5, 5)` made the compiler trap
  while naming the type.
- **Generic `@offset_of(S(T), field)`.** `@offset_of` on a generic struct type now defers
  evaluation until monomorphization instead of computing field offsets against uninstantiated
  type parameters.
- **`#simd` fields in structs** keep the alignment of their vector type in C builds; they were
  laid out as plain arrays, so loads of them could be misaligned.
- **Bounds checks after a `with` block.** A local changed inside a `with` block's body could
  keep a bounds check removed that the change made necessary; what comparisons proved about
  it is now forgotten across the block.
- **`#global` initializers that call functions** compile the functions those call in turn
  (and the generic instances they use); C builds failed on the missing definitions.
- **A clause that cancels its continuation** (`k.cancel()`) no longer reads its handler's
  node from the cancelled fiber's finished frames afterwards, where the operation was
  performed through a function value: the clause keeps its own copy.
- **Fiber records are freed when their thread ends**, rather than kept by each thread that
  ran a `with … on` until the process exits.
- **Unsigned subtraction under gcc 15 and 16.** Their `-O1` if-conversion miscompiled
  `__builtin_sub_overflow(x, 1, &r)` followed by a fallback to `x`, so `x -? 1 or x` could
  give 4294967295 for 0. Checked, optional and saturating unsigned subtraction now compile
  to the wrapped difference and a comparison, which gives the same machine code.
- **`example5_sys_abi_wrappers` under Clang.** The test hides its re-typed function
  pointers from the C optimizer with `@black_box`, as a C caller in another file would hold
  them; Clang otherwise compiled the call to `ret_s3` by its own signature and lost the
  returned pointer. §18.4 now lists calls through a function pointer re-typed beyond what
  `cast` allows as undefined behavior.
- **Smaller fixes:** a trap in an interpreted built-in no longer leaks its scratch memory;
  compile-time float `min` and `max` keep the sign of zero; `make_aligned` reports the
  alignment it used when the size overflows; `std/http` cannot overflow adding chunk sizes;
  `gamma fmt --check -` checks standard input instead of formatting it; `gamma test` removes
  its temporary directories when a build or run fails; `gamma doc` lists `f16` among the
  primitive types.

## 0.6.0 - 2026-12-12

This release revises the syntax. Newlines are whitespace: `;` separates statements and
`,` the items of every list. `or` and `and` work on optionals and results and replace the
fallback `else` and `?.`; `x?` and `x!` unwrap; tagged unions are `enum`s with `V(T)`
payloads. The compiler, the libraries, the examples, the documentation and the editor
support are all written in, or read, the new syntax, and code written for 0.5.0 has to be
rewritten in it. The compiler now rejects uses of memory whose lifetime has certainly
ended (§15.6), with no annotations, and the standard library declares what its calls do
to the memory they reach with `#tied` and `#invalidates` (§15.7). The language gains
anonymous structs, type functions, `const N: usize` parameters, integer limits as members
and spreads for fills. The ten Computer Language Benchmarks Game programs in `bench/game/`
run in less than twice the time of the fastest C programs when built for the processor,
thanks to a lazy-DFA `std/regex`, a 64-bit-limb `std/big`, allocator `remap` and vector
`swizzle`.

### Breaking

- **The syntax is revised (Appendix A.7).** Newlines are whitespace: `;` separates
  statements and `,` separates fields, variants, effect operations, match arms and
  handler clauses. `or` and `and` work on optionals and results (`x or 0`,
  `x or e => d`, `x and v => d`, case blocks) and replace the fallback `else`; mixing
  them without parentheses is an error. `x?` unwraps an optional and `x!` a result, with
  the patterns `p?` and `p!`; a bare name in a pattern binds the value as it is. Also
  new: `if c => a else b`, condition sequences `if (s; c)` and `while (s; c)`, `enum`
  with `V(T)` payloads for tagged unions (`union` is the untagged one), stacked match
  alternatives and `where` guards, `resume(k, v)`, `@target` and parentheses around
  destructuring (`(a, b) := e`). Optional chains `?.` are gone; `and` reaches into an
  optional. The compiler, the libraries, the examples, the tools, the tests and the
  documentation are written in it, and the editor support reads it: the tree-sitter
  grammar has `or_expression`, `case_block`, `enum_type` with `variant_payload`, the
  untagged `union_type`, `arrow_if_expression`, `condition_sequence` and
  `while_expression` (formerly `while_statement`), and no longer has `else_expression`
  or `else_if_clause`: `else if` is an `if_expression` inside the `else_clause`.
- **Error recovery follows the separators.** After a syntax error the parser resumes at
  the next `;`, or at the next `,` of the list it is in, skipping balanced brackets, so
  an error inside parentheses reports once. `try x or y` is an error with two fixes,
  `try (x or y)` and `(try x) or y`. `gamma doc` writes the separators in the
  declarations it shows.
- **`enumerate(xs)` yields `(usize, T)`,** as the spec says (§21.1), instead of the named
  `(i: usize, x: T)`: `for i, x in enumerate(xs)` is unchanged, and a single binding
  reads `p.0` and `p.1` instead of `p.i` and `p.x`.
- **Compile-time value parameters are written `const N: usize` (§16.5).** The old
  `N :: usize` read as binding `N` to the type `usize`, which is what `::` means
  everywhere else; the parameter is now declared like any other (and like a generic
  type's `N: usize`), with `const` saying that its value is known at compile time:
  `rotate :: fn(const N: usize, T: type, a: [N]T, by: usize)`,
  `print :: fn(A: type, const template: string, args: ..A)`. `N :: T` in a parameter list
  is a compile error whose fix `gamma fix` applies. `const` is not written on type or
  effect-set parameters, rest parameters, function types or a type's parameters.
- **Uses of dead values are compile errors (§15.6).** A pointer, many-pointer or slice
  into an object whose lifetime has ended is dead: it may be overwritten, and its length
  and address read, but any other use is an error, and a compile error where the
  compiler can see it is certain. Each function body is followed by itself, through the
  pointers its own locals hold, knowing only `free`, `free_aligned`, `destroy`, the ends
  of scopes and the deferred statements that run at them; whatever it cannot see is taken
  to be alive, so only code that is wrong on every path is rejected. This rejects use
  after `free`, double `free`, returning what a deferred `free` frees, returning or using
  a copy of a local's address after the local ends, and freeing a local's storage. No
  annotations are needed, and every build mode accepts the same programs.
- **Contracts: `#tied(p)` and `#invalidates(p)` (§15.7).** Two function attributes tell
  callers what a call does to the memory its arguments reach: `#invalidates(l)` may free
  or move what `l` owns (the memory reached through the pointers stored in it), and the
  result of a `#tied(m)` function points into memory reached through `m`. The rules of
  §15.6 apply them at each call, telling fields apart (pushing to `t.a` leaves pointers
  into `t.b` alone), and memory allocated inside `with a.allocator() { … }` belongs to
  `a` (freeing one such block leaves the others alive). The standard library declares them: `push`, `insert`, `extend`, `reserve`,
  `write`, `collect`, `into_slice` and `deinit` of `List`, `put`, `remove`,
  `remove_entry`, `entry` and `deinit` of `HashMap`, and the growth functions and
  `deinit` of `Deque`, `OrderedMap`, `SoaList`, `Heap`, `BitSet`, `Arena` and the other
  types with a `deinit`, are `#invalidates`; `get_ptr` of `HashMap`, `Deque` and
  `OrderedMap`, `HashMap.entry`, `Arena.allocator`, the `std/str` and `std/path` views
  (`trim`, `strip_prefix`, `split_once`, `base_name`, …) and the fields of a `csv` record
  are `#tied`. Breaking: a pointer into a list used after a `push` is now an error even
  when the capacity happened to suffice; take it again after the call, or keep the index.
  `gamma doc` and hover show the contracts.
- **Constant bounds past an array's end are compile errors (§7.9).** An index or slice
  bound written with literals and constants (combined by plain `+ - * / %`) that the
  bounds check is certain to reject is now an error: `a[4]` on a `[4]i32`, `buf[SIZE]` on
  a `[SIZE]u8`, `a[1..5]`, and a slice whose constant bounds are reversed (`s[3..2]`) on
  any base. Such code trapped before; `a.get(4)` still gives `null`.

### Language

- **Integer limits are members (§5.2):** `u8.max`, `i16.min`, also through an alias, are
  constants of the type. `usize`, `isize` and type parameters have none (their limits are
  `@min_value(T)` and `@max_value(T)`), and `u8.MAX` is an error whose fix is `u8.max`.
- **Fills and bits are spreads (§7.11):** `[256]u8(..0)`, `[Dir]u32(..0)`, `F4(..1.0)` and
  `#soa [N]S(..s)` give every element one value, which is checked once; a tuple or array
  that is not an element spreads as before (`[2]i32(..(3, 4))`). `Mode(..u)` makes a
  plain `#bits(U)` struct from a `U`. `Mode(u)` and `fill: x` are errors whose fixes
  write the spread.
- **Anonymous structs (§5.10):** a `struct { … }` written anywhere
  but as the whole initializer of a binding is anonymous and structural: it is the type of
  the anonymous struct literal with its fields, `divmod :: fn(n, d: u32) -> struct { q,
  r: u32 } => (q: n / d, r: n % d)`. Its fields take no `pub`, defaults, `using` or
  attributes, and it is not generic. A value of it coerces to a named struct with the
  same fields in the same order, all visible; `(..p)` goes the other way, and an error
  that expected the anonymous struct says so. An anonymous struct literal where a struct
  is expected constructs it (`p: ?P = (x: 1, y: 2)`, `[_]QR((q: 1, r: 2))`), and
  `struct { a: u8, b: bool }(a: 7, b: true)` constructs an anonymous struct. A tuple
  has no names (§5.9): `(a: T, b: U)` as a type is an error, except as a variant's
  payload, and its fix writes `struct { a: T, b: U }`.
- **Type functions (§16.4):** `Pair :: fn(T: type) -> type => struct { first, second: T }`
  declares the generic type `struct(T: type) { … }`, with its namespace and methods; a
  type function with any other body is a generic alias, expanded where it is applied:
  `Grid :: fn(T: type, W, H: usize) -> type => [H][W]T`, `Opt :: fn(T: type) -> type =>
  ?T`, so a parameter `x: Opt(T)` infers `T` from a `?u8`. Parameters may have defaults;
  `const`, `needs` and `where` are errors.
- **`and` chains results whose error types differ (§7.8):** `one(n) and v => two(v)` with
  `Small!i32` and `Big!i32`, where `Small` lifts into `Big`, is a `Big!i32`, whichever
  side the lifting error is on; two error types neither of which lifts into the other
  are an error. A capture's body continues the chain of its `and` or `or`, so the other
  word in it is mixing, which is an error: `x or e => (a and b)`. Messages
  write fallbacks with `or` and tagged unions as `enum`.
- **Contracts may name a field path (§15.7).** `#tied(r.fields)` and
  `#invalidates(r.buf, r.fields)` narrow a contract to fields below a parameter, so a type
  that reuses one buffer and keeps another is described exactly. `std/csv`'s `next` and
  `header` declare theirs: a record kept across the next call of `next` is a compile
  error, while the header stays valid.
- A `break v` that gives a `with` its value is coerced to the `with`'s optional or
  result type, as a `return` value is (§12.7.1).
- `name:` before `while`, `for` or `with` is a label in an item
  of a parenthesized list too, so `(l: for x in xs { … })` is a labeled loop, not a named
  element (Appendix A.7). `and` or `or` with a left operand that is neither a `bool`, an
  optional nor a result is one error that says so.
- **Mask `first()`** (§5.6.2): `m.first()` gives the index of a mask's lowest set lane,
  or `null`.
- `v.swizzle(idx)` on vectors of `u8` or `i8` lanes (§5.6.2): the lanes of `v` at
  indices known only at run time, 0 where an index is past the last lane. For 16 lanes it
  is one `pshufb` on x86 with SSSE3 (`CFLAGS=-mssse3` or a later `-march`), and a loop
  elsewhere. fannkuch-redux keeps its permutations in vectors with it: 3.8 s, down from
  8.6 s, against 2.3 s for the fastest C program.

### Standard library

- Allocators may have a `remap` (§15.2): moving a block to one of a new size more cheaply
  than a new block and a copy. The heap allocator's uses `realloc`, which moves the pages
  of a large block, and `List` asks for it before copying (§21.5), so growing a list to a
  gigabyte costs a fraction of the time it did. Allocators built with `AllocVtable(…)`
  without it keep working.
- `Arena.reset` (`std/arena`) empties an arena for reuse, keeping its latest chunk, so a
  loop that fills and empties an arena stops going back to the heap.

### Tooling

- `gamma doc --brief` prints only the signatures of a module's public declarations, each
  after the first sentence of its doc comment: about half the size of the full page, for
  a quick look at an API (`gamma doc --brief std/str`). With `--all` it lists every
  module below a directory.
- `--diag-format=json` gives each diagnostic a `spec` field: the sections of the
  specification its message, labels and notes cite (`"spec":["7.6"]`), so that a tool can
  run `gamma spec 7.6` without parsing the message.
- `gamma fix` adds a missing clause of a handler declaration that needs the effect it
  handles as one passing the operation on (`exhausted(self, size, align) =>
  Alloc.exhausted(size, align)`).
- Lint rules `missing-invalidates` and `missing-tied` (allowed by default): a `pub`
  function whose body implies a contract it does not declare; `gamma lint --fix` adds it.
- **The `stale-element-pointer` lint is the dead-value analysis in may-mode.** It reports a use
  after a call that may free or move the memory a pointer or slice points into on some
  path, for any container with contracts and for functions whose bodies grow a list,
  directly or through the functions they call (inferred by field path). It no longer
  reports reading the length of such a slice, nor a slice of a list's items kept across
  an assignment of a new list, and its message names the call.
- `tools/difftest` tests the dead-value rules: each seed adds a function of heap and arena
  pointer code, which every back end must run alike, and checks that `gamma check` rejects
  exactly the uses that a model of §15.6 and §15.7 rejects, and only uses of memory that
  has ended in every run (`--oracle-only`, `--print-oracle SEED`).
- The `present-only-binding` lint is removed: it reported a bare name that matched only a
  present value, which no pattern does any more (a bare name binds the value as it is,
  and `x?` says that it tests). An incomplete `match` still points at an `x?` that left
  `null` uncovered.
- Messages call a tagged union an enum (`cannot infer the enum type of `.A` here`,
  `` `@variants` takes an enum type``), and an untagged union an untagged `union`; the
  tag-type hint writes `enum u8 { … }`. `gamma doc` lists enums under "Enums", apart from
  untagged unions. `#c_union` is not an attribute one writes: it is an error that says
  an untagged union is `union { … }`.
- `gamma decls` shows an enum as `enum u8 Shape` with variants such as `Circle(f64)`, and
  an untagged union as `union`, as they are declared.
- The error for a pattern `x.B`, which is what `.A => x` followed by `.B => …` on the next
  line reads as, notes that a `,` is probably missing after the previous arm.
- An operator after an element that begins with `if`, `match`, a loop or a block, such as
  `if c { a } else { b } + 1`, is reported as such, with the parenthesized form to write
  instead of "expected an expression" (§2.8).
- `flag and opt` with a `bool` on the left and an optional or a result on the right is one
  error that says a `bool` takes only another `bool` and suggests `if c => x else null`,
  instead of two type mismatches (§7.8).

### Speed

- `bench/game/`: the ten problems of the Computer Language Benchmarks Game (n-body,
  spectral-norm, mandelbrot, fannkuch-redux, fasta, reverse-complement, k-nucleotide,
  binary-trees, pidigits, regex-redux), with how to build, check and time them against
  the C programs in `bench/game/README.md`.
- **`std/regex` searches with a lazy DFA.** A search looks at each byte of the text once,
  on a DFA built from the pattern as the text needs its states, kept in memory allocated
  with the regex; the backtracking-free simulation (the Pike VM) now runs only where the
  DFA cannot go: patterns with anchors or word boundaries, non-ASCII text that the
  pattern could match as characters, and the groups of a match when they are asked for.
  The regex-redux benchmark (50 MB of DNA) runs in 1.1 s instead of 12.6 s.
- **`std/big` works in limbs of 64 bits**, with 128-bit intermediates, and divides in
  place: long division shifts only the limbs its quotient estimates need, instead of
  copying both operands shifted, and the dividend's memory becomes the remainder. The
  pidigits benchmark (10,000 digits) runs in 1.2 s instead of 3.6 s.
- Scalar named constants (integers, floats, `bool`) are compiled to their values instead
  of loads from static storage, so the C compiler folds them: a constant in a hot loop no
  longer costs a memory access.
- `index_of` on a slice of a one-byte type (bytes, `bool`, small enums) compares 32
  elements at a time: about 3× faster on long slices.
- `str.find` with a one-byte needle compares 32 bytes at a time.
- `HashMap.entry` inlines its lookup, and `io.read_to_list` reads straight into the spare
  room of the list.

### Documentation

- The guide's prose describes the revised syntax: `;` and `,` instead of line rules,
  `or` and `and` instead of the fallback `else` and `?.`, `x?` on optionals, enums, and
  `@target`.

### Fixed

- The tree-sitter grammar parses a binding condition that follows a plain one in a
  chain (`if p := e and n > 0 and q := f { … }`), which it reported as an error, and
  always gives `else if` the same tree. Its generated parser is half the size (11 MB,
  3,941 states, from 23 MB) and parses about a fifth faster.
- `gamma fmt` no longer indents a match or case arm that follows an arm whose body is a
  block (with no comma after it) as if it continued that arm, nor a line starting with
  `.name` after a comment at the start of a block. A line that starts with an infix
  operator (`+ b`, `and c`, `is not d`) is indented as a continuation of the line before,
  as one ending in an operator is. After an element that ends at its `}`, a `-`, `?`,
  `^`, `&` or `~` begins the next element and stays next to its operand (`?u8(x)`).
- Parallel builds sharing the cache on Windows could fail to link with "Permission
  denied": a build put its copy of a cached object over the one another build was
  linking. A cached file named after its contents is now kept when it is there already.
- The address of a local whose type comes from a literal (`a := 5`) now converts to an
  optional pointer or a result of one (`p: ?^i32 = &a`, `r = q` for a `?^u8` `r`), giving
  the literal the pointee's type, instead of failing to unify.
- A local constant of a generic function (`T :: "{} = {}\n"`, `N :: square(4)`) is
  evaluated at compile time, as in any other function, when it does not depend on the
  function's parameters: it may be a `print` template or an array length there.
- A format spec on an argument of a generic function whose type is not generic
  (`print("{:x} {}", 1.5, x)`) was reported again for each instance of the function.
- A `print` template that is not a compile-time string is reported once, with the reason
  (`t` is a variable), not twice.
- A compiler built in a checkout (`target/bootstrap/gamma`) finds the checkout's library,
  runtime and documents without `GAMMA_STD` and `GAMMA_RUNTIME`.

## 0.5.0 - 2026-12-04

This release completes the standard library's domains: a newcomer can write a first real
program for text, data formats, numbers, collections, the system, command-line tools,
networks and the web, concurrency and images with no package, using the new `std/csv`,
`std/toml`, `std/regex`, `std/big`, `std/glob`, `std/compress`, `std/image`, `std/stats`,
`std/url`, `std/http` and `std/term`. Running out of memory becomes an effect operation
instead of an error value, which removes `AllocError` from every signature that
allocates. The language gains union inclusion, structs that embed a slice, functions in a
type's namespace and default results for effect operations, and drops built-in complex
numbers and the `x: T : e` constant form. `gamma spec` and `gamma primer` brief
programmers and coding agents from the command line. Many of the breaking changes come
with a fix that `gamma fix` applies; the repository's own code was migrated with them.

### Breaking

- **Running out of memory is `Alloc.exhausted`, not an error value.** `Alloc` gains the
  operation `exhausted: esc(size, align: usize) -> never`, performed when an allocator
  cannot provide a block. `new`, `make`, `make_fill`, `make_aligned`, `dupe`, `collect`,
  `#soa` `T.make(n)` and the growing functions of `List` and the standard containers
  (`push`, `extend`, `put`, `reserve`, `write`, …) return plain values and perform `Alloc`;
  `AllocError` is gone, and with it the `Memory`/`Alloc` variants of the standard error
  unions (`fs.ReadError`, `io.ReadError` and `process.RunError` become `IoError`; the
  single-variant wrapper `csv.Error` is now the former `csv.ParseError`). The `Alloc`
  handler decides once: an `Allocator` in a `with` changes where memory comes from and
  passes running out on to the handler outside; `trapping(a)` traps, and is the default of
  `main` and what code with no `Alloc` outside installs (exported functions, threads, a
  function with no effects that grows a structure it owns); a handler literal recovers with
  `break`, unwinding through every `defer` and `errdefer`; `out_of_memory(f)` runs `f`
  under such a handler and says whether it ran out. A deferred statement may allocate,
  under a handler that traps. A test that runs out of memory fails. The checker offers
  fixes for the now-redundant `try`, `!`, `else` and `ok(…)`, and says when a `with` of an
  `Allocator` needs `Alloc` outside it. The repository is migrated (spec §8.8, §15.2,
  §21.2, §21.5, §22.5).
- **`with` names what a multi-effect value installs.** `with Out + Err: &lines { … }`
  installs the handlers of exactly the listed effects from a value whose type has handler
  declarations. The list is required when the type handles two or more effects, so a new
  `handler E for T` can no longer change distant `with` sites unseen, and it may name fewer
  to install only some of them (`with Out: &lines`). The error offers the list as a fix. The
  prelude names `SystemIo :: In + Clock + Rand + Fs + Net + Proc`, the effects of
  `system_io()`: `with trapping(heap_allocator()), SystemIo: system_io(), Out + Err: system_output()`.
  The repository is migrated (spec §12.7, Appendix A).
- **A constant is `x :: e`; `x: T : e` is gone.** A constant's type is its value's, so a
  constant of another type converts its value: `MASK :: u32(0xFF)`, `TABLE ::
  [4]i32(1, 2, 3, 4)`. The conversion accepts any expression that evaluates to an untyped
  constant, so `LIMIT :: u64(1 << 40)` keeps exact arithmetic. The old form is a parse
  error with a fix, and the repository is migrated (spec §4.1, §6.2, §6.3, Appendix A).
  `gamma doc` shows a long table as `TABLE :: [25]u32(...)`.
- **`resume k, v` and `k.cancel()`.** `resume k` resumes a continuation with `()` and
  `resume k, v` with a value; `k` is any postfix expression, so `resume self.next()` resumes
  the continuation a call returns, which `resume k(v)` could not express; `resume k(v)`
  now resumes the result of `k(v)`, so write `resume k, v`. Cancelling, which returns to
  the clause, is the method `k.cancel()`, and `cancel` is no longer a keyword.
  The repository is migrated (spec §14.3, §14.5, §2.4, Appendix A).
- **Integer narrowing says what happens to a value that does not fit.** Between integer
  types `x.to(T)` gives the same value and traps if it does not fit (an unspecified value in
  Fast builds), and `x.wrap(T)` keeps the low bits, as `x.trunc(T)` did. The methods mirror
  the overflow flavors: `to` is checked like `+`, `wrap` is `%`, `sat` is `|`, `checked` is
  `?`. `trunc`, `round`, `floor` and `ceil` now convert floats only; on an integer they are an
  error, and `gamma fix` rewrites an integer `trunc` to `wrap`. Vectors with integer lanes
  have `wrap(I)` in place of `trunc(I)` (spec §6.6, §18.2, §21.3). The compiler and the
  standard library use `to` wherever a value was known to fit, and `wrap` for bit and byte
  manipulation; the checks found a narrowing of a frame size in the interpreter that wrapped
  silently.
- **Complex numbers are a library type.** Imaginary literals (`2j`, `1.5j32`), untyped
  complex constants and the operators on `Complex(T)` are removed, and `Complex` leaves
  the universe scope. `std/complex` declares `Complex(T)`, an ordinary generic struct with
  the same layout, whose arithmetic is methods: `add`, `sub`, `mul`, `div` (Smith's
  algorithm), `neg`, `scale`, `conj` and `abs`; `z * z + c` is now `z.mul(z).add(c)`.
  Operators never call library code, so a built-in complex type was a privilege no
  library type could have (spec §5.3, C.8).
- A character literal beyond ASCII at `u8` or `i8` is a compile error even when its value
  fits: `b is 'é'` compared a byte of UTF-8 text with U+00E9, which takes two bytes there,
  so it was always false. Wider types are unchanged; the byte value is written `0xe9`
  (spec §2.5.3).
- `?E!T` is a compile error: write `?(E!T)` for an optional result or `(?E)!T` for a
  result whose error is optional. It meant the latter, which is rarely what was meant;
  `gamma fix` adds the parentheses that keep that meaning (spec §5.13).
- **A bare postfix `x?` is an error.** It trapped on `null`, and it reads as Rust's
  propagation, which is `try x`; `gamma fix` rewrites it to `x!`, which now unwraps
  optionals as well as results (spec §10.3).
- **The modules `std/fiber/waiters` and `std/thread/wait_group` are gone**: with types
  as namespaces, `std/fiber` and `std/thread` declare `Waiters` and `WaitGroup` themselves.
  Use `fiber.Waiters` and `thread.WaitGroup`; `fiber.wake(w)` is now `w.wake()` (or
  `fiber.Waiters.wake(w)`).
- **`gamma.toml` and `gamma.lock` must be valid TOML 1.0**: the old reader accepted some
  things TOML forbids, such as a trailing comma in an inline table, which are now syntax
  errors (see Tooling).

### Language

- **`x!` unwraps optionals too, and `x?.f` chains.** `x!` gives the value of a `?T` or an
  `E!T` and traps on `null` or an error. `x?.name`, `x?.0` and `x?.m(…)` are `null` when
  `x` is, without evaluating the rest of the chain, and otherwise go on with the present
  value; a chain through functions returning optionals stays one level deep, and one ending
  in `()` is a statement. The repository is migrated (spec §10.3, §7.3, Appendix A, B.2).
- **Types are namespaces for functions.** `T.f :: fn(…)` declares a function named `T.f` in
  the module that declares the struct or union `T`; it is called `T.f(…)` (or `m.T.f(…)`)
  and, if it takes a `T` first, it is a method of `T`. It does not take the module's name
  `f`, so two types of one module can each have a `deinit` (spec §3.4, §7.10, Appendix A).
- **A struct can embed a slice.** The first field may be `using items: []T` (or `[]const T`),
  and the struct is then used as its elements: `c[i]`, `c[a..b]`, `for x in c`, `x in c`,
  `c.len` and the slice's builtin methods are those of `c.items`, and `c` coerces to the
  slice, so it passes for a slice argument. The struct's own fields and methods come first.
  The core `List(T)` embeds its `items` this way, so `l[i]`, `l.len` and `for x in l` work
  on a list (spec §5.10.3, §6.4, §7.7, §7.10). A new lint, `needless-embedded-field`,
  reports `l.items[i]` and the like, and `gamma lint --fix` removes the `.items`; the
  compiler, the standard library and the examples are migrated.
- **A union can include the variants of another.** `LoadError :: union { ..ReadError,
  ..ParseError, Missing }` declares the variants of both unions as its own, numbered after
  the variants before them, and an included error lifts into it variant by variant: in
  `try`, in `return !e` and wherever an `E!T` converts to an `F!T`. Names must not repeat
  across the included unions, a union cannot include itself, and a union that both
  includes `E` and carries it is ambiguous to lift into (spec §5.11, §10.6, Appendix A).
- Integer types have no members: `i64.MAX`, `u8.min` and the like are compile errors that
  name the limit, `@max_value(i64)` or `@min_value(u8)` (spec §5.2), and `gamma fix`
  rewrites them. Before, the error said the type was not a union. The limits written as
  members of the type join the other languages' notations the diagnostics recognize
  (§23.4).
- The specification states that `Env.args()` starts with the program's name, so the first
  argument is `Env.args()[1]` (spec §21.7). This is what implementations did; it was
  unstated.
- **Default results for effect operations.** A `fn` operation may declare a constant
  result, `size: fn() -> ?Size = null`, and a handler may then leave out its clause:
  performing the operation gives the constant (spec §12.1, §12.4). The default follows the
  rules of parameter defaults and is checked where the effect is declared, whether or not
  a handler uses it; `esc` and `ctl` operations cannot have one.
- **Standard streams say whether they are terminals.** `Out`, `Err` and `In` have a
  `terminal()` operation giving a `TermSize` (columns and rows) for an interactive terminal
  and `null` for a file, a pipe or captured output (spec §12.9, §21.7). It has a default
  result, so handlers that capture or redirect output need no change and are never taken
  for terminals. On Windows, the first query of a console turns on its processing of escape
  sequences.

### Standard library

- **A new admission standard** (spec §22). The library now aims to let a newcomer build a
  first real program in each of nine domains with no package: text, data formats,
  numbers, collections and memory, the system, command-line tools, network and web,
  concurrency, and images. The list of domains is closed; each domain names a few
  *starter programs* that fix its depth and a *ceiling* beyond which packages take over.
  Modules may enter on the *foundation route* (the previous reasons: common need, hard to
  get right, shared vocabulary, the platform boundary) or, while a domain's starter
  programs cannot all be written yet, on the new *starter route*. A domain is complete
  once every starter program has a reference implementation among the examples (listed
  in `examples/README.md`); after that only the foundation route admits more. HTTP/1.1,
  DEFLATE/zlib/gzip, CSV, TOML and PNG are now within the library's scope; TLS and other
  cryptography, databases and user interfaces stay outside.
- **`std/csv`**: RFC 4180 records. A reader yields one record at a time (CRLF or LF, a
  byte order mark, empty lines skipped, errors with line and column) and keeps a header
  record for the whole read; a writer quotes fields that need it, field by field or a
  record at a time, and formats numbers into fields.
- **`std/regex`**: regular expressions in RE2's syntax (classes, POSIX classes, anchors,
  word boundaries, named groups, greedy and lazy counted repetition, the flags `i`, `m`
  and `s`), matched in linear time by a Pike VM with leftmost-first semantics on UTF-8
  text. `find`, `captures`, `matches` (an iterator) and `replace_all` with `$1` and
  `${name}`; syntax errors give their offset. A compiled regex holds all its matching
  memory, so matching never allocates.
- **`std/toml`**: TOML 1.0 into a value tree (all value kinds, the four kinds of
  date-time, tables, arrays of tables, dotted keys, inline tables) and a writer whose
  output parses back to the same tree. Invalid documents are rejected with a byte offset
  and a reason (`position` gives line and column); it passes the 1.0 cases of the
  toml-test suite. `get` takes dotted keys, and `get_int`, `get_string`, … give `null`
  for a missing or mistyped setting, so defaults follow with `else`.
- **`std/big`**: arbitrary-precision integers. An `Int` owns its limbs and its operations
  work in place (`x.mul(y)`, `x.add_i64(1)`), so loops reuse memory: add, sub, mul
  (Karatsuba above 40 limbs), div/rem truncating as `/` and `%` do, `pow`, `pow_mod`,
  `gcd`, `sqrt`, shifts that round as `>>` does, comparisons, conversion to and from the
  built-in integers and to the nearest `f64`, and text in bases 2 to 36.
- **`std/glob`**: shell wildcards (`*`, `?`, sets, `{a,b}` alternatives, `**`, escapes)
  with the shells' rule for hidden names. `matches(pattern, path)` compares, and
  `glob(pattern)` yields the files that match in a fixed sorted order, reading only the
  directories the pattern can reach and never looping through symbolic links.
- **`std/compress`**: DEFLATE (RFC 1951) with its zlib (RFC 1950) and gzip (RFC 1952)
  wrappers. Decompression reads every valid stream, checks the wrappers' checksums,
  joins gzip members, reports malformed data with its offset and takes a limit on the
  output's size; compression has zlib's levels 0 to 9, with lazy matching and a choice of
  stored, fixed or dynamic Huffman codes for each block. Data is held in memory.
- **`std/image`**: an RGBA pixel buffer with clipped, blended drawing of lines and
  outlined or filled rectangles and circles, grayscale conversion and area-averaging
  scaling; PNG reading (every color type and bit depth, palettes, transparency, Adam7
  interlacing) and writing (filtered rows, RGB or RGBA), and the Netpbm formats (`P1`–`P6`
  read, PPM and PGM written, raw or plain). `read` recognizes the format; `write` takes
  the one a file name's extension names.
- **`std/hash/adler32`**: the Adler-32 checksum of zlib, in one call or streaming.
- **`std/stats`**: one-pass summaries (count, mean, sample and population variance,
  standard deviation and error, extremes) that merge, compensated sums, quantiles and
  the median of sorted data, histograms, Pearson correlation, least-squares lines, the
  normal CDF and quantile function, and normal-approximation confidence intervals.
- **`std/url`**: RFC 3986 parsing of URLs and relative references into components,
  percent-decoding (also of form data) and encoding, query pairs, recomposition, and
  reference resolution (section 5.2).
- **`std/http`**: an HTTP/1.1 client (`get`, `request`, and `send_request` with
  `read_reply` for connections you manage) and a server that answers each request with a
  handler function (`serve`, `handle_connection`). Bodies by length or chunked, `HEAD`,
  `Expect: 100-continue`, interim replies, size limits, and answers of its own to
  malformed requests (400, 413, 431, 501, 505). No TLS, one request per connection.
- **`std/cli`: subcommands.** A `Command` table names a program's subcommands;
  `find_command` looks one up by name and `commands_help` appends the list of commands,
  aligned, after the text of `help`.
- **`std/term`**: ANSI text styles (the sixteen palette colors, 256-color and 24-bit
  colors, bold, dim, italic, underline, inverse, strike) through a `Painter`, and cursor
  and screen control. `term.painter()` and `term.error_painter()` color standard output or
  standard error only when it is a terminal, unless the environment says otherwise
  (`NO_COLOR`, `TERM=dumb`, `FORCE_COLOR`).
- New examples, each the reference implementation of a starter program:
  `csv_to_json.gm`, `colstats.gm` and `todo_api.gm` (a JSON API server); `search.gm`
  (a grep with highlighted matches); `tidy.gm` (a checker configured by a TOML file);
  `factorial.gm` (exact factorials); `sizes.gm` (the total size of the files
  matching glob patterns); `logscan.gm` (plain or gzip-compressed logs);
  `montecarlo.gm` (π with a confidence interval); `routes.gm` (shortest paths);
  `scheduler.gm` (a priority-queue simulation); `readings.gm` (range queries over
  timestamped readings); `checks.gm` (runs commands, captures their output and
  status); `tally.gm` (a timestamped log of events and durations); `csvtool.gm`
  (subcommands with generated help); `loan.gm` (interactive questions with validated
  answers); `whereis.gm` (an HTTP client that decodes JSON); `chat.gm` (a TCP chat
  server with a thread per client); `fractal.gm`, `plot.gm` and `imgconvert.gm` (images).

### Tooling

- Assigning to a parameter or to a name bound by a pattern (`if x := o`, a `match` arm, a
  `for` variable) explains that the name is an immutable copy and suggests `v := x`, instead
  of suggesting `:=`, which the binding condition already used (spec §8.2, §9.2).
- Two new lint rules with fixes: `needless-index-conversion` reports `a[usize(i)]` where `i`
  has an unsigned type already, which an index may have (spec §7.9), and
  `needless-unit-return` reports `return ()`, which `return` alone means. The compiler,
  the standard library and the examples are migrated (about 1,100 conversions and 400
  `return ()`).
- New lint rule `needless-qualified-member`, with a fix: a variant written with its type
  in an inline `in` tuple, `x in (T.A, T.B)`, where `x` has the type `T` already and
  `x in (.A, .B)` means the same (spec §7.7). The compiler is migrated (222 members).
- **`gamma spec`** prints the specification from the command line: `gamma spec` lists its
  chapters and sections, `gamma spec 12.3` (also `§12.3`, `C.5`, `A`) prints a section,
  `gamma spec --toc 12` lists the sections inside one, and `gamma spec --search TEXT`
  finds the lines about a subject, best first: every word, in any order, as the start of
  a longer word or as a common synonym (`minimum` finds `smallest`), or else the closest
  lines; a query with symbols is matched exactly. Diagnostics cite rules by
  section, so a citation is one command away from the rule.
- **`gamma primer`** prints a terse briefing (about 4,000 tokens) for a programmer, or a
  coding agent, starting on Gamma code: the rules that differ from other languages, the
  everyday idioms and library calls, and the commands, leaving rarer topics to
  `gamma spec --search` and `gamma doc`. Its examples are compiled and run by the test
  suite.
- `gamma new` and `gamma init` also write an `AGENTS.md` that points coding agents at
  `gamma primer`, `gamma spec` and the commands that check their work.
- Release archives include the specification and the primer in `lib/gamma/doc/`.
- `gamma.toml` and `gamma.lock` are read with `std/toml` instead of the compiler's own
  partial TOML reader. They accept all of TOML 1.0 (floats, dates and the rest, which a
  manifest ignores) and reject what it forbids, such as a trailing comma in an inline
  table, which the old reader allowed. Syntax errors are worded as `std/toml` words them
  (`expected a value`, `the table is already defined`) and keep their line and column.

### Speed

- `str.find`, and with it `contains`, `count`, `split`, `replace` and the rest of
  `std/str` that searches, tests sixteen starting positions at once with `#simd` vectors
  (the first and last byte of the needle), comparing in full only where both match: about
  3× faster in Fast builds and 7× in Debug builds on a long haystack. The `std/json`
  parser and writer take sixteen bytes of a string at a time while none needs escaping or
  a UTF-8 check: parsing about 2× faster in Fast builds.
- Vectors in Debug builds: `V(fill: x)` is one broadcast rather than a store per lane, and
  a mask's `all()`, `any()` and `count()` read the mask as whole words rather than lane by
  lane. A per-lane store was a library call in Debug builds wherever the C library checks
  object sizes (`_FORTIFY_SOURCE`).

### Documentation

- Every example in the doc comments of the standard library is now a complete program or
  test that the test suite compiles and runs, and so is each example `gamma doc` prints.
  Doc comments must fence code blocks and name their language.
- The examples of `std/fiber` and `std/thread`, and guide chapter 12, passed the task's
  type to `spawn` positionally, which is an error: it is inferred (`spawn(worker, &a,
  stack)`). Spec §14 now names `std/fiber` and `std/fiber/channel` as the usual way to run
  tasks.

### Fixed

- `return` without a value in a function returning `E!()` or `?()` returns a success, as
  the specification says (§8.7); it was rejected with "`return` needs a value".
- An unknown intrinsic is reported as one, and an intrinsic that only the core and standard
  libraries may use says so, instead of "gamma cannot check intrinsic" (spec §20.1). The
  specification no longer calls itself version 1.0: it defines the language of the release
  it ships with.
- Builds running at the same time that compiled the same cached C unit could fail on
  Windows with `Permission denied`: one replaced the unit's source in the cache while the
  other's C compiler was reading it. Each build now compiles a private copy and moves it
  into the cache afterwards.

## 0.4.0 - 2026-11-22

This release gives both back ends one lowered form (LIR) that the interpreter compiles
from and the C back end translates, which removes the bounds and slicing checks a
comparison proves and lets generated code build large values where they go. Optimized
builds use Clang and ThinLTO when they are installed, `gamma` builds for ARM64 Windows,
and CI runs the undefined behavior sanitizer. The language gains lane-wise vector
conversions and states that memory has no declared type. There are no breaking changes.

### Language

- **Memory has no declared type** (spec §18.4): an aligned access through a `^T` that
  covers `@size_of(T)` bytes of one live object reads or writes those bytes as a `T`,
  whatever they were written as, so pointers to different types may alias. This replaces
  the undefined "compatible type" of §18.4 case 2, which is now only misaligned accesses
  and accesses that run past an object. Implementations already behaved this way.
- **More lane-wise vector methods** (§5.6.2): `v.sqrt()`, and `v.trunc(I)`, `.round(I)`,
  `.floor(I)`, `.ceil(I)` and `.sat(I)`, which convert each lane to the integer lane type
  `I` with the checks of the scalar conversions. `v.shuffle(w, i0, …)` picks lanes from two
  vectors: index `N + k` is `w[k]`.

### Tooling

- **ARM64 Windows.** `gamma` builds for `aarch64-w64-mingw32` (fibers switch the stack
  bounds Windows keeps for each thread, as on x86-64 Windows), and CI cross-builds it with
  Zig's Clang (`tools/zig-cc-windows-arm64.sh`) and runs the conformance tests and examples
  on an ARM64 Windows runner.
- **Optimized builds use Clang when it is installed.** Without `CC`, Checked and Fast
  builds now compile with `clang` if it is on `PATH`, except on Windows; Debug builds keep
  `cc`. The compiler built this way is 19% smaller and checks programs 15% faster. Set
  `CC` to choose the compiler yourself.
- **Very large optimized programs are optimized across their units.** A Checked or Fast
  build that is split into units (the compiler itself) is compiled for ThinLTO and linked
  with lld when it uses Clang and `ld.lld` is installed, with lld's cache in the cache
  directory: the compiler runs 8% fewer instructions. Building it from nothing takes about
  10 s longer; after an edit, the link redoes only what changed.
- **`gamma lir`** prints a program's functions in LIR, the lowered form that the
  interpreter compiles from and that the C back end translates: instructions on
  numbered temporaries, with the order of evaluation, bounds checks, the tests of
  patterns, handlers and jumps between frames written out. The format is not stable.
- **`gamma test --backend=interp` checks the program once.** On Linux each test
  runs in a copy of `gamma` made by `fork`, in which the program is checked already,
  instead of in a new `gamma` that checked it again: the compiler's own 179 tests take 7 s
  instead of 112 s (4 s instead of 30 s with `-j 4`). Other systems keep starting `gamma`.
- **CI runs the undefined behavior sanitizer** over every conformance `run` test, with gcc
  and Clang, and over the runtime's own tests: the `ubsan` lane of the `lanes` suite
  (`GAMMA_TEST_LANE=ubsan`). `//! ubsan: skip <reason>` leaves out a test that does on
  purpose what C calls undefined.
- The repository's helper scripts are all in `tools/`: `scripts/bench-compare.sh`,
  `scripts/smoke-hello.sh` and `scripts/version.sh` moved there.

### Speed

- **Generated code.** Bounds checks that a comparison proves are removed (spec D.7): in
  `for i in 0..xs.len { xs[i] }`, `while i < a.len { a[i] … }` and after
  `if n > xs.len { return }`, indexing no longer checks; so are slicing checks
  (`xs[i..]` after `if i > xs.len { return }`, `xs[..n]` inside `if n <= xs.len`, `xs[..]`
  and constant slices of arrays), a third of those in the compiler. A struct, array,
  optional, result or union value that is returned or stored in a local is built where it
  goes instead of in a temporary that is then copied, also when deferred statements run
  before the function returns, and `x := if …`/`match`/`else` leaves its value in `x`
  directly; statements that use large temporaries get C blocks of their own, so the C
  compiler reuses their stack slots. Half of the copies in the compiler's C go, and its
  stack frames are 3–7% smaller. A `match` on a union dispatches without a range check.
  Optimized executables run the same or fewer instructions than with 0.3.0: `sha256sum`
  7%, `julia` 4%, a perform-heavy benchmark 6% and `safe_map_insert` 4% fewer.
- **Smaller generated C.** A generic function whose `template :: string` parameter is the
  template of its `@write`s (and is otherwise used only as a run-time string), such as
  `str.format`, `List(u8).write` or a logging wrapper, has one body for each set of value
  types, which reads the template from a static table when it runs, and a function that
  passes its template on (`log.info` to `log.log`) shares that body too; each call is still
  checked against its own template, with the same errors as before. Every hash map type
  shares one growth function, and Debug builds name the file of each call site through a
  static string. The compiler's own C is 13% smaller and it builds 8% faster from scratch.
- **The interpreter** compiles every function from LIR for its register machine, including
  `with`, jumps out of function literals and clauses, `defer`, continuations, 128-bit
  integers and values of any size, and loads and stores an element through a slice or
  many-pointer in one instruction: the benchmarks run 5–13% fewer instructions. `@hash` of
  an integer, 128-bit comparisons, shifts, division and conversions, and string literals no
  longer leave its fast path, and a Debug run no longer formats the call site of every
  allocation: inserts and lookups in a `HashMap` take about 20% fewer instructions, `new`
  and `destroy` 30% fewer, a number-theory program on `u128` 31% fewer.
- **The compiler checks large `match`es faster**: the exhaustiveness check finds the
  variants that no arm covers by index instead of comparing every pair.

### Documentation

- **`examples/rosetta.gm`**: classic small tasks in the style of Rosetta Code (FizzBuzz, a
  sieve, GCD and LCM, Ackermann, Towers of Hanoi, Levenshtein distance, Roman numerals,
  N-queens, Collatz, a Caesar cipher, binary search), each with a test.

### Fixed

- **The interpreter no longer hangs when one thread reads a child process's output while
  another writes its input**: reading, writing and waiting for a child run on a host thread
  when the program has several threads, as file and socket calls already did, and a thread
  waiting with a far deadline no longer delays noticing that such a call has finished.
- **A local constant that called the core library could fail to evaluate**, depending on
  the order in which the compiler checked function bodies: `b: bool : s.starts_with("ab")`
  in `main`, or a call of a standard library function that uses such a method, reported
  that core library calls cannot be evaluated at compile time. The core library's bodies
  now stay available while the program's own bodies are checked.
- **`< <= > >=` on booleans, enums, tuples, arrays and strings in a constant** (§7.5) were
  rejected as operators the compiler cannot evaluate; they now give the value the same
  comparison has at run time.
- **Deep recursion in a compile-time evaluation is a compile error**
  (`compile-time evaluation failed: stack overflow`), as §17.1 requires; it crashed the
  compiler with a stack overflow of its own. The evaluator now stops when it has used
  512 MiB of the compiler's stack.
- **An immutable local whose initializer passes a temporary array is evaluated at compile
  time** (§17.2): `total :: sum([_]i32(1, 2, 3))` ran at run time, so it could not size
  an array or appear in `@static_assert`. When an immutable local or a parameter is used
  where a compile-time value is needed, the error no longer suggests declaring it with
  `::`.
- **The language server's hover no longer shows `{error}`** for an expression whose type
  could not be found (such as a call of an unknown function); it shows nothing there.
- **`difftest` accepts `--option=value`**, as `gamma` does and `docs/contributing.md`
  shows (`--mode=checked`); it rejected every option written that way.
- **A tuple destructuring written in parentheses gets a clear error**: `(a, b) := t` was
  reported as a pattern that can fail; the error now says that a tuple is destructured
  without parentheses, `a, b := t` (§4.5).
- **Clang builds for AArch64 Linux link programs that multiply `i128`s with a check.**
  Clang calls `__muloti4` for them, which libgcc lacks; the runtime now provides it.

## 0.3.0 - 2026-11-21

This release makes builds, the compiler and the interpreter much faster (incremental
native builds, a compiler that checks itself in about half the time, an interpreter two to
four times faster, Windows test builds about eight times faster), runs tests in the
interpreter, and keeps the language server alive across its own crashes. The language
gains tuple spreads and thread-local foreign variables, and closes several holes where the
compiler accepted what the specification rejects.

### Breaking

- **The universe names `HashMap`, `hash_map` and `hash_map_with` are gone**, as 0.2.0
  announced: write `hm :: import "std/collections/hash_map"`, then `hm.HashMap(K, V)` and
  `hm.hash_map(K, V)`. The error for the old names says so and offers the import.
- **A function name or function literal written as a format value, or as an argument a type
  parameter is inferred from, is an error** (§16.2, §21.6.1). A function converts to either
  kind of function type, and `print("{}", loc)` where a local `loc` was meant printed the
  address of a function `loc`. To print an address, give the function a pointer type first
  (`p: ^fn() = f`).
- **An integer literal given a float type must convert exactly**, as the specification
  says: `x: f32 = 16777217` and `h: f16 = 2049` were silently rounded and are now errors
  (write `16777217.0` for the nearest value). Exact integers above 2^53, such as
  `x: f64 = 1 << 60`, were rejected and are now accepted.
- **A local type alias named like a visible type is an error** (§4.6): `Point :: i32`
  inside a function with a top-level `Point`, a type parameter or a predeclared type name
  was accepted and hid the type.
- **`x in t` for a tuple `t` with elements of different types** converts the elements to
  their join, as `for` over a tuple does; a tuple without one is a compile error. Before,
  every element was compared at the type of the first (wrong results on big-endian
  targets).
- **Hash values differ** from 0.2.0 (`@hash` mixes a word per step; §16.8 allows it), so
  programs must not have stored them.

### Language

- **Spreads in tuple expressions.** A tuple expression takes `..e` like an argument list:
  `(1, ..t)`, `(..a)` for the elements of an array `a`, `(..p, z: 0)` to extend a named
  tuple, and `(..p, x: 5)` to replace one of its elements.
- **Thread-local foreign variables**: `#thread_local #global x: T` in a `foreign` block
  declares a C `_Thread_local` variable, one instance per thread (§19.3).
- **`@hash` is a constant expression** (§16.8): a hash computed at compile time is the one
  the program computes for the same value at run time, so a table built at compile time can
  be searched at run time. A value holding a pointer cannot be hashed at compile time.
- **Only a union is an error-lifting target** (§10.6): a struct error type gets no lifting
  and no variant shorthand, since its other fields would be made up (rationale in C.8). The
  error for `try` into a struct error type says how to convert.

### Standard library

- **`std/process`: running a program with a time limit.** `process.output_within(argv,
  limit, opts, input)` runs a program to completion like `output`, killing it (and its
  process group with `opts.group`) once the limit is up and setting `Output.timed_out`;
  `process.watch(child, limit)` returns a `Watchdog` that does the same for a child driven
  by hand until `disarm`.
- **`List` growth asks the allocator to `resize` in place first** (an arena grows its most
  recent block), and allocates and copies only if that fails.

### Tooling

- **`gamma test --backend=interp` and `gamma bench --backend=interp`** run tests and
  benchmarks in the interpreter, without a C compiler. Each test runs in a process of its
  own, so `--jobs`, `--timeout`, `--filter` and the report work as with the C back end; a
  test that reaches foreign code or assembly is compiled through C and run natively, in its
  place in the report. `--coverage` still needs C.
- **Incremental native builds.** A large program is split into one C translation unit per
  source file, and compiled units are kept in the cache (`$GAMMA_CACHE_DIR`, by default
  `~/.cache/gamma`), so a rebuild compiles only the units an edit changed: the compiler
  itself builds in about 40 s from an empty cache and 4 to 6 s after an edit in one file.
  Generated C names functions after their Gamma names (`gm_f_<name>_<hash>`), which makes
  profiles and C backtraces readable. `gamma build --emit-c` with `GAMMA_C_UNITS` above 1
  writes these units and the runtime, each a translation unit of its own.
- **The C sources of packages are compiled once**, and their objects kept in the cache
  (`native/`); an object is used again only while the file and every header it includes
  are unchanged.
- **The language server survives its own crashes.** `gamma lsp` runs the server in a child
  process; after an internal error it shows the error in the editor, fails the request that
  caused it, and restarts the server with the open documents as they were. It also reports
  a message header without a valid `Content-Length` as a parse error and goes on reading.
- **`gamma lint --target=<triple>` and `gamma fix --target=<triple>`** check the program for
  another machine, as `gamma check --target` does.
- **`gamma lint`**: `unused-declaration` reports unused local types, aliases and nested
  functions; `dangling-address` leaves alone an address that a later statement of the same
  block replaces; an invalid `gamma.toml` is reported outside `[lint]` itself, as
  `path:line: message`.
- **`gamma run` gives the program its source path as its name** (`argv[0]`), as the
  interpreter does.
- **A cache directory that `gamma` creates is private to the user** (mode 0700), since builds
  link the objects and run the executables it holds.
- **`node_modules` directories are skipped** when a package's modules are listed.
- **One wording for operating-system errors** in every command; errors it does not name get
  the system's own message (on Windows its native text).

### Speed

- **The compiler** checks its own sources in about half the instructions of 0.2.0
  (`gamma check compiler`: 1.2 s to about 0.65 s), and `gamma fmt --check`, `gamma lint`
  (about 30% faster) and the C back end (about a quarter faster) gain alike: smaller tokens
  and syntax-tree nodes, a parser that skips the precedence levels no operator needs, a
  formatter that remembers token adjacency per file, constant comparisons made in place,
  and fewer passes over the same files. Long chains of complex-number operations check in
  linear time.
- **Builds.** Debug builds compile the generated C at `-Og` (with gcc, plus the passes that
  keep the code within about a quarter of `-O1`'s speed), about 30% less C compiler time.
  Generated code includes only the few standard headers the runtime's declarations need
  on every system: on Windows each C unit parsed `<windows.h>` and Winsock, and the
  conformance and example suites now run in under 3 minutes instead of 22.
  `bootstrap/build.sh` takes under a minute on four cores (about two and a half before):
  the seed is the units a build of the compiler compiles, and unchanged units are not
  compiled again.
- **Generated code.** Large values are copied less (built straight in their destination,
  used in place inside temporaries), `List.push` and `List.extend` are inlined, small
  functions skip their own stack check where their caller's covers them, formatting a
  string or a 64-bit integer allocates nothing, and code is compiled with
  `-fno-stack-protector` (`CFLAGS=-fstack-protector-strong` restores the canaries). The
  structural hash (`@hash`) mixes a 64-bit word per step: a short string key hashes in
  about a tenth of the instructions.
- **The interpreter** (`gamma run --backend=interp`, `gamma repl`, the web playground)
  runs programs two to four times faster: compact instructions specialized for their
  operand types, calls (handler clauses and function values included) made inside the
  dispatch loop instead of on the host stack, no frame object for functions that need
  none, and most of the language compiled to the register machine.

### Documentation

- **Gamma for Zig programmers** (`docs/guide/for-zig-programmers.md`): allocation and I/O as
  effects instead of parameters, error unions as types, compile time without type
  functions. Its examples are checked like the other guides'.
- The idioms handbook is folded into the guide: its patterns are now in the chapters they
  belong to.

### Fixed

- **A function in a constant table is the same pointer as at run time.** A function that
  performs no effects, stored in a constant at a function pointer type that performs some,
  compared unequal (`is`) to the same function converted at run time in native builds.
- **A computed array length whose `<<` loses bits** (`[N << 63]u8` with `N` = 4) made the
  compiler trap; it is now the error "the array length … overflows".
- **A literal default of an `f16` field** is rounded to half precision at compile time, as
  other `f16` constants are.
- The interpreter's message for a union value with an invalid tag printed an unsigned tag
  as a signed number.
- `gamma fetch` reported an archive with too many entries as unpacking "to more than 4
  GiB", a limit it does not have.
- **`--backend=cranelift` is no longer listed** as a value `--backend` expects, and
  `gamma repl` rejects it as the other commands do.

## 0.2.0 - 2026-10-30

`gamma` is now written in Gamma: the compiler in `compiler/` builds itself, from a C seed
with nothing but a C compiler, and replaces the Rust implementation of 0.1.0. It has two
back ends, C (the default) and an interpreter. This release also brings complex numbers,
math vectors and structure-of-arrays types, `pub(package)`, local types, numbered format
placeholders, many standard library additions, new lints, and much faster builds,
interpreter and playground.

### Breaking

- **`gamma` is the compiler written in Gamma** (`compiler/`). Commands, options and
  messages are those of 0.1.0's `gamma`. The Rust implementation has been removed from
  the repository; its last state is the tag `rust-reference-final`. To build from source,
  run `bootstrap/build.sh` (see below) instead of `cargo build`.
- **`gamma run` compiles through C by default** (it used to interpret). Use
  `gamma run --backend=interp` to interpret: it needs no C compiler, but it cannot call
  foreign C code or run inline assembly, which the 0.1.0 interpreter did through libffi.
  `gamma test` and `gamma bench` always compile through C and `gamma repl` runs on the
  interpreter, so a C compiler is needed for `build`, `run`, `test` and `bench`.
- **The Cranelift back end is gone.** `--backend=cranelift` is rejected; use C. The
  chapter on it in the guide now describes the two remaining back ends.
- **`SpawnOptions.env` changes the environment instead of replacing it.** Its entries
  apply in order to the environment the child inherits: `NAME=value` sets a variable, a
  bare `NAME` removes it. Set `clear_env: true` to start from an empty environment (what
  `env` did before). `env` is now a plain `[]const string`, empty by default.
- **Storing the address of a local where it certainly outlives the local is a compile
  error**, as returning it already was (§15.1): assigning `&x` (or a slice of a local
  array), by itself or inside another value, to a local of an enclosing scope, a captured
  local or a `#global`, and returning it inside a value. This catches keeping `&x` from
  `for x in xs` or from a pattern binding, which are copies. The cases that only may
  dangle (through a pointer, or passed to a call that may keep it) are the
  `dangling-address` lint.
- A private function of a type's module is no longer callable as a method of the type
  from other modules, as §7.10 always said (`x.helper()` where `helper` is private was
  accepted).
- `needs`, `handler` and `foreign` are contextual keywords (§2.4): ordinary names except
  after a signature (`needs`), before an effect (`handler Eff {`, a top-level handler
  declaration) and before a library name (`foreign "c" {`). A newline after `needs` now
  ends the line like after any name, so put the effect set on the same line.
- The old effect syntax `\` is no longer recognized: `\` is an unexpected character. Write
  `needs`.
- The install scripts no longer read `GAMMA_ARCHIVE`; use `GAMMA_DOWNLOAD` and
  `GAMMA_VERSION`.

### Building and testing Gamma

- **Building from source needs only a C compiler.** `bootstrap/seed/` holds the C that
  the compiler generates for itself, and `bootstrap/build.sh` compiles it and then builds
  the current compiler with it, writing `target/bootstrap/gamma`, on Linux and macOS
  (x86-64 and AArch64). CI checks that the seed is exactly what its sources (named in
  `bootstrap/seed/SOURCE`) compile to and that the build from it is a fixed point.
  `tools/refresh-seed.sh` regenerates it and `bootstrap/verify.sh` checks it
  (`bootstrap/README.md`, `docs/self-hosting.md`).
- **The test suites are a Gamma program,** `tests/harness/`: `tools/test.sh [-j N] [-v]
  [--list] [--filter TEXT] [PREFIX...]` builds `gamma` and the harness and runs the tests
  whose names (`suite/test`) start with a prefix. A program that outlives
  `GAMMA_TEST_TIMEOUT` is killed with everything it started. The conformance test format
  is documented in `tests/harness/conformance/conformance.gm`.
- `tools/difftest` (differential testing of the interpreter against the C back end) is a
  Gamma program; it generates the same program for a seed as before.
- The libFuzzer targets are Gamma programs in `fuzz/` (new inputs go to `fuzz/found/`),
  built without cargo; the cargo-fuzz targets are gone.
- The website is built by a generator written in Gamma (`web/gen/`), and the playground
  runs the interpreter built for WASI (`web/play/`). The Pages workflow builds both from
  the seed.
- **Releases** are `gamma-<platform>.tar.gz` (`.zip` on Windows) for linux-x86_64,
  linux-aarch64, macos-x86_64, macos-aarch64 and windows-x86_64, laid out as
  `bin/gamma` and `lib/gamma/{std,core,runtime}`; the runtime directory includes the gdb
  and lldb printers for `-g` builds. `tools/install.sh` and `tools/install.ps1` install it.

### Language

- **Complex numbers**: `Complex(T)` for a float type `T`, a core struct `{ re, im }` with the
  layout of C's `_Complex`, and the operators `+ - * /`, unary `-`, and scaling by a scalar;
  methods `conj()` and `abs()`. Division is Smith's algorithm (§5.3, §7.4.7).
  Imaginary literals write complex constants: `3 + 4j` is one untyped complex constant,
  computed exactly and typed by inference (falling back to `Complex(f64)`); `2.5j32` fixes
  the part type. A real constant is a complex number where one is expected and beside one
  (`z: C64 = 1`, `z + 1`, `1 / z`, `z is 0`) (§2.5.2, §6.1, §6.2).
- **Math vectors**: `#vec [N]T`, with `N` from 2 to 4 and an integer or float `T`, an array
  layout that is C-compatible, element-wise operators, scalar `*` and `/`, and the methods
  `dot`, `cross`, `norm`, `min`, `max` and `abs` (§5.6.3, §7.4.7).
- **Structure-of-arrays**: `#soa [N]S` and `#soa []S` store a struct type `S` by field, one
  array per field. `a[i]` gathers or stores a whole element, `a[i].f` is a field of one
  element (a place), `a.f` a whole column; slicing, `&a` to a slice, `for`, `is` and `@hash`
  work as for arrays and slices; `T.make(n)` and `s.free()` allocate and release a `#soa`
  slice in one block (§5.6.4). `a.copy_from(src)` copies a `#soa` column by column (the
  lengths must be equal; the two may overlap). In generic code, `#soa []T` and `#soa [N]T`
  of a type parameter support whole elements, `len`, slicing, `for`, `copy_from`, `make`
  and `free`, and each instantiation checks that its argument is a struct `#soa` can
  store. A local alias may name an attributed type: `Cols :: #soa []T`, then
  `Cols.make(n)`.
- **`pub(package)`** makes a declaration or a struct field visible to every module of its
  package, and to nothing outside it (§3.3): for what a package's modules share with each
  other but not with its users. A declaration may not mention a type less visible than
  itself. `gamma doc` shows only `pub` names.
- **`?x`** in a pattern binds an optional or a result as it is, absent or failed value
  included, where a bare name would match only a present or success value (§9.3):
  `.Break(?label, ?value)` matches every `.Break` and binds both optionals. It is
  irrefutable; against any other type it is an error. The "not exhaustive" error and the
  `present-only-binding` lint suggest it.
- `struct` and `union` types may be declared inside a function body (§3.5): they are
  visible to the rest of the block, are not generic, have no methods, and may not depend on
  the function's type or value parameters.
- Format templates may number their placeholders (§21.6.1): `print("{1}: {0} ({0:x})", n,
  name)` writes a value several times or out of order; each value is still evaluated once.
  The format spec kind `q` writes a `string` or byte slice quoted with escapes, as inside
  an aggregate: `print("{:q}", "a\tb")` writes `"a\tb"`.
- An array `[N]T` or a vector spreads into its `N` elements like an unnamed tuple:
  `f(..xs)`, `(u8, u8, u8)(..xs)`, `print("{} {}", ..pair)` (§11.4). An enum-indexed array,
  or one whose length is a compile-time parameter, cannot be spread.
- An array is a slice of all of it wherever a `[]const T` is expected, not only as a call
  argument (§6.4): `xs: []const i64 = [_]i64(1, 2)`, `Options(flags: [_]string("-g"))`.
  Any temporary array can be sliced (`[_]i64(1, 2, 3)[1..]`), giving a read-only slice.
  The temporary lives until the end of the block of its statement (§15.1), and returning a
  slice of it, or storing one where it outlives that block, is an error.
- Branches join more often (§7.12, §10.4):
  - without an expected type, a value `if` or `match` takes the first branch type to which
    every other branch coerces: `if c { str.format(…)! } else { "none" }` is a `string`,
    and `if c { u8(1) } else { u32(2) }` a `u32`;
  - an `else` fallback joins with the left side's value as `if` branches do:
    `str.format("{}", n) else "none"` and `x: string = lookup(k) else ""` (with `lookup`
    giving `?[]u8`) are `string`s;
  - arrays of one element type and different lengths join as a slice of it, in the
    branches of `if` and `match` and in `for x in (a, b)`, whose elements may now be of any
    types with a join (`for s in (bytes, "lit")`).
- `in` compares at a joined type (§7.7, §7.12): with `p: []u8`, `p in ("get", "put")` and
  `p in names` (`names: []string`) are accepted. An optional or result on the left of an
  inline tuple compares as `is` does (`s.get(i) in (' ', '\t')` for `s.get(i): ?u8`), and a
  member of an inline tuple may be a pattern form, as on the right of `is`:
  `k in (.Fn(_), .Handler(_), .Type)`.
- A coercion that only adds `const` also applies inside optionals and results (§6.4):
  `?[]u8` → `?string`, `E!^T` → `E!^const T`.
- `&e` where a pointer `^T` is expected checks `e` with `T` expected, so a variant or tuple
  takes its type from it: `area(&.Circle(2.0))` (§7.2).
- `Float(T)` now implies `Neg(T)`, so unary minus works in generic code over floats.
- The default `Out` handler hands what it buffered to the system before the program waits
  on anything: a lock, condition variable or channel, a thread, a socket, a child process
  or a file read, as it already did before reading standard input and sleeping (§12.9).
  A program that answers requests over its standard streams needs no flush.
- **`#export` on `wasm32-wasi` exports the function from the module** (§19.4), so that
  the host can call it before `main` has run, after it or instead of it. Before, the
  linker left it out. The first call, of an export or of `main`, prepares the program's
  constants, and an export of a program that uses fibers runs under the same fiber
  support as `main`.
- The specification has a new chapter 23: what is a compile error, a trap or an error
  value, what a diagnostic reports and what it does not, and the limits every
  implementation supports (64 levels of nesting, …). It also states rules the compiler
  already enforced: a struct may not contain itself by value, a directory without `.gm`
  files is not a module, and the characters of foreign library and symbol names. Its
  rationale (Appendix C.8) records why constraints stay predicates on one type and why
  `in` covers only built-in sequences.

### Standard library

- **The hash map moved from the core library to `std/collections/hash_map`:** write
  `hm :: import "std/collections/hash_map"`, then `hm.hash_map(K, V)` and
  `hm.HashMap(K, V)`. `List` is now the only container in the core library (§21.5). The
  universe names `HashMap`, `hash_map` and `hash_map_with` stay for this release as
  `#deprecated` names of the same declarations, so existing code compiles with a warning.
- Slices and arrays have new builtin methods (§21.3): `reverse()`, `rotate_left(k)`,
  `rotate_right(k)`, `dedup()`, `partition(pred)`, `select_nth(n)` and `select_nth_by(n,
  less)`, `is_sorted()` and `is_sorted_by(less)`, and `upper_bound(x)`, the counterpart of
  `binary_search`'s lower bound. Like the sorts, they work in place and allocate nothing.
- `Fs` has `canonical` (symlinks, `.` and `..` resolved; `fs.canonical_alloc`),
  `read_link`, `symlink`, `set_mode` and `set_modified`, and `FileInfo` has `mode`. On
  WASI they fail with `Unsupported`; the in-memory test file system stores modes and times
  but has no symlinks.
- `std/fs`: `remove_all(path)` removes a directory tree without following symbolic links;
  `temp_dir()`, `create_temp(dir, prefix, buf)` and `make_temp_dir(dir, prefix, buf)`
  create temporary files and directories under fresh random names. `make_dir_all`
  accepts `\` separators and a drive prefix on Windows.
- `Proc.try_wait(child)` reports a status without blocking (`null` while the child runs),
  and `SpawnOptions.program` names the file to run when `argv[0]` should be only the name
  the child sees. **`SpawnOptions.group`** starts the child in a process group of its own
  (a job object on Windows), and `Proc.kill` then ends the whole group, including what the
  child started.
- The handle types `File`, `Dir`, `Socket`, `Listener` and `Child` have a public `handle`,
  so handlers written in Gamma (a virtual file system) can issue and read them.
- `thread.defaults` gives a thread `Env` as well: `args`, `var`, and `exit`, which ends the
  process once the thread's body has unwound. `thread.drained(&c)` tells a closed and
  drained `Channel` from an empty one, so a consumer polling with `try_recv` knows when to
  stop.
- `std/collections/soa_list`: `SoaList(S)`, a growable list stored by field, with `items` a
  `#soa []S` (`push`, `pop`, `insert`, `remove`, `swap_remove`, `extend`, `reserve`,
  `truncate`, `clear`, `deinit`). Like `List`, it keeps the allocator it was created with.
- `std/uuid`: RFC 9562 identifiers, with `v4()` (needs `Rand`), `v7()` (needs `Clock +
  Rand`), and `parse` and `format` of the canonical text.
- `std/net`: IP address values `Ipv4`, `Ipv6` and `IpAddr`, parsed from the text forms of
  RFC 4291 (`parse_ipv4`, `parse_ipv6`, `parse_ip`) and written in the canonical form of
  RFC 5952 (`format_ipv4`, `format_ipv6`, `format_ip`), plus `is_loopback` and
  `is_unspecified`.
- `std/math`: `asinh`, `acosh`, `atanh`, `erf`, `erfc`, `lgamma`, `lgamma_sign`, `tgamma`,
  `frexp`, `ldexp` and `nextafter`; and, for every integer type, `gcd`, `lcm`, `isqrt`,
  `ilog2`, `ilog10`, `div_floor` and `mod_floor`.
- `std/complex`: `tan`, `sinh`, `cosh`, `tanh`, `asin`, `acos`, `atan`, `asinh`, `acosh` and
  `atanh`, with the branch cuts and special values of C99 Annex G. `sin` and `cos` are now
  computed through `sinh` and `cosh`, so they also follow Annex G for infinite and NaN parts,
  and a finite part is no longer lost to an overflow (`sin(-0.5 + 711i)` was `-inf + inf*i`).
- `std/time`: `parse_duration`, the inverse of `format_duration`; ISO 8601 week dates and
  ordinal dates (`iso_week`, `from_iso_week`, `day_of_year`, `from_ordinal`, and
  `format_`/`parse_iso_week` and `format_`/`parse_ordinal` for their text).
- `std/text`: `is_space`, `trim`, `trim_start`, `trim_end` and `fields` for Unicode
  whitespace (the `White_Space` property; the `std/str` ones stay ASCII), and UTF-16 with
  `utf16_len`, `encode_utf16`, `append_utf16` and the iterator `decode_utf16`.

### Tooling

- `gamma test --coverage` runs with the C back end, with the same table and LCOV file as
  before. Each test process writes its counts to a file that the runner adds up.
- `gamma tir` checks a program and prints the typed form the checker produces for each of
  its functions (resolved names, typed operators, explicit conversions); `gamma decls`
  resolves the top-level declarations without checking function bodies and prints what
  each denotes; `gamma modules` prints a program's modules in load order with their
  directories, packages and imports (chapter 15 of the guide).
- `gamma build --emit-c` with `GAMMA_C_UNITS` above 1 writes the program split into units
  that include a shared header, with the runtime in a file of its own.
- New lint rules:
  - `stale-element-pointer`: a pointer or slice into a list's items used after a call on
    that list that may move them (`push`, `extend`, `reserve`, …, a function given the
    list by pointer, or one given a pointer to the struct holding the list that grows it,
    itself or through the functions it calls, such as `p.alloc_expr()`);
  - `mutated-copy`: a local holding a copy of a `List`, a `HashMap` or another value with
    a resizable buffer (`tys := cx.tys`) that is then changed as if it were the original
    (`tys.intern(k)`), which loses the change; a pointer (`tys := &cx.tys`) was meant;
  - `dangling-address`: the address of a local (a loop variable, a pattern binding)
    stored, passed to be stored or returned where it may outlive the local;
  - `needless-pub`: `pub(package)` names no other module uses, and `pub` ones of a
    program package;
  - `present-only-binding`: a `match` arm such as `.Return(v)` whose name matches only a
    present optional, when no arm names `.Return(null)` and a catch-all arm with a body
    takes it instead.
- `gamma lint` names the files of a package's other modules relative to the working
  directory, as `gamma check` does, and reports an `#allow` with a name that is not a lint
  rule (which no longer stops compilation).

### Diagnostics

- A `match` left incomplete by a bare name in the position of an optional inside a
  pattern (which matches only a present value, §9.3) points at that name and says how to
  bind the optional as it is.
- `[1, 2]` gets a note saying how an array value is written (`[_]i32(1, 2)`), and that a
  tuple is `(a, b)`.
- Nesting deeper than the parser's limit (now 256) and other implementation limits say
  which limit was reached.
- A spread that fails no longer also reports every element it did not supply.
- An `else` arm of a `match` gets the plain "expected a pattern" error, without a fix.
- The hint to write `is` for `=` is given only after an `if` or `while` condition.
- The language server no longer adds "gamma cannot check this kind of expression yet" to a
  syntax error in a condition.

### Speed

- **The playground runs programs about fifty times as fast**: a small program takes
  10 to 30 ms instead of about 600 ms (the first run takes about 70 ms). The page loads
  and checks the core library once, when it opens, and starts every run from a copy of
  the module's memory at that point. On WebAssembly the interpreter's stack is 8 MiB: the
  browser's own stack ends a deep recursion first, and if it does not, the interpreter
  traps with `stack overflow`.
- **The interpreter** (`gamma run --backend=interp`, `gamma repl`) lowers a function's
  body once, on its first call, and compiles most of the language (statements,
  arithmetic, places, calls, performs and handlers, `with`, patterns, optionals, results,
  variants and slices, bit builtins) to instructions on registers that run in one loop;
  the rest of the language is evaluated by walking the lowered body.
- **`gamma check` and `gamma build`:** the compiler builds itself in Checked mode,
  optimized with every check on, and checking and building a large program take about 40%
  of the time they took. Long expressions are checked in linear time (a 40,000-term sum
  took over twenty minutes; it takes about a second), and names in a module's scope are
  found through a hash table.
- **Debug builds compile about 20% faster:** the generated code of a program linked with
  the cached runtime includes only the few system headers it needs.
- **Checked and Fast builds of very large programs are split into C files compiled in
  parallel,** as Debug builds are; small programs are still one file, so the C compiler
  optimizes across the whole program. `#inline` functions are inlined in every unit.
- **Smaller generated C:** failed checks format their messages in the runtime; formatted
  writes to a function (`l.write("…", …)`, `str.format`) call helpers shared by the whole
  program; a `List` grows through one function for every element type. Together they make
  the compiler's own C about a fifth smaller.
- **Faster generated code:** a `match` on a union switches on its tag and tests a large
  place without copying it; long functions keep their locals in C variables; `fill`,
  `copy_from` and `pop` are inlined, and `fill` becomes `memset`; a `List` grows, extends,
  inserts and removes, and `copy_from` and `dupe` copy, a block at a time.
- **Child processes start without copying the parent** on Linux (glibc 2.29 and later):
  `Proc.spawn`, and with it `gamma`'s calls of the C compiler, uses `posix_spawn` rather
  than `fork`, whose cost grows with the parent's memory.

### Documentation

- Idiomatic Gamma, a handbook of the patterns Gamma code uses,
  checked by the test suite.
- Examples `nbody.gm` (math vectors) and `julia.gm` (complex numbers).

### Fixed

- A nested function that captures variables and calls itself through a function literal
  written in it is rejected, like a direct call (§11.8); it compiled to code that read the
  captured variables from the wrong frame.
- C back end: an assignment through a slice, a pointer or an index stores to the place as
  it was before the right side ran, as §4.7 says and the interpreter does:
  `s.xs[0] = f(&s)` no longer stores into the slice that `f` put in `s.xs`.
- `gamma test --coverage` counts the lines in function literals and in the bodies of `for`
  loops over iterators, which it left out; functions written inside a test are still left
  out.
- The fallback of an `else` whose left side has an error is now checked: its own errors
  are reported, and a `break` in it counts for its loop, which was otherwise reported as
  never ending, with the code after it as unreachable.
- A pattern binding with `else` in a block whose value is coerced to an expected type
  (`x: i64 = if c { .A(v) := u else return 0; v } else { 0 }`) was rejected as not
  leaving the block.
- A Debug build split into C units (`GAMMA_C_UNITS`, or a large program) of a program
  that uses `#global errno` failed with "the generated C cannot be split into units".
- `gamma build -g` works on programs with a pointer to an optional pointer, or a field
  named `defined`.
- `gamma tir` on a library (a root module without `main`) includes its tests and
  benchmarks.
- `gamma fmt` indented a line starting with a variant (`.A`) as a continuation when it
  was the first line of a block.
- Messages that show an effect set with an effect-set parameter (`needs E + Out`) list its
  terms in the same order in every run; the order used to depend on what the same process
  had compiled before (the language server, the test runner).
- Interpreter: `x!` on a result whose success type is empty (`E!()`) no longer crashes.
- C back end: the generated C compiles with GCC 11 and Apple clang 15 again. A zero
  pointer or integer was written as an empty initializer (`(void *){}`), which only C23
  allows for a scalar.

## 0.1.0 - 2026-10-20

The first release: the complete language of `gamma-spec.md`, implemented on three
back ends that give the same results.

- **Language**: algebraic effects and handlers for allocation, I/O, processes, iteration,
  early exit and fibers, with effect sets written `needs A + B` (named sets and
  effect-set parameters included); generics with type, compile-time value and effect-set
  parameters, inferred or named; rest parameters; compile-time evaluation, `when` and
  local constants; optionals and error unions; SIMD vectors (`#simd [N]T`) and arrays
  indexed by an enum (`[E]T`); modules and packages; `test` and `bench` declarations,
  with failing a test as the `Test` effect; C interoperability (`foreign`, `#export`,
  `#callconv`, inline assembly, atomics).
- **Interpreter** (`gamma run`, `gamma test`): functions run as register bytecode, with
  a tree-walking fallback; foreign C functions are called through libffi.
- **C back end** (`gamma build`, `--backend=c`): build modes Debug, Checked, Fast and
  Safe (memory-safe through Fil-C, Linux only); debug information with gdb and lldb views
  and pretty printers (`-g`); cross-compiling with `--target=`, including WebAssembly
  for WASI (`--target=wasm32-wasi`).
- **Cranelift back end** (`--backend=cranelift`, 64-bit Linux and macOS): generates
  machine code directly, several times faster to build than through C.
- **Platforms**: Linux and macOS (x86_64 and arm64), x86_64 Windows with a MinGW-w64 C
  compiler (gcc or clang), and WASI.
- **Standard library**: the core library and the `std/` modules listed in
  [`docs/std.md`](docs/std.md), including files, networking, processes, threads, fibers
  (with sleeping and channels), text, time zones, JSON, hashes and collections.
  Additions follow the admission policy of §22.
- **Tooling**: `gamma fmt`, `gamma lint`, `gamma fix` (applies the compiler's suggested
  fixes), `gamma doc` (API documentation in Markdown or HTML), `gamma repl`; `gamma test`
  and `gamma bench` with filters, parallel jobs, timeouts, timing and line coverage;
  packages with path, git and archive dependencies, version requirements, `gamma.lock`
  and build profiles with C sources and libraries (`gamma new`, `init`, `add`, `remove`,
  `fetch`, `update`, `cache`); the language server `gamma lsp`; VS Code and Zed
  extensions and TextMate and tree-sitter grammars; prebuilt binaries with install
  scripts for every platform above.
- **Documentation**: the guide (with chapters for C and Rust programmers), runnable
  examples, and a website with a playground that runs programs in the browser.

The feature set above was first frozen on 2026-10-16. The lists below record what was
added, changed and fixed between then and this release, for anyone who built Gamma from
source in that time.

### Added

- `gamma test --timeout=<seconds>` (and `gamma bench`): a test that runs longer fails
  with `timed out after N s`, on the interpreter and natively. The interpreter also stops
  a test that is sleeping when its time is up.

- A website, published with GitHub Pages from `web/`: a landing page, the guide, the
  specification and the standard library reference as pages, and a playground that runs
  programs in the browser with the interpreter compiled to WebAssembly (everything except
  files, processes, the network, threads, fibers and C). A sleep lasts as long as asked;
  Stop ends the program. The compiler crate now also builds for `wasm32-wasip1`.
- The Cranelift back end: `--backend=cranelift` on `gamma run`, `build`, `test` and
  `bench` generates machine code directly with Cranelift instead of going through C. It
  compiles the whole language, passes the whole conformance suite, and builds several
  times faster than the C back end, for code that runs somewhat slower. Foreign calls and
  `#export` follow the platform's C calling convention, including structs passed and
  returned by value and variadic functions; `@asm` is compiled by the C compiler. It
  supports 64-bit Linux and macOS on x86-64 and AArch64, still uses the C compiler to build
  the runtime and to link, and does not emit debug information (`-g`) yet. See
  `docs/guide/native-backend.md`.
- `gamma lint`: warnings, each naming its rule, about code that compiles but is probably
  a mistake or has a simpler form: unused variables, parameters, imports, private
  declarations and labels; comparisons of a value with itself; self-assignments;
  constant `if` and `while` conditions; `defer` and `errdefer` that run at once or never;
  identical and empty branches; comparisons with `true` and `false`; `if c { true } else
  { false }`; `not not x`; `else { if … }`; unnecessary parentheses; and names not in the
  usual case. `prefer-immutable`, off by default, finds `:=` variables that are never
  assigned. `gamma lint --fix` applies the fixes the warnings carry, and undoes any after
  which the program no longer compiles. Levels come from the `[lint]` table of
  `gamma.toml`, from `--allow=`, `--warn=`, `--deny=` and `-D`, and from `#allow("rule")`
  before a declaration (a new attribute). See `docs/lint.md`.

- Guides for C and Rust programmers (`docs/guide/for-c-programmers.md`,
  `docs/guide/for-rust-programmers.md`): how what you know maps onto Gamma, what changes
  and why, with examples that the test suite compiles and runs on both back ends.
- WebAssembly for WASI: `--target=wasm32-wasi` builds a `.wasm` module with clang and a
  WASI sysroot (wasi-sdk through `WASI_SDK_PATH`, or the system's clang with wasi-libc),
  which `gamma run` and `gamma test` run with Wasmtime (`GAMMA_RUNNER` replaces it).
  Files, directories, clocks, random numbers, arguments and the environment work;
  fibers work through Binaryen's Asyncify (`wasm-opt`, or `WASM_OPT`), applied only to
  programs that use them. `target.os` is `.Wasi`. CI runs the conformance suite compiled
  to WebAssembly.
- `IoError.Unsupported`: the system does not offer the operation. On WASI, which has no
  threads, processes or sockets, `thread.spawn` and every `Proc` and `Net` operation fail
  with it (spec §3.7.2).
- Vectors: `#simd [N]T` is an array of `N` lanes (fixed-width integers, `f32`, `f64` or
  `bool`) whose operators work lane by lane and compile to vector instructions. `is`
  compares whole vectors and gives `bool`; the methods `lanes_eq`, `lanes_ne`, `lanes_lt`,
  `lanes_le`, `lanes_gt` and `lanes_ge` compare lane by lane and give masks
  (`#simd [N]bool`) with `all`, `any`, `count` and `select`; vectors have `reduce_sum`, `reduce_min`, `reduce_max`, `min`, `max`, `abs`, `to`,
  `shuffle`, `load` from and `store` to slices, and convert to and from the array of
  their lanes. Integer lanes keep the checks of the scalar operators.
- The `Proc` ambient effect and `std/process`: start programs (`Proc.spawn`) with each
  standard stream inherited, discarded or piped, a working directory and an environment;
  write to a child's input, read its output and error streams together without deadlock
  (`read_out`), wait for its exit status or kill it. `process.output` collects a
  command's output, `process.status` runs one and `process.success` tests the result.
  Tests get a handler that refuses to start processes.
- `std/time/zone`: time zones from TZif data (RFC 8536) and POSIX `TZ` rules. Load a zone
  from the system's zoneinfo (`zone.load("Europe/Paris")`, `zone.local()`) or from bytes,
  find the offset in force at an instant, convert UTC to local time, and resolve a local
  time, reporting times that are ambiguous or skipped at a transition.
- `std/fiber`: `fiber.sleep(d)` and `fiber.sleep_until(t)` suspend a task while the others
  run; the scheduler itself does not need `Clock`. `std/fiber/generator` turns any
  iterator into a generator pulled with `next()`, so iterators can be advanced in
  lockstep.
- Arrays indexed by an enum: `[E]T` has one element per variant of the enum `E` and is
  indexed by `E` values (`names[.E]`), with no bounds check. It is built by naming every
  variant (`[Dir]string(N: "north", E: "east", S: "south", W: "west")`) or with `fill:`,
  so a table can neither miss an entry nor list one against the wrong variant. `a[..]`
  gives the elements, in declaration order, as a slice.
- `gamma build -g` writes `gamma_lldb.py` next to the executable: lldb data formatters
  that show slices as their elements, strings as text, optionals as their value or
  `null`, results as their value or `!error` and tagged unions as their variant, as the
  gdb pretty printers do. Load it with `command script import gamma_lldb.py`.
- `gamma fix` applies the fixes that the compiler's diagnostics suggest, where a
  diagnostic has exactly one: `&&` and `||` become `and` and `or`, an unused value gets
  `_ = `, `s.len()` on a slice loses its `()`, `else` as a match pattern becomes `_`, a
  trailing comma after a match arm goes, a payload variant pattern `.V` becomes `.V(_)`,
  `x := v` at top level becomes `x :: v`, and an uppercase radix prefix is lowercased.
  It changes only the files of the input's package, and repeats until nothing is left
  to apply. The language server offers the same fixes as quick fixes (code actions),
  including both readings of the ambiguous `try x else d`, and `--diag-format=json`
  prints diagnostics with their locations and fixes as one JSON object per line.
- More fixes for `gamma fix`, `--diag-format=json` and the language server: `==` and `!=`
  become `is` and `is not`, `if x = v {` becomes `if x is v {`, `a < b < c` becomes
  `a < b and b < c` (when `b` is a name), a lone `}` in a format string becomes `}}`, a
  standard-library type used without its import (`File`, `Socket`, …) gets the import
  and its module prefix, a core effect operation used bare (`make_dir(…)`) gets its
  effect (`Fs.make_dir(…)`), and `try x` in a test becomes `ok(x)`.
- A function that performs an effect it does not declare gets the fix of adding it to its
  signature (` needs Out`, or ` + Out` after its other effects); `gamma fix` repeats it
  for the callers in the next round. `main` is given only the ambient effects, since it
  must handle the others itself.
- `editors/zed/`: a Zed extension for Gamma (highlighting, outline, indentation and the
  language server).
- `examples/`: runnable programs, from command-line tools (`wordfreq`, `grep`,
  `sha256sum`, `json_query`) through effects, allocators, fibers, threads, TCP and C
  interop to a multi-file calculator and a package. The test suite runs each of them
  on both back ends.
- `gamma test --package=<name>` (and `gamma bench`) runs the tests of a dependency, with
  the revisions the package's lockfile holds for it and its own dependencies.
- `SECURITY.md` and GitHub issue forms for bug reports and language proposals.
- `Cargo.toml` metadata: description, license, repository and the minimum Rust
  version (1.95), which CI now checks.
- `fuzz/`: cargo-fuzz targets for the lexer, the parser, the formatter and the type
  checker (see `docs/contributing.md`).
- `tools/difftest/`: a differential tester that generates random, well-typed programs
  and checks that the interpreter and the C back end (with gcc and Clang) agree.
- `std/fiber/channel`: a bounded channel between fiber tasks. A task that sends to a
  full channel or receives from an empty one is parked until another task changes it.
  Underneath, `std/fiber` gains `Waiters`, the `park` operation of `Sched` and `wake`,
  for other ways for tasks to wait for each other.
- An effect-set parameter that occurs in an effect of the function's own set
  (`fn(E: effects) needs Sched(E)`) is inferable: a call takes it from the instantiation
  of that effect available there, as an operation call does (§16.6). Helpers that tasks
  call no longer need their scheduler's effects spelled out. Like other inferable
  parameters it is given by name (`f(E: Out)`), no longer positionally.

### Changed

- `gamma fetch` takes its directory as `--dir <dir>`, like `update`, `add` and `remove`
  (the positional form still works).
- `Os` has a new case, `Wasi`, and `IoError` a new case, `Unsupported`: an exhaustive
  `match` over either needs an arm for it.
- Faster Safe builds: values that hold no pointer, or hold their pointers at fixed
  offsets, are copied word by word instead of through the Fil-C runtime; large
  parameters are read in place when every call passes a value nothing changes during the
  call (such as the `SourceLocation` of `new` and `destroy`), in every build mode; and
  the innermost handler of an effect is found without a call. A loop of `new` and
  `destroy` runs about 45% fewer instructions in a Safe build.
- Faster `gamma run` for iterators and closures: a handler clause or function literal
  reads and writes the variables it captures without making a frame of its own, which
  takes about a quarter off a `for` over an iterator.
- Programs for a freestanding target (no operating system: firmware, kernels) build to
  an object file whose entry points are the program's `#export`ed functions. There is
  no `main` and no default handler: the program installs its own, such as an allocator
  over a static buffer or an `Out` that writes to a serial port. A function marked
  `#trap_hook` receives every trap's message and location.
- A literal's type that a construct had to fix early (`@type_of`, a format spec such as
  `{:x}`, a `with` handler value) is an error, not a silent choice, when a later use
  would have given it another type (`n := 0; print("{:x}", n); for i in 0..n {}`).
- The constraint `Signed` is now `Neg`, named for what it grants (unary `-`).
- `ns`, `us`, `ms` and `secs` moved from the universe to `std/time`: `time.ms(5)`.
- The specification states effect-set parameter inference as two local rules.
- Effect operations live in their effect's namespace and are always called through it:
  `Log.log(.Warn, msg)` inside the module that declares `Log`, `log.Log.log(…)` outside
  it (`yield` stays a bare name). Operations are no longer top-level names of their
  module, so two effects may both have a `write` and an operation may share a name with
  a function. A bare call reports the qualified form, and `gamma fix` applies it.
- The core operations drop the suffixes that only avoided name clashes: `Out.write`,
  `Err.write`, `Fs.read`, `Fs.write`, `Net.close`, `Proc.write` and `Proc.read` (were
  `write_out`, `write_err`, `read_from`, `write_to`, `close_socket`, `write_in` and
  `read_out`). On handles they are methods: `f.read(buf)`, `sock.close()`,
  `child.write(bytes)`. An operation whose first parameter takes a type of its module is
  a method of that type, and a type may not have two methods of one name.
- Arithmetic no longer applies to arrays: `a + b` and `-a` on `[N]T` are compile errors.
  Use a `#simd [N]T` vector, whose operators are single instructions, or a loop.
- Integer types are at most 128 bits wide (`u1` … `u128`, `i1` … `i128`); wider
  arithmetic is a loop over words that an operator would hide.
- An iterator argument (`collect(words(next_chunk()))`) evaluates its call's arguments
  once, before the call that receives it, as `for` does; before, they were evaluated
  again each time the function ran the iterator.
- Computed array lengths are the same only when written the same way after constant
  folding: `[A + B]T` and `[B + A]T` are now different types. They may use `~`
  (exclusive or); the specification wrongly listed `^`.
- The specification opens with a first program, the rule "words for logic, sigils for
  shapes", the rules that best show the principles at work, and three questions every
  new feature must answer. Its grammar now writes effect sets after `needs`, and it
  explains why there are two allocation models and three ways to iterate.
- Functions with thousands of statements compile through C in time that grows linearly
  with their length: runs of statements go into helper C functions that share the frame.
  A `main` of 10,000 statements builds with gcc in 4 s instead of 87 s (Debug) and in
  11 s instead of 44 s (Fast), and with clang in 5 s instead of 87 s and 9 s instead of
  83 s.
- A large Debug build compiles its C as several files in parallel (one per 96 KiB of
  generated functions, up to one per processor): the 16k-line C of `examples/calc`
  builds in 0.6–0.9 s instead of 1.4 s on four cores. The extra files sit next to
  `prog.c` as `prog.1.c`, `prog.2.c`…
- Faster `f32` and `f64` code on the interpreter: arithmetic, comparisons and branches
  on floats run as native bytecode instructions (a Mandelbrot loop runs about 8x faster),
  and so do `@rotl` and `@rotr` on integers of up to 64 bits (SHA-256 about 1.9x faster).
- Functions that call variadic C functions (`printf` and its relatives) run on the
  interpreter's bytecode VM instead of its slower tree-walker.
- The interpreter runs everything on its bytecode VM; the tree-walking evaluator is
  gone, and with it `GAMMA_INTERP=tree`. The bodies of `with … on`, `resume`, `cancel`,
  `@fiber`, system calls, coverage counters, statements with values over 64 KiB and the
  initializers of constants and globals, which used to fall back to the tree-walker, are
  compiled too (code in a generator's body runs about twice as fast).
- The C back end passes a large argument read from an element of an array, slice or
  many-pointer by address instead of copying it first, as it already did for fields.
- Diagnostics: a literal that does not fit the type a conversion `T(x)` gave its
  variable points at that conversion; a missing method or field `.name` at the start of
  a line explains that the line continues the previous one; `else` as a `match` pattern
  suggests `_`; `---` on an array that is not plain data suggests `fill:`.
  `.Ok`/`.Err`/`.Some`/`.None` patterns explain how results and optionals are matched,
  without follow-on exhaustiveness errors; `str.starts_with` (and the other built-in
  slice methods called through a module) suggests `s.starts_with(…)`; an iterator
  passed where a value is expected (`enumerate(bytes(s))`) is one error instead of two.
- Performing one instantiation of a generic effect where only another is declared or
  handled (a task declared `needs Sched` spawned under `fiber.scheduler(Out)`) says
  that the two are different effects, instead of suggesting to declare the effect.
- A local may not take the name of a type alias that reaches into another module
  (`Handle :: fs.File`), as for any other type name (§4.6).
- `io.ReadError` is now the same type as `fs.ReadError`, so one function can propagate
  both with `try`.
- Optimized C builds declare small functions `inline`, so gcc inlines them as Clang
  does: a loop adding 32-byte structs through a small function ran three times slower
  with gcc than with Clang and now runs as fast.
- A large argument read from a field of a variable or of a pointer's target (`f(m.a)`)
  is passed in place in C, as one read from the variable itself already was, instead of
  being copied to a temporary first.
- Generated C clears only the padding of a small struct, optional, result or union
  value it builds, instead of the whole value with `memset`, which Fil-C turns into a
  call: a Safe build's `new` + `destroy` loop runs about 13% faster.
- `tools/difftest` generates generic functions and structs, strings, effects with
  `fn`/`ctl`/`esc` handlers, and fiber tasks with channels; a CI job runs 300 seeds on
  every push.
- The interpreter performs an operation with less work (about 6% fewer instructions in
  a loop of handled performs).

### Security

- Package manager: a git URL that starts with `-` (in `gamma.toml`, `gamma.lock` or
  `gamma add`) is rejected, and URLs are passed to git after `--`; such a URL in any
  dependency's manifest made git run a command (`--upload-pack=…`) on `gamma fetch`,
  `check`, `build` or when the language server opened the project. URLs with spaces or
  control characters are rejected too, and git's `ext::` transport is never allowed.
- Package manager: the entries of `gamma.lock` are validated (full commit ids, `sha256:`
  hashes, names, subdirectories); a damaged or hostile lock crashed `gamma fetch` or named
  a directory outside the package store. A chain of symbolic links that climbs out of a
  package (`d/up -> ..`, `esc -> d/up/..`) is rejected like a single such link. An
  archive already unpacked in the cache is hashed again against the lock, as git
  checkouts are. Downloads that stall time out, and archives over 1 GiB, or that unpack to
  more than 4 GiB or a million entries, are refused.
- `#link_name` takes only symbol characters (letters, digits, `_ $ . @`) and a foreign
  library name only letters, digits and `_ . + -`: a crafted name was pasted into the
  generated C. Foreign symbols and exports named like a symbol of the runtime are errors.

### Fixed

- Cranelift back end on x86-64 Linux and macOS: a foreign call whose 128-bit integer
  argument finds a single integer register left is refused with a message, instead of
  passing the value differently from C (the C back end and the interpreter handle it).
- A line starting with `.name` that holds a raw string or a block comment before its `:=`
  (`` .Some(`x`) := v else … ``) is read as a pattern binding, instead of continuing the line
  before it.
- `gamma build x.gm` no longer overwrites a file `x.c` that it did not generate (it
  refuses, naming the file), and intermediate objects of the C and Cranelift back ends no
  longer take the name of a file next to the output (`-o app` deleted `app.o`).
- C and Cranelift back ends: an index or slice bound of a 128-bit type (or of a type
  wider than `usize`) is checked with its whole value instead of its low bits, and an
  inclusive slice bound of `usize`'s largest value traps instead of wrapping to an empty
  slice, as on the interpreter.
- Cranelift back end: calls through a `^fn` whose signature passes a struct by value use
  the C convention (§19.2), so pointers to C functions (and Gamma functions behind such
  pointers called from C) receive the right arguments.
- `gamma cache clean` reports what it could not remove and exits with status 1 instead of
  claiming success, and no longer removes a repository directory a build is writing to.
- Mirrors of git dependencies drop branches and tags deleted upstream, so a deleted
  release no longer resolves from the cache. Git commands ignore the caller's `GIT_DIR`
  and similar variables (as set inside a git hook).
- Command-line arguments that are not valid UTF-8 are a usage error instead of a crash.
- `gamma run --backend=c` rebuilds a cached executable when a library named by a
  `foreign` block or by `-L`/`-l` in `LDFLAGS` changes, or when `wasm-opt` is upgraded.
- The cache directory and temporary build directories are created accessible to the
  user only, and temporary files never replace an existing file; failed builds no longer
  leave temporary executables in the cache, and old leftovers are removed. The cache
  directory must be private to the user (`docs/architecture.md`).
- On Windows, a backslash in `CC`, `CFLAGS`, `LDFLAGS` and `GAMMA_RUNNER` is literal
  except before a double quote (as in Windows command lines), so `C:\msys64\…` paths work.
- A failed write to the standard output (`> /dev/full`) ends the program with status 1 and
  `gamma: cannot write the standard output: …` on every back end; a closed pipe still ends
  it as before.
- Integer `pow` takes time in proportion to the bit length of the exponent on the C and
  Cranelift back ends (`x.pow(4000000000)` took seconds), and `clz`, `ctz`, `popcount`,
  `bswap` and `bitreverse` use the compiler's builtins in the C back end.
- C runtime: sockets are no longer inherited by started processes; each thread's
  alternate signal stack is freed when the thread ends; joining or detaching an unknown
  thread handle fails instead of crashing; a `connect` interrupted by a signal completes;
  the working directory may be longer than 4096 bytes.
- `#global errno` in a `foreign` block (as in the specification's example) links and reads
  the calling thread's `errno` on the C and Cranelift back ends; glibc's `errno` is not a
  plain symbol, so linking failed.
- Cranelift back end: constants are placed in read-only data, and `@cpu_count` returns a
  32-bit value as declared.
- Non-relative imports (`std/../..`, `dep//abs`) can no longer leave the directory of
  `std` or of the dependency.
- A `pub` declaration's private types are also found in the operations of a `pub` effect,
  in the effect arguments of `needs`, and in effect aliases (§3.3).
- Value arguments of generic types compare with `is`: `Box(0.0)` and `Box(-0.0)` are one
  type, NaNs are one value, and padding bytes do not count.
- Untyped constants are limited to 2^22 bits (§6.2), and very large numbers are shown by
  their size in messages.
- Clearer messages for `fill:` given with other arguments of an array construction.
- Directory, process and thread handles that were closed (or waited for) fail with an
  error instead of acting on a newer object that took over their slot, and a concurrent
  close or wait no longer frees an object another call is still using.
- Windows: starting a process searches only `PATH` for a bare program name (never the
  current directory), and refuses to pass arguments with characters `cmd.exe` interprets
  to a `.bat` or `.cmd` program; `Fs.open_dir` rejects the empty path and wildcards.
- `install.ps1`: https or file locations only, a validated `.sha256`, an atomic swap of the
  standard library, LICENSE and README installed, and `%VAR%` entries of the user `PATH`
  kept as they were.
- Package commands accept `--` before arguments that start with `-`, say when a flag is
  given a value, and `gamma new` creates no directory for a name it refuses; `gamma.toml`
  and `gamma.lock` are replaced through a fresh temporary file flushed to disk.
- Releases are published only when CI passed on the tagged commit, with a build provenance
  attestation for each archive, and the archives are reproducible.
- Field and parameter defaults are evaluated once, at compile time, where they are
  declared (§17.2): a default that traps is a compile error at the default, and a default
  that constructs its own struct is a declaration cycle. Float value arguments of generic
  types are shown by value in messages (`Box(1.5)`).
- Interpreter: file opens, reads and writes, name lookups, socket shutdowns and calls of
  foreign functions with effects no longer stop the other threads (a C call waiting for
  another Gamma thread deadlocked); `Proc.kill` never signals a process id that may have been
  reused; children a program never waited for are reaped when its run ends; foreign calls
  with large buffers copy less.
- `gamma run` passes program arguments that are not UTF-8 to the program unchanged.
- The language server registers file watchers when the client supports it, and refreshes
  diagnostics when imported files change on disk; references and rename read unchanged
  files from a cache.
- `gamma test --coverage=<file>` exits with status 1 when the tracefile cannot be
  written.
- `install.sh` accepts only `https://` and `file://` download locations, checks that the
  `.sha256` file holds a hash, and replaces the standard library of an earlier
  installation only once the new one is copied in full.
- Types larger than `isize::MAX` bytes (arrays, structs, tuples, unions, optionals,
  results, generic instances) are a compile error instead of a compiler crash or silently
  wrong sizes; on 32-bit targets this catches arrays larger than the address space.
- Types that contain each other by value (also through `using`) no longer crash the
  compiler after the error is reported, and a compile-time string pointing outside its
  data is an error instead of a crash.
- Generic effects with a generic type argument (`needs E(Box(T))`) no longer reject valid
  programs.
- Checking stays fast for long `else if` chains, for types built by repeated doubling
  (long type names in messages are abbreviated), for lines with many unmatched closing
  brackets, and for many diagnostics on long lines.
- Interpreter: a trap on one thread stops the program even when another thread is blocked
  in a mutex, condition variable, channel or join; `errno` read from other threads and
  fibers is their own; huge allocation alignments and forged slice lengths passed to
  system operations no longer crash it; `Env.var` returns values that are not UTF-8, and
  `Env.args` and `Env.var` no longer leak memory per call; passing freed memory or a
  callback it cannot translate to C traps; more than 8192 suspended fibers is a clean trap
  instead of an abort.
- `gamma lint --fix` no longer changes multi-line raw strings inside an `else { if … }`
  it collapses.
- The language server clears the diagnostics of other files of a directory when its last
  open document closes, clamps out-of-range positions, and limits header and message sizes.
- `0xFF.abs()` lexes as an integer and a method call, and a doc comment separated from a
  declaration by blank lines no longer attaches to it.
- `gamma doc` lengthens code fences around signatures that contain backticks and
  percent-encodes module links; `gamma repl` reports a line that is not UTF-8 and goes
  on; `gamma fmt` writes LF line ends inside block comments of CRLF files.
- A `::` binding whose initializer calls a nested function with an inferred return type
  (`zero :: fn() { return 0 }`, then `z :: zero()`) no longer crashes the compiler.
- Listing a directory no longer traps on targets with a 32-bit `usize`.
- C back end: `print` and `@write` no longer pass empty pieces to their sink when a
  value formats to nothing (`print("{}", "")`), so a custom `Out` handler sees the same
  calls as on the interpreter. The spec now says that pieces are never empty.
- C back end: calling a function whose frame no stack could hold (a local array of a
  terabyte, say) reports ``stack overflow: `f` needs a frame of N bytes`` at the call, as
  the interpreter does, instead of a bare `stack overflow`. Safe builds trap there too,
  where Fil-C used to allocate such a local off the stack.
- A `#bits` struct with a field that has invalid bit patterns (an enum, say) could be
  converted from an integer literal, `W(255)`, although only plain bit structs convert
  from their integer (§5.10.5); the value then held an invalid tag. This is now an
  error, as it already was for a conversion of a variable, and the message explains it.
- C back end: the overflow trap of `pow` on integers of up to 128 bits now names the
  operands (`integer overflow in `pow` (-5^31)`), as the interpreter's does.
- Interpreter: `f16` NaNs kept neither their sign nor their payload when widened or
  narrowed, so `(h / h).bits(u16)` differed from compiled code.
- C back end: a call to a function that performs no effects itself but is passed a
  second-class function was not treated as a possible non-local exit. When the passed
  function performed an operation whose handler left its `with` (`break` after
  `cancel`), the caller went on running with an undefined result, and could print
  output the interpreter does not, before the exit took effect. Calls through function
  pointers with such parameters had the same problem.
- On macOS, a program run with `gamma run --backend=c` could be killed when another
  `gamma` process started the same cached executable at the same time: marking a
  cached file as used no longer opens it for writing outside Windows.
- In Debug builds, a trap in a task started by `@fiber` (such as a `std/fiber` task)
  named a different caller for the task on each back end; both now name the
  `with … on` that drives it.

- `bench/benches.gm` used an old form of `new` and `destroy` and no longer built, which
  the benchmark job of CI reported only in its summary; that job now fails when the
  benchmarks do not build or run.

- A conversion `T(x)` no longer pushes `T` into `x`'s branches and operands:
  `f32(if c { a } else { b })` with `a, b: i16` was rejected.
- `gamma check` no longer crashes on a constant whose initializer has a type error
  (`X :: "ab" < 5usize`).
- Generated C names each source file once rather than at every trap site, which makes
  very large functions faster to compile (a 100,000-term sum: 31 s to 27 s with gcc).
- Very long functions, such as a chain of thousands of checked operations, took hours
  to compile with Clang 19 and later (Apple clang 17 and later, the compiler of current
  macOS): a 50,000-link chain now takes about 35 seconds with Clang 20.
- Very long expression chains compile much faster with gcc and Clang. A 100,000-term
  sum took gcc over 3 minutes and Clang many minutes; both now take under 30 seconds.
  A 100,000-link method chain took gcc 8 s and Clang 13 s, and now takes 4 s and 9 s.
- `gamma fmt` glued a line-initial `. name` after a `{` into `.name`, which changed the
  indentation when the output was formatted again; the space is now kept.
- A path dependency such as `../json` was not found when the input was a bare file name
  (`gamma run main.gm` in the package directory): the leading `..` was dropped.
- The `std/net` documentation called `connect` and `close_socket` without `Net.`.
- `r is !.V` with a variant `V` that has a payload was rejected; it now tests the
  variant, as `u is .V` does (§7.6).
- The tree-sitter grammar treats a block comment that contains a line break as a line
  break (§2.2).
