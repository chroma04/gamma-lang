# Gamma primer

A briefing for writing Gamma code: what the language is, the rules that trip up
programmers who know other languages, the idioms and library calls used all the time,
and the tool. It is short on purpose. When you need the exact rule, the
[specification](../gamma-spec.md) is normative, and `gamma spec` prints any part of it:
`gamma spec 10.2` prints §10.2, and diagnostics cite their rules by section number.
`gamma primer` prints this page.

Gamma is a systems language meant to replace C: C layout, no garbage collector, no hidden
allocation, explicit memory. Its one idea is that **everything a function depends on
appears in its signature**: inputs in the parameters, failure in `E!T`, absence in `?T`,
and context (allocation, I/O, the clock, randomness, early exit, coroutines) in the
**effect set** after `needs`. A caller supplies context with **handlers**.

## The tool

| Task | Command |
| --- | --- |
| Type-check (fast; do this after every edit) | `gamma check FILE_OR_DIR` |
| Run (via C; `--backend=interp` needs no C compiler) | `gamma run FILE [ARGS...]` |
| Run the `test` declarations | `gamma test FILE_OR_DIR [--filter=TEXT]` |
| Format in place / verify formatting | `gamma fmt PATH...` / `gamma fmt --check PATH...` |
| Apply the fixes diagnostics suggest | `gamma fix FILE_OR_DIR` |
| Lint a package or file | `gamma lint PATH` |
| Build an executable | `gamma build FILE [-o EXE] [--mode=debug\|checked\|safe\|fast]` |
| Documentation of a module (`std/str`, `std/fs`, ...) | `gamma doc std/str` |
| The specification: contents, a section, a search | `gamma spec`, `gamma spec 12.3`, `gamma spec --search TEXT` |
| A new package (`gamma.toml`, `main.gm`) | `gamma new DIR` |

Diagnostics come one per mistake, at the smallest piece of text, and say how to fix it
when there is one way. For a program reading them, `--diag-format=short` prints one
line each (`file:line:col: error: message`) and `--diag-format=json` one JSON object per
line. A program is a `.gm` file or a directory (a module); `main` is its entry point.

## A first program

```gamma
str :: import "std/str"

Shape :: union {
    Circle: f64
    Rect: (w: f64, h: f64)
    Empty
}

area :: fn(s: Shape) -> f64 => match s {
    .Circle(r) => 3.14159 * r * r
    .Rect(w, h) => w * h
    .Empty => 0
}

parse_side :: fn(text: string) -> ?f64 {
    v := str.parse_float(f64, str.trim(text)) else return null
    return if v >= 0 { v } else { null }
}

main :: fn() needs Out {
    shapes := [_]Shape(.Circle(1), .Rect(w: 2, h: 3), .Empty)
    total := 0.0
    for s in shapes {
        print("{}: {}\n", s, area(s))
        total += area(s)
    }
    print("total {}\n", total)
    side := parse_side(" 4.5 ") else 1.0
    print("side {} {}\n", side, parse_side("-1"))
}
```

```output
.Circle(1): 3.14159
.Rect(w: 2, h: 3): 6
.Empty: 0
total 9.14159
side 4.5 null
```

`::` binds names (functions and types are values bound with `::`), `T(...)` constructs,
`match` is exhaustive, `print` formats with `{}` and does not add a newline, and
`needs Out` says that `main` writes output. Imports are bindings too:
`str :: import "std/str"`, then `str.trim(s)`.

## Rules that differ from other languages

Each of these is a compile error, not a warning. Checking early saves a round trip.

- **Equality is `is` / `is not`**; logic is `and`, `or`, `not`. `==`, `!=`, `&&`, `||`
  and `!x` do not exist. `is` compares strings and slices by contents and structs field
  by field. Mixing `and` with `or` needs parentheses; comparisons never chain.
- **Bindings:** `x :: e` immutable, `x := e` mutable, `x: T = e` / `x: T : e` with a
  type. **No shadowing**: a local may not reuse the name of any local or parameter in
  scope, including in nested blocks and patterns. Pick a new name.
