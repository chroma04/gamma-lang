# Gamma primer

A terse briefing for writing Gamma: the rules that differ from other languages, the
everyday idioms, and the tool. It leaves out what is rare; look that up:

- `gamma spec 10.2` prints §10.2 of the normative [specification](../gamma-spec.md).
  Diagnostics cite their rules this way.
- `gamma spec --search "minimum value"` finds a rule by its words. Results come best first:
  lines with every word (as a word start, or a common synonym), else the closest lines. A
  query with symbols (`"args:"`) is matched exactly.
- `gamma doc std/fiber` prints a module's API and docs, whose examples are tested;
  `gamma doc --brief std/fiber` only its signatures, each with one line of doc.

Gamma is a systems language meant to replace C: C layout, no GC, no hidden allocation.
**Everything a function depends on is in its signature:** failure in `E!T`, absence in
`?T`, and context (allocation, I/O, clock, randomness, early exit, coroutines) in the
**effects** after `needs`. Callers supply context with **handlers**.

## Tool

```text
gamma check PATH                 type-check (fast; after every edit)
gamma run FILE [ARGS]            via C; --backend=interp needs no C compiler (no C calls)
gamma test PATH [--filter=TEXT]  run `test` declarations
gamma fmt PATH | fmt --check PATH
gamma fix PATH                   apply the fixes diagnostics suggest
gamma lint PATH
gamma build FILE [-o EXE] [--mode=debug|checked|safe|fast]
gamma doc std/str                module API with docs
gamma spec [12.3 | --toc 12 | --search WORDS]
gamma new DIR                    package: gamma.toml, main.gm
```

`--diag-format=short` gives one line per diagnostic, `--diag-format=json` one JSON object
per line (its `spec` field lists the cited sections). A program is a `.gm` file or a directory (a module); `main` is the entry point.

## Rules that differ (each is a compile error)

- **`is` / `is not`** for equality. Logic is `and`, `or`, `not`; there is no `==`, `!=`,
  `&&`, `||` or `!x`. `is` compares strings and slices by contents, structs by field.
  Mixing `and` with `or` needs parentheses. Comparisons do not chain.
- **Bindings:** `x :: e` is immutable, `x := e` mutable; with a type, `x: T = e` (mutable)
  or `x: T : e`. **No shadowing** of any local or parameter in scope (also in nested blocks
  and patterns): pick a new name.
- **No implicit numeric conversion, no `as`.**
  - `T(x)` converts only when every value fits: `i64(an_i32)`.
  - Otherwise choose what happens: `x.to(u8)` (traps if it does not fit), `x.wrap(u8)`
    (low bits), `x.checked(u8)` (gives `?u8`), `x.sat(u8)`. Int to float is `n.to(f64)`.
  - `usize` is not `u64`. Literals take the type the context needs.
  - Limits are members: `u8.max`, `i64.min`; for `usize`, `isize` and type parameters,
    `@min_value(T)` and `@max_value(T)`.
- **Overflow traps** (Debug and Checked builds).
  - `+%` wraps, `+|` saturates, `+?` gives `null` on overflow; the same for `-`, `*`, `<<`.
  - `/` and `%` have no such forms: dividing by 0 or `T.min / -1` traps, so test
    first.
  - XOR is `~`; `^` is the pointer sigil.
- **An unused result is an error**: discard with `_ = f()`. Unused variables are only
  lint warnings.
- **Effects must be declared:** `fn() needs Alloc + Out`. Operations are qualified
  (`Clock.now()`, `Fs.open(…)`, `Env.args()`); only `yield` is bare. `print`/`eprint` are
  functions.
- **Structs are built by name:** `Point(x: 1, y: 2)`, or `(x: 1, y: 2)` where a `Point`
  is expected. `S(x)` with one positional argument is an error; `S(..x)` spreads `x`.
- **Methods:** `e.f(args)` finds a field, a built-in method, or a function `f` in the
  module that declares `e`'s type whose first parameter takes `T`, `^T` or `^const T`.
  `e` is passed as `&e`, `e` or `e^` as needed. Any other function goes through its
  module: `str.trim(s)`, not `s.trim()`. `len` is a field: `s.len`.
- **Nothing implicit:** no destructors (use `defer`), no hidden allocation (an allocating
  call is fallible and needs `Alloc`).
- Newlines are whitespace. `;` sequences: `a; b` runs `a`, then gives `b`, so a block's
  last element (without `;`) is its value, a function's included. `,` separates list
  items: arguments, fields, variants, `match` arms; a trailing `,` is allowed. An element
  that begins with `if`, `match`, `while`, `for`, `with` or `{` ends at its `}` and needs
  no `;`. `=> expr` is a one-expression body.