- **No implicit numeric conversion**, no `as`. `T(x)` converts only when every value
  fits (`i64(an_i32)`); otherwise say what happens: `x.trunc(u8)`, `x.checked(u8)`
  (`?u8`), `x.sat(u8)`; `n.to(f64)` for int to float. `usize` is not `u64`. Literals take
  the type the context needs. A type's limits are `@min_value(T)` and `@max_value(T)`
  (`i64.MAX` is an error that names them).
- **Overflow traps** (in Debug and Checked builds). Wrapping is `+%`, saturating `+|`,
  and `+?` gives `null` on overflow (also `-`, `*`, `<<`). `/` and `%` have no such forms:
  division by zero and `@min_value(T) / -1` always trap, so test the divisor first. XOR is
  `~`; `^` is the pointer sigil.
- **An unused result is an error**: an expression statement must have type `()`, so
  discard a value on purpose with `_ = f()`. Unused variables and parameters are only
  `gamma lint` warnings.
- **Effects must be declared.** A function that prints, allocates or reads files lists
  what it needs: `fn() needs Alloc + Out`. Missing one is an error at the call.
- **Structs are built by name:** `Point(x: 1, y: 2)`. `S(x)` with one positional argument
  is a conversion.
- **Effect operations are always qualified** (`Clock.now()`, `Fs.open(...)`,
  `Env.args()`); only `yield` is bare. `print`/`eprint` are core functions.
- **Methods:** `e.f(args)` finds a field, a built-in method, or a function `f` of the
  module that declares `e`'s type (`T`, or `T` behind one pointer) whose first parameter
  takes `T`, `^T` or `^const T`; `e` is passed as `&e`, `e` or `e^` to fit, so `p.advance()`
  works for `p: Parser` and `p: ^Parser` alike. Other functions are called through their
  module: `str.trim(s)`, not `s.trim()`. `len` is a field: `s.len`.
- **Nothing runs implicitly.** No destructors: release with `defer`. No hidden
  allocation: an allocating call is fallible and needs `Alloc`.
- **A block body returns with `return`**; `=> expr` is the body that is one expression.
  The last expression of `if`/`match` arms and handler clauses is their value.
- Newlines end statements; inside `( )` and `[ ]` they do not, and trailing commas are
  allowed. Strings do not concatenate implicitly.

```gamma error
widen :: fn(x: i32, y: i64) -> i64 {
    return x + y              // error: no implicit conversion; write `i64(x) + y`
}
```

```gamma error
is_zero :: fn(x: i32) -> bool {
    return x == 0             // error: `==` is not an operator; use `is`
}
```

```gamma error
log :: fn(msg: string) {
    print("{}\n", msg)        // error: performs Out, which `log` neither lists nor handles
}
```

```gamma error
total :: fn(xs: []const u32) -> u32 {
    n: u32 = 0
    for x in xs {
        n := n + x            // error: `n` is already declared
    }
    return n
}
```

## Types at a glance

| Type | Meaning |
| --- | --- |
| `i8`…`i128`, `u8`…`u128`, any `iN`/`uN`; `isize`, `usize` | integers |
| `f16`, `f32`, `f64`; `bool` | floats; `bool` is not an integer |
| `string` | `[]const u8`: UTF-8 bytes, pointer and length, not NUL-terminated |
| `[N]T`, `[_]T(a, b)` | array value (copies, never decays) |
| `[]T`, `[]const T` | slice: `a[i..j]`, `a[i..]`, `a[..]`; indexing is bounds-checked |
| `^T`, `^const T` | pointer, never null: `&x` takes one, `p^` reads, `p.f` reaches a field |
| `?T` | optional: a value or `null` (`?^T` is pointer-sized) |
| `E!T` | result: a `T` or an error `E` |
| `(A, B)`, `(x: A, y: B)` | tuples, positional or named: `t.0`, `t.x` |
| `S :: struct { a: i32, b: u8 = 0 }` | struct; fields may have defaults |
| `U :: union { A, B: u32 }` | tagged union; no payloads makes an enum. `.B(1)` where the type is known |
| `fn(x: i32) -> i32` / `^fn(...)` | function parameter (may capture) / function pointer |

Characters are `u8` literals (`'a'`); `c"text"` is a C string. Ranges: `0..n`,
`0..=n`, and `x in 'a'..='z'` tests membership.

## Control flow

```gamma
Grade :: union { Low, Mid, High }

grade :: fn(n: u32) -> Grade => match n {
    0..=49 => .Low
    50..=79 => .Mid
    _ => .High
}

main :: fn() needs Out {
    xs := [_]u32(12, 55, 91, 70)
    best: ?u32 = null
    for i, x in enumerate(xs) {
        if x > 90 { continue }
        kind := if x < 50 { "low" } else { "not low" }
        print("{} {} {} {}\n", i, x, kind, grade(x))
        if b := best {
            if x > b { best = x }
        } else {
            best = x
        }
    }
    n: u32 = 0
    outer: for a in 0..10 {
        for b in 0..10 {
            if a * b > 20 { break outer }
            n += 1
        }
    }
    while n > 25 { n -= 10 }
    print("best {} n {}\n", best, n)
}
```

```output
0 12 low .Low
1 55 not low .Mid
3 70 not low .Mid
best 70 n 17
```

`if` and `match` are expressions. `match` arms may bind (`.B(v)`), use ranges, guards
(`x if x > 3 =>`) and `_`. `defer` runs at the end of the block on every way out;
`errdefer` only when the function returns an error.

## Optionals and errors

```gamma
str :: import "std/str"

ParseError :: union { Empty, BadDigit: usize, TooBig }

parse_u8 :: fn(s: string) -> ParseError!u8 {
    if s.len is 0 { return !.Empty }
    n: u8 = 0
    for i, c in enumerate(s) {
        if c not in '0'..='9' { return !.BadDigit(i) }
        n = n *? 10 +? (c - '0') else return !.TooBig
    }
    return n
}

sum :: fn(texts: []const string) -> ParseError!u32 {
    total: u32 = 0
    for t in texts { total += try parse_u8(t) }
    return total
}

main :: fn() needs Out {
    for text in ("42", "", "4x", "300") {
        match parse_u8(text) {
            !.Empty => print("empty\n")
            !.BadDigit(at) => print("bad digit at {}\n", at)
            !.TooBig => print("too big\n")
            n => print("{}\n", n)
        }
    }
    print("{}\n", sum([_]string("1", "2")) else 0)
    if !e := sum([_]string("1", "x")) { print("failed: {}\n", e) }
    idx := str.find("hello", "l")
    if i := idx { print("found at {}\n", i) }
    print("{} {}\n", idx?, str.find("hello", "z") else 99)
}
```

```output
42
empty
bad digit at 1
too big
3
failed: .BadDigit(0)
found at 2
2 99
```

| Form | Meaning |
| --- | --- |
| `return !.TooBig` / `return v` | fail / succeed (success wraps implicitly) |
| `try x` | unwrap, or return the error from the enclosing function (lifting it into a wider union) |
| `x else d`, `x else e => d` | unwrap or use `d` (lazy; `d` may be `return …`, `continue`, ...) |
| `if v := x { }`, `while v := next() { }` | bind when present (optional) or successful (result) |
| `if !e := x { }` | bind the error |
| `x?`, `x!` | unwrap or **trap** (like `unwrap()`); not propagation |
| `null` | the absent optional |

An error type is usually a `union`. Wrap different error types in one union
(`Failure :: union { Io: IoError, Mem: AllocError }`) and `try` lifts each into it.
A failure the nearest caller decides about is a result; for "abort the whole operation"
use an `esc` effect operation (§12.2). There are no exceptions; `trap("msg")` and a
failed check end the program.

## Memory

```gamma
hm :: import "std/collections/hash_map"
str :: import "std/str"

main :: fn() -> AllocError!() needs Alloc + Out {
    names := list(string)
    defer names.deinit()
    try names.push("grace")
    try names.extend([_]string("ada", "alan"))
    names.items.sort()
    print("{} {}\n", names.items.len, names.items)

    counts := hm.hash_map(string, u32)
    defer counts.deinit()
    for w in str.fields("a b a c a") {
        e := try counts.entry(w, 0)
        e.value^ += 1
    }
    print("a={} z={}\n", counts.get("a"), counts.get("z"))

    msg := try str.format("{}-{}", "x", 42)
    defer free(msg)
    buf := try make(u8, 4)
    defer free(buf)
    buf.fill('.')
    print("{} {}\n", msg, buf)
}
```