- There is no string `+`/`++`: use `str.format` or `list(u8)` plus `.write`.

## Types

```text
i8…i128 u8…u128 iN uN isize usize; f16 f32 f64; bool (not an integer)
string          []const u8: UTF-8, pointer + length, no NUL; 'a' is a u8; c"x" a cstring
[N]T [_]T(a,b)  array value (copies, never decays); [N]T(..x) fills
[]T []const T   slice: a[i..j] a[i..] a[..]; bounds-checked
^T ^const T     pointer, never null: &x, p^, p.f
?T              optional: value or null
E!T             result: T or error E
(A, B)          tuple: t.0; struct { x: A } anonymous struct: (x: a), s.x
S :: struct { a: i32, b: u8 = 0 }
E :: enum { A, B(u32) }       tagged; .B(1) where the type is known; enum u8 { … } sets the tag
U :: union { i: u32, f: f32 } untagged (C union)
fn(x: i32) -> i32 / ^fn(...)  function parameter (may capture) / function pointer
0..n 0..=n      ranges; x in 'a'..='z' tests membership
```

## Basics

```gamma
Shape :: enum {
    Circle(f64),
    Rect(w: f64, h: f64),
    Empty,
}

area :: fn(s: Shape) -> f64 => match s {
    .Circle(r) => 3.14159 * r * r,
    .Rect(w, h) => w * h,
    .Empty => 0,
}

grade :: fn(n: u32) -> string => match n {
    0..=49 => "low",
    50..=79 => "mid",
    _ => "high",
}

main :: fn() needs Out {
    shapes := [_]Shape(.Circle(1), .Rect(w: 2, h: 3), .Empty);
    total := 0.0;
    for s in shapes { total += area(s) }
    print("{} {}\n", shapes[1], total);
    xs := [_]u32(12, 55, 91, 70);
    best: ?u32 = null;
    for i, x in enumerate(xs) {
        if x > 90 { continue }
        print("{} {} {}\n", i, x, grade(x));
        if b? := best {
            if x > b { best = x }
        } else {
            best = x
        }
    }
    n: u32 = 0;
    outer: for a in 0..10 {
        for b in 0..10 {
            if a * b > 20 { break outer }
            n += 1
        }
    }
    print("best {} n {}\n", best, n)
}
```

```output
.Rect(w: 2, h: 3) 9.14159
0 12 low
1 55 mid
3 70 mid
best 70 n 37
```

`match` is exhaustive. Arms can bind (`.B(v)`), match ranges, take guards
(`x where x > 3 =>`) and use `_`; `p1 => p2 => body` shares a body. `print` formats `{}` and adds no newline. `defer` runs on
every exit from the block; `errdefer` only when the function returns an error. Imports
are bindings: `str :: import "std/str"`, then `str.trim(s)`.

## Optionals and errors

```gamma
str :: import "std/str"

ParseError :: enum { Empty, BadDigit(usize), TooBig }

parse_u8 :: fn(s: string) -> ParseError!u8 {
    if s.len is 0 { return !.Empty }
    n: u8 = 0;
    for i, c in enumerate(s) {
        if c not in '0'..='9' { return !.BadDigit(i) }
        n = n *? 10 +? (c - '0') or return !.TooBig
    }
    return n
}

sum :: fn(texts: []const string) -> ParseError!u32 {
    total: u32 = 0;
    for t in texts { total += try parse_u8(t) }
    return total
}

main :: fn() needs Out {
    for text in ("42", "", "4x", "300") {
        match parse_u8(text) {
            !.Empty => print("empty\n"),
            !.BadDigit(at) => print("bad digit at {}\n", at),
            !.TooBig => print("too big\n"),
            n! => print("{}\n", n),
        }
    }
    print("{}\n", sum([_]string("1", "2")) or 0);
    if !e := sum([_]string("1", "x")) { print("failed: {}\n", e) }
    if i? := str.find("hello", "l") { print("found at {}\n", i) }
    print("{}\n", str.find("hello", "z") or 99)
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
99
```

```text
return !.TooBig / return v    fail / succeed
try x                         unwrap, or return the error (lifted into a wider enum)
x or d, x or e => d           unwrap or d (lazy; d may be return/continue/break)
x and v => d                  d with the value, or x's null/error (one level deep)
if v? := x {}, while v! := f() bind if present / successful
if !e := x {}                 bind the error
x? / x!                       unwrap ?T / E!T, or TRAP (not propagation)
```

Errors are usually enums. Combine them in one (`enum { Io(IoError), Parse(ParseError) }`)
and `try` lifts each into it. There are no exceptions. `trap("msg")` ends the program.
To abort a whole operation, use an `esc` effect operation (§12.2).

## Memory