```output
3 ["ada", "alan", "grace"]
a=3 z=null
x-42 ....
```

- Allocation goes through the `Alloc` effect (the current allocator; the system heap in
  `main`, a leak-checking heap in tests). `new(v)`/`destroy(p)` for one value,
  `make(T, n)`/`free(s)` for slices, `list(T)` growable (`.items` is the slice; `push`,
  `extend`, `pop`, `insert`, `remove`, `truncate`, `deinit`).
- Every allocating call returns `AllocError!…`: `try` it in a function returning a
  result, or `!` it to trap on out-of-memory where that is acceptable.
- Values copy bitwise and own nothing. Put `defer x.deinit()` / `defer free(s)` right
  after the acquisition. Slices from `std/str` functions point into their argument.
- An arena frees everything at once:
  `a := arena.new(); defer a.deinit(); with a.allocator() { ... }` (`std/arena`).
- `buf: [64]u8 = ---` is uninitialized storage, for scratch buffers. It is allowed only
  for plain data (numbers, arrays and structs of them; not `bool`, optionals, slices,
  strings or pointers), and in generic code only with `where Plain(T)`. Otherwise fill
  an array: `[N]T(fill: x)`.

## Functions, generics and closures

```gamma
Point :: struct { x, y: i32 }

/// A function of the module that declares `Point`, so `p.moved(1, 2)` calls it.
moved :: fn(p: Point, dx, dy: i32) -> Point => Point(x: p.x + dx, y: p.y + dy)

grow :: fn(p: ^Point, by: i32 = 1) {
    p.x += by
    p.y += by
}

largest :: fn(T: type, xs: []const T) -> ?T where Ord(T) {
    best := xs.first() else return null
    for x in xs {
        if x > best { best = x }
    }
    return best
}

apply :: fn(xs: []i32, f: fn(x: i32) -> i32) {
    for i in 0..xs.len { xs[i] = f(xs[i]) }
}

main :: fn() needs Out {
    p := Point(x: 1, y: 2).moved(10, 0)
    grow(&p)
    grow(&p, by: 5)
    print("{}\n", p)
    xs := [_]i32(3, 9, 4)
    print("{} {}\n", largest(xs[..]), largest([_]string("b", "a")[..]))
    k := 10
    apply(xs[..], fn(x) => x * k)
    print("{}\n", xs)
}
```

```output
Point(x: 17, y: 8)
9 "b"
[30, 90, 40]
```

- Parameters are immutable; pass `^T` (`&x` at the call) to let a callee modify.
  Defaults and named arguments: `grow(&p, by: 5)`.
- Generic functions take type parameters first (`T: type`), constrained by a closed set
  of predicates after `where` (`Ord(T)`, `Int(T)`, `Float(T)`, ...). There are no traits
  or interfaces: pass behavior as a `fn` parameter, or a struct of `^fn` pointers.
  A type parameter that the arguments determine is left out, or written by name
  (`spawn(T: Job, ...)`), never positionally.
- `fn(x) => x * k` captures by reference and cannot escape (no storing or returning).

A generic type declares its parameters, which are always compile-time (`N: usize`); a
function marks a compile-time value parameter with `::` (`N :: usize`). Functions on a
generic type take the type's parameters first, so `s.push(x)` works as a method:

```gamma
Stack :: struct(T: type, N: usize) {
    items: [N]T
    len: usize = 0
}

/// `T` comes from `fill`; `N` does not, so it is passed by name or position.
stack :: fn(T: type, N :: usize, fill: T) -> Stack(T, N) => Stack(T, N)(items: [N]T(fill: fill))

push :: fn(T: type, N :: usize, s: ^Stack(T, N), x: T) -> bool {
    if s.len is N { return false }
    s.items[s.len] = x
    s.len += 1
    return true
}

main :: fn() needs Out {
    s := stack(N: 2, fill: "")
    print("{} {} {}\n", s.push("a"), s.push("b"), s.push("c"))
    print("{} {}\n", s.items, s.len)
    t := Stack(i32, 3)(items: [3]i32(fill: 0))
    _ = t.push(7)
    print("{}\n", t.items[..t.len])
}
```

```output
true true false
["a", "b"] 2
[7]
```

## Effects and iteration

```gamma
Log :: effect {
    log: fn(msg: string)
}

connect :: fn(host: string) -> bool needs Log {
    Log.log("connecting")
    return host.len > 0
}

// An iterator is a function that yields; `for` handles its `Yield`.
evens :: fn(limit: u32) needs Yield(u32) {
    for i in 0..limit {
        if i % 2 is 0 { yield(i) }
    }
}

main :: fn() -> AllocError!() needs Alloc + Out {
    lines := 0
    counting :: handler Log {
        log(msg) => { lines += 1 }
    }
    ok := with counting { connect("example.org") }
    printing :: handler Log {
        log(msg) => print("[log] {}\n", msg)
    }
    _ = with printing { connect("") }
    print("{} {}\n", ok, lines)
    for e in evens(7) { print("{} ", e) }
    xs := try collect(evens(5))
    defer xs.deinit()
    print("\n{}\n", xs.items)
}
```

```output
[log] connecting
true 1
0 2 4 6 
[0, 2, 4]
```

- The **ambient effects** are `Out`, `Err`, `In`, `Alloc`, `Fs`, `Net`, `Clock`, `Rand`,
  `Env`, `Proc`; `main` and tests get default handlers (tests get fakes: in-memory files,
  a fake clock, captured output). `Sys` marks unchecked low-level operations.
- An operation is `fn` (returns), `esc` (may exit the `with`: early exit, runs `defer`)
  or `ctl` (may suspend: fibers, §14).
- Iterators in the core library: `range`, `each`, `enumerate`, `reversed`, `zip`,
  `bytes`, `runes`; `collect(it)`, `count(it)`, `nth(it, n)`. `break` stops an iterator
  and runs its cleanup. `str.lines`, `str.split`, `str.fields`, `fs.entries` are
  iterators too.
- A function generic over effects takes the effect set of its `fn` parameter (§12.8).

## Fibers and channels

Concurrent tasks on one thread come from `std/fiber` (a round-robin scheduler) and
`std/fiber/channel`; §14 defines the mechanism underneath. Each task, and the code under
the `with`, needs a stack of its own.

```gamma
fiber :: import "std/fiber"
chan :: import "std/fiber/channel"

Consumer :: struct {
    ch: ^chan.Channel(u32)
    total: u32 = 0
}

produce :: fn(ch: ^chan.Channel(u32)) needs fiber.Sched {
    for i in 1..=10 { _ = ch.send(u32(i)) }
    ch.close()
}

consume :: fn(c: ^Consumer) needs fiber.Sched {
    while x := c.ch.recv() {
        c.total += x
        fiber.Sched.yield_now()
    }
}

STACK :: 64 * 1024

main :: fn() -> AllocError!() needs Alloc + Out {
    ch := try chan.channel(u32, 2)
    defer ch.deinit()
    a := Consumer(ch: &ch)
    b := Consumer(ch: &ch)
    stacks := try make(u8, 4 * STACK)
    defer free(stacks)
    s := fiber.scheduler()
    defer s.deinit()
    with &s on stacks[0..STACK] {
        fiber.spawn(produce, &ch, stacks[STACK..2 * STACK])
        fiber.spawn(consume, &a, stacks[2 * STACK..3 * STACK])
        fiber.spawn(consume, &b, stacks[3 * STACK..])
        fiber.Sched.join()
    }
    print("{}\n", a.total + b.total)
}
```

```output
55
```

- `spawn(f, &arg, stack)` starts a task calling `f(&arg)`: one pointer argument, whose
  type is inferred. The `with` body ends with `fiber.Sched.join()`, which returns when
  every task has ended. Arguments and stacks must outlive their tasks.
- Tasks take turns only at `yield_now`, channel `send`/`recv`, `fiber.sleep` and the
  like. Tasks that perform other effects need them in the scheduler:
  `fiber.scheduler(Out)` and `needs fiber.Sched(Out) + Out`. `gamma doc std/fiber` has
  the rest; OS threads are `std/thread`.

## Calling C