```gamma
hm :: import "std/collections/hash_map"
str :: import "std/str"

main :: fn() needs Alloc + Out {
    names := list(string);
    defer names.deinit();
    names.push("grace");
    names.extend([_]string("ada", "alan"));
    names.sort();
    print("{} {}\n", names.len, names.items);

    counts := hm.hash_map(string, u32);
    defer counts.deinit();
    for w in str.fields("a b a c a") {
        e := counts.entry(w, 0);
        e.value^ += 1
    }
    print("a={} z={}\n", counts.get("a"), counts.get("z"));

    msg := str.format("{}-{}", "x", 42);
    defer free(msg);
    buf := make(u8, 4);
    defer free(buf);
    buf.fill('.');
    print("{} {}\n", msg, buf)
}
```

```output
3 ["ada", "alan", "grace"]
a=3 z=null
x-42 ....
```

- Allocation is the `Alloc` effect: the system heap in `main`, a leak-checking heap in
  tests.
  - One value: `new(v)` / `destroy(p)`. Slices: `make(T, n)` / `free(s)`.
  - Growable: `list(T)`. It embeds its slice `.items` (`using`), so `l[i]`, `l.len`,
    `l[a..b]`, `for x in l` and slice methods work on it, and it passes for a slice. It
    has `push`, `extend`, `pop`, `insert`, `remove`, `truncate`, `deinit`.
- Allocating calls return plain values. Running out of memory performs `Alloc.exhausted`:
  it traps by default; `out_of_memory(fn() { … })` recovers (§15.2).
- Values copy bitwise and own nothing. Put `defer x.deinit()` right after acquiring.
  `std/str` results point into their argument.
- A pointer or slice into freed memory or an ended local is dead: overwrite it or read
  its `len`, nothing else. A use that is certain within one function is a compile error
  (§15.6), such as returning what a `defer free` frees.
- `#invalidates(l)` on a function: a call may free or move what `l` owns (`push`,
  `deinit`); `#tied(m)`: the result points into it (`get_ptr`). Pointers into a list die
  at a `push`; take them again after it (§15.7).
- Arena: `a := arena.new(); defer a.deinit(); with a.allocator() { … }`.
- `buf: [64]u8 = ---` is uninitialized. It is allowed only for plain data (numbers and
  arrays/structs of them; not bool, optionals, slices or pointers), and in generic code
  only `where Plain(T)`. Otherwise write `[N]T(..x)`.

## Functions and generics

```gamma
Point :: struct { x, y: i32 }

/// In the module that declares `Point`, so `p.moved(1, 2)` calls it.
moved :: fn(p: Point, dx, dy: i32) -> Point => Point(x: p.x + dx, y: p.y + dy)

grow :: fn(p: ^Point, by: i32 = 1) {
    p.x += by;
    p.y += by
}

largest :: fn(T: type, xs: []const T) -> ?T where Ord(T) {
    best := xs.first() or return null;
    for x in xs {
        if x > best { best = x }
    }
    return best
}

apply :: fn(xs: []i32, f: fn(x: i32) -> i32) {
    for i in 0..xs.len { xs[i] = f(xs[i]) }
}

Stack :: struct(T: type, N: usize) {
    items: [N]T,
    len: usize = 0,
}

push :: fn(T: type, const N: usize, s: ^Stack(T, N), x: T) -> bool {
    if s.len is N { return false }
    s.items[s.len] = x;
    s.len += 1;
    return true
}

main :: fn() needs Out {
    p := Point(x: 1, y: 2).moved(10, 0);
    grow(&p, by: 5);
    xs := [_]i32(3, 9, 4);
    print("{} {} {}\n", p, largest(xs[..]), largest([_]string("b", "a")[..]));
    k := 10;
    apply(xs[..], fn(x) => x * k);
    s := Stack(string, 2)(items: [2]string(..""));
    print("{} {} {} {}\n", xs, s.push("a"), s.push("b"), s.push("c"))
}
```

```output
Point(x: 16, y: 7) 9 "b"
[30, 90, 40] true true false
```

- Parameters are immutable. To let a callee modify, pass `^T` (`&x` at the call).
- Defaults and named arguments: `grow(&p, by: 5)`.
- Generics:
  - Type parameters come first (`T: type`) and are constrained by closed predicates
    after `where` (`Ord(T)`, `Int(T)`, `Float(T)`, `Plain(T)`, …).
  - There are no traits or interfaces: pass a `fn` parameter, or a struct of `^fn`.
  - A type parameter the arguments determine is omitted or named (`T: u8`), never
    positional.