```gamma test
c :: import "std/c"

libc :: foreign "c" {
    strlen :: fn(s: cstring) -> usize needs not // `needs not`: callable without `Sys`
    qsort :: fn(base: rawptr, n, size: usize, cmp: ^fn(a, b: rawptr) -> c.c_int)
}

compare_i32 :: fn(a, b: rawptr) -> c.c_int {
    x := a.cast(^const i32)^
    y := b.cast(^const i32)^
    return if x < y { -1 } else if x > y { 1 } else { 0 }
}

#export("gamma_square")
square :: fn(x: c.c_int) -> c.c_int => x * x

sort_i32 :: fn(xs: []i32) needs Sys {
    libc.qsort(xs.ptr.cast(rawptr), xs.len, @size_of(i32), compare_i32)
}

test "C sorts and measures" {
    xs := [_]i32(3, -1, 2)
    sort_i32(xs[..])
    expect_eq(xs, [_]i32(-1, 2, 3))
    expect_eq(libc.strlen(c"abc"), 3)
    expect_eq(square(4), 16)
}
```

- A `foreign "c"` block declares C functions; calling one performs `Sys` (the edge of the
  checked model, which no handler replaces) unless it is declared `needs not`. `main`
  and tests may perform `Sys`.
- C types: `std/c` (`c.c_int`, `c.c_long`, ...), `cstring` with literals `c"..."`, `rawptr`
  for `void *` (`p.cast(^T)` and back), `xs.ptr` for a slice's address. A `^fn` with an
  empty effect set is a C function pointer; `#export("name")` gives a function a C symbol.
- Foreign calls run only through the C back end (`gamma run`, `build`, `test`), not
  `--backend=interp`. §19 has linking, layout attributes and the rest.

## Modules, tests and the library

- A module is a directory of `.gm` files sharing one namespace, or one file. Import with
  a path: `util :: import "./util"`, `fs :: import "std/fs"`. Names are private unless
  `pub`. Top-level declarations may appear in any order. `///` documents a declaration,
  `//!` a module.
- Tests live beside the code and run with `gamma test`:

```gamma test
str :: import "std/str"

initials :: fn(name: string, buf: []u8) -> string {
    n: usize = 0
    for w in str.fields(name) {
        buf[n] = w[0]
        n += 1
    }
    return buf[0..n]
}

test "initials of a name" {
    buf: [8]u8 = ---
    expect_eq(initials("Ada King Lovelace", buf[..]), "AKL")
    expect(initials("", buf[..]).len is 0)
    n := ok(str.parse_int(u32, "12"))
    expect_eq(n, 12)
}
```

  `expect(cond)`, `expect_eq(actual, expected)`, `ok(result)` (fails the test on an
  error). Tests run on the test handlers, so a leak fails the test.
- Library: the core library is always visible (`print`, `List`, iterators, allocation,
  the methods of numbers, slices and strings: `sort`,
  `sort_by(fn(a, b: ^const T) -> bool => a.n > b.n)`, `index_of`, `starts_with`, `min`, ...).
  `<` and the other comparisons order strings and slices element by element. Everything else is imported from `std/`: `str` (trim, split, find,
  parse_int, format, join), `fs`, `io` (stdin: `io.reader().next_line()`), `path`,
  `collections/hash_map`, `arena`, `cli`, `json`, `time`, `process`, `thread`, `log`,
  `math`. `gamma doc std/MODULE` prints a module's API with documentation.
- `main` may return `()`, `u8` (the exit status) or `E!()`. `Env.args()` is the command
  line, starting with the program's name: the first argument is `Env.args()[1]`, or
  `Env.args().get(1)` (`?string`).

## Where to read more

- `gamma spec` lists the specification; the chapters most worth reading first are §4
  (bindings), §7 (expressions), §10 (optionals and results), §12 (effects) and §15
  (memory).
- `gamma spec --search "minimum value"` finds a rule by its words: the best lines first,
  those with every word (in any order, as the start of longer words, or as a common
  synonym: minimum finds smallest), else the closest ones. A query with symbols
  (`--search "args:"`) is matched exactly. `gamma spec 21.3` lists the built-in methods.
- Outside the tool, the Gamma repository's `docs/guide/` is the tutorial, with pages for C,
  Rust and Zig programmers listing the habits that do not carry over.