- A generic type's parameters are compile-time: `N: usize`. A function marks one with
  `const`: `const N: usize`. Functions on `Stack(T, N)` take `T` and `N` first, so methods work.
  A type function names a type shape: `Grid :: fn(T: type, N: usize) -> type => [N][N]T`.
- `fn(x) => x * k` captures by reference and cannot escape.

## Effects and iteration

```gamma
Log :: effect {
    log: fn(msg: string),
}

connect :: fn(host: string) -> bool needs Log {
    Log.log("connecting");
    return host.len > 0
}

// An iterator is a function that yields; `for` handles its `Yield`.
evens :: fn(limit: u32) needs Yield(u32) {
    for i in 0..limit {
        if i % 2 is 0 { yield(i) }
    }
}

main :: fn() needs Alloc + Out {
    lines := 0;
    counting :: handler Log {
        log(msg) => { lines += 1 }
    };
    ok := with counting { connect("example.org") };
    printing :: handler Log {
        log(msg) => print("[log] {}\n", msg),
    };
    _ = with printing { connect("") };
    print("{} {}\n", ok, lines);
    for e in evens(7) { print("{} ", e) }
    xs := collect(evens(5));
    defer xs.deinit();
    print("\n{}\n", xs.items)
}
```

```output
[log] connecting
true 1
0 2 4 6 
[0, 2, 4]
```

- The ambient effects are `Out Err In Alloc Fs Net Clock Rand Env Proc`. `main` and tests
  get default handlers; tests get fakes (in-memory files, a fake clock, captured output).
  `Sys` marks unchecked low-level operations, such as C calls.
- An operation is `fn` (returns), `esc` (may leave the `with`, running `defer`s) or `ctl`
  (may suspend; §14). A `fn` operation may declare a constant default result
  (`terminal: fn() -> ?TermSize = null`); handlers may then omit its clause.
- `Out.terminal()`, `Err.terminal()`, `In.terminal()`: `?TermSize` (columns, rows), `null`
  when the stream is a file, a pipe or captured.
- Core iterators: `range each enumerate reversed zip bytes runes`. Consumers:
  `collect(it)`, `count(it)`, `nth(it, n)`. `break` stops an iterator and runs its
  cleanup. `str.lines`, `str.split`, `str.fields`, `fs.entries` are iterators.
- Fibers: see `gamma doc std/fiber` and `std/fiber/channel`.
  - Each task, and the code under `with &s on stack`, needs its own stack.
  - `fiber.spawn(f, &arg, stack)` starts a task; the `with` body ends with
    `fiber.Sched.join()`.
  - Tasks that print need `fiber.scheduler(Out)` and `needs fiber.Sched(Out) + Out`;
    bare `fiber.Sched` is for tasks with no other effects.
- OS threads: `std/thread`.
- C: see §19. A `foreign "c" { f :: fn(...) }` block declares C functions; calling one
  performs `Sys` unless declared `needs not`. C types and helpers:
  - `std/c` (`c.c_int`), `cstring`, `rawptr` (`p.cast(^T)`), `xs.ptr`;
  - `#export("name")` gives a function a C symbol.
  C calls run through the C back end (`gamma run`, `test`, `build`; tests and `main` may
  perform `Sys`), not `--backend=interp`.

## Modules, tests, library

- A module is one file, or a directory of `.gm` files sharing a namespace. Import by
  path: `util :: import "./util"`, `fs :: import "std/fs"`.
- Names are private unless `pub`. Declarations may appear in any order. `///` documents a
  declaration, `//!` a module.
- Tests sit beside the code: `test "name" { expect(c); expect_eq(got, want); v := ok(r) }`.
  A leak fails a test.

```gamma test
str :: import "std/str"

test "parse and split" {
    expect_eq(ok(str.parse_int(u32, "12")), 12);
    parts := collect(str.split("a,b", ","));
    defer parts.deinit();
    expect_eq(parts.items, [_]string("a", "b")[..])
}
```

- The core library is always visible: `print`, `List`, iterators, allocation, and the
  methods of numbers, slices and strings (`sort`, `index_of`, `starts_with`, `min`, …).
  - `sort_by(fn(a, b: ^const T) -> bool => a.n > b.n)` sorts with a comparison.
  - `<` orders strings and slices element by element.
- Everything else is in `std/`:
  - `str`: trim, split, find, parse_int, format, join.
  - `fs`, `path`, `collections/hash_map`, `arena`, `cli`, `json`, `csv`, `time`,
    `process`, `log`, `math`, `stats`, `url`, `http` (HTTP/1.1, no TLS), `term`.
  - `io`: stdin lines via `r := io.reader()` then `try r.next_line()`.
- `main` returns `()`, `u8` (the exit status) or `E!()`. `Env.args()[0]` is the program
  name; the first argument is `Env.args().get(1)` (a `?string`).
