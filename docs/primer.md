# Gamma primer (agent reference)

Compact syntax, semantics, and tooling reference for coding agents writing Gamma.
For full rules, look up any `§N.M` citation: `gamma spec 10.2`, `gamma spec --search WORDS`,
`gamma spec --toc 12`, `gamma doc [--brief] std/MODULE`.

## CLI & Loop

```text
gamma check PATH [--diag-format=short|json]     type-check fast after every edit
gamma run [--backend=interp|c|native] FILE [ARGS]
                                                run (interp needs no cc, no C FFI; native:
                                                x86-64 and AArch64 Linux, the default for
                                                debug builds on x86-64); options after FILE go
                                                to the program
gamma test PATH [--filter=TEXT] [--all] [-j 0]  run `test` decls (leak-checked)
gamma test PATH --backend=interp --seed=N      vary thread schedules, cut reads short
gamma build FILE [-o EXE] [--mode=debug|checked|safe|fast]
gamma fmt [--check] PATH... | gamma lint PATH | gamma fix PATH
gamma doc [--brief] std/MODULE                  std API (tested examples)
gamma spec [N.M | --toc N | --search WORDS]     normative spec lookup
gamma new DIR                                   scaffold gamma.toml + main.gm
```

Entry point is `main` returning `()`, `u8` (exit code), or `E!()`. `Env.args()[0]` is program
name; first arg is `Env.args().get(1)` (`?string`). Modules are `.gm` files or directories of
`.gm` files sharing a namespace. Names are private unless `pub`; declarations are order-independent.

## Non-Negotiable Traps (Compile Errors)

- **Operators:** `is` / `is not` (structural equality for strings, slices, structs), `and`, `or`,
  `not`. No `==`, `!=`, `&&`, `||`, `!x`. Mixing `and` with `or` requires parens. No chained
  comparisons. Bitwise XOR is `~` (`^` is pointer sigil).
- **Bindings & no shadowing:** `x :: e` / `x: T : e` (immutable), `x := e` / `x: T = e` (mutable).
  **Zero shadowing** of any local or param in scope (including nested blocks, loops, patterns).
- **No `as`, no implicit numeric conversions:** `T(x)` only when lossless (`i64(n_i32)`).
  Narrowing/float-int requires `x.to(T)` (traps on overflow), `x.wrap(T)`, `x.checked(T)` (`?T`),
  `x.sat(T)`. `usize` != `u64`. Limits: `u8.max`, `i64.min`; generic/pointer-sized: `@min_value(T)`,
  `@max_value(T)`. Enum to tag: `u8(e)`; integer to simple enum: `?E(n)` (`null` if not a tag).
  Parenthesize non-name types: `(^fn() -> i32)(f)`, `(struct { a: i32 })(a: 1)`.
- **Overflow traps** (Debug/Checked): use `+%` (wrap), `+|` (sat), `+?` (`?T`) for `+ - * <<`.
  `/` and `%` have no overflow variants — guard divisor `!= 0` and `min / -1`.
- **Unused values:** discarding any non-unit expression is a compile error; write `_ = f()`.
- **Comments:** `//` only (`///` documents a declaration); no `/* */`.
- **Raw strings:** `` `C:\dir` `` on one line only. Text of several lines starts each line with `\\`
  (indent freely); every line ends in `\n`, the last too. Put the `;`, `,` or `)` after it on the
  next line: on the same line it is text.
- **No string `+`/`++`:** use `str.format(...)` or `list(u8)` + `.write(...)`.
- **Struct construction:** always named `Point(x: 1, y: 2)` or `(x: 1, y: 2)` when type is known.
  Single positional `S(x)` is an error; `S(..x)` spreads.
- **Closures only go down:** an `fn(…)` value cannot be stored, returned, given by `break` or
  `with`, returned by an operation, passed to a `ctl` operation, or be a type argument
  (`Yield(fn() -> i32)`); use `^fn`. `cast` of a `^fn` may add effects, never drop them.
- **Method lookup:** `e.f(args)` resolves ONLY fields, builtins, or functions in `e`'s type's
  declaring module whose first param is `T`/`^T`/`^const T` (auto `&`/`^`). External functions use
  `mod.f(e)` (`str.trim(s)`, never `s.trim()`). `s.len` is a field.
- **Semicolons & blocks:** `;` sequences expressions; last expr without `;` is the block/fn value.
  Elements starting with `if`/`match`/`while`/`for`/`with`/`{` need no trailing `;`. `=> expr` is
  a single-expression body (`if c => a else b`, `while c => e`, `for x in xs => e`, `with h => e`).
- **Short forms (lint-enforced):** a body's last element is its value, so `return` is for early
  exits only; `=> e` for a one-expression function body or a one-line `if` giving a value;
  `x or d` / `x and v => f(v)` rather than `if v? = x { … } else { … }`; `X: u32 : 5` rather
  than `X :: u32(5)`. `gamma lint --fix` rewrites the long forms.
- **Bind or leave:** `.Tag(v) = x else return d;`, `v? = x else continue;` (`=`, not `:=`, as in `if v? = x`;
  refutable pattern; the names are immutable; `else` must leave). `v := x or return d` when `x` is `?T`/`E!T`.
- **Params immutable:** pass `^T` (`&x` at call) to mutate. Binding conditions (`if v? = x`,
  `if v! = x`, `if !e = x`, `if .Tag(v) = x`) cannot be parenthesized.
- **Nothing implicit:** no destructors (`defer`/`errdefer`), no hidden allocation, no exceptions,
  no traits/interfaces (pass a `fn` param or vtable struct of `^fn`).

## Types, Optionals, Errors

```text
Scalars     i8..i128 u8..u128 iN uN isize usize; f16 f32 f64; bool (not int)
Text        string ([]const u8, UTF-8, no NUL); 'a' is u8; c"x" is cstring
            {} writes bytes as text, {:d} / {:02x} as numbers ([1, 2] / [01, 02])
Arrays/SIMD [N]T  [_]T(a, b)  [N]T(..fill)  (value, never decays); #simd [N]T
Slices/Ptrs []T []const T (a[i..j] a[i..] a[..]); ^T ^const T (non-null: &x p^ p.f); [^]T; rawptr
Composites  (A, B) (t.0); struct { a: i32, b: u8 = 0 }; enum { A, B(u32) } (.B(1)); union { ... }
Functions   fn(x: i32) -> i32 (non-escaping closure) | ^fn(x: i32) -> i32 (fn ptr)
Ranges      0..n  0..=n;  x in 'a'..='z'  |  match is exhaustive; p1 => p2 => body; x where c =>
Optionals   ?T (null or T):  x or d | x and v => d | if v? = x {} | x? (TRAPS if null!)
Results     E!T: return !.Err | try x (propagates & lifts into wider enum) | x or e => d |
                 if v! = x {} | if !e = x {} | x! (TRAPS if err!)
```

`never!T` cannot fail: `x! := r` needs no `else`, `match r { x! => … }` is exhaustive, `try r` lifts into
any error type (§5.17). Written lifts: `LoadError(e)` (payload or `..Spread`), and `F!U(r)` converts a
whole `E!T` when both sides convert losslessly (`u16!u16(r)` for `r: u8!u8`, §6.5); so does `?U(o)`
for `o: ?T`, and `?U(x)`/`F!U(x)` convert a plain `x` and wrap it. `trap("msg")` aborts. For structured non-local exit, use an `esc` effect op (§12.2).

## Memory & Lifetimes

- Allocation is the `Alloc` effect (system heap in `main`, leak-checked heap in `test`).
  - `new(v)` / `destroy(p)`; `make(T, n)` / `free(s)`; `list(T)` (embeds `.items` via `using`:
    `l[i]`, `l.len`, `for x in l`, `push`, `extend`, `pop`, `insert`, `remove`, `truncate`,
    `write`, `deinit`).
  - Arena: `a := arena.new(); defer a.deinit(); with &a { ... }` (`a.reset()` keeps peak chunk).
  - OOM performs `Alloc.exhausted` (traps by default; `out_of_memory(fn() { ... })` recovers, §15.2).
- Values copy bitwise; pair acquisitions with `defer x.deinit()` / `defer free(s)`. `std/str`
  slices borrow from their input.
- Dead-value check (§15.6–§15.7): reading/dereferencing a pointer/slice after `free`, scope exit,
  or `#invalidates(x)` (e.g. `list.push`) is a compile error; `#tied(x)` marks returned borrows.
- Constants have no addresses: `p.addr()` and `@hash` of pointers fail at compile time (§17.1).
  Prefer `s.index_of_ptr(p) -> ?usize` and `p.align_offset(align)` (on `[^]T`) to address arithmetic.
- `---` is an unspecified value of the expected type, plain data only (`where Plain(T)`;
  outside its module a struct with a private field is not plain, §5.19: `[4]?Thread(..null)`):
  `buf: [64]u8 = ---` (uninitialized storage), `x = ---`, `Buf(len: 0, data: ---)`, `u8(---)`.

## Generics & Compile-Time

- Type/const params come first: `fn(T: type, const N: usize, xs: []const T) -> ?T where Ord(T)`.
- Closed `where` predicates: `Eq`, `Ord`, `Int`, `Float`, `Plain`, `Num` (no user traits, §16.9).
- Inferred type params are omitted or named (`T: u8`), never positional.
- Compile-time values: ints, floats, `bool`, simple enums, arrays/tuples/structs of those, plain
  `#bits` structs, `string`, `^fn`. Generic struct params are compile-time (`Stack :: struct(T: type,
  N: usize) { ... }`, `Clamped :: struct(lo, hi: f32)`; `?Clamped(lo, hi)` in a `const lo, hi: f32`
  fn); field defaults may name them (`cap: usize = N`). In a generic body a compile-time argument
  may be computed from params (`Inner(N + 1)`, `f(n - 1)`, `Inner(@size_of(T))`, `app(add(N), x)`);
  recursion on one must reach a fixed point (`f(N -| 1)`, not `f(N - 1)`, §16.7). Type alias
  function: `Grid :: fn(T: type, N: usize) -> type => [N][N]T`.
- Compile-time branches & layout: `when @target.mode is .Safe { ... }`, `@size_of(T)`,
  `@align_of(T)`, `@offset_of(S, field)`, `@type_name(T)`.

## Effects, Iteration, Concurrency, C FFI

- Declare effects with `needs E1 + E2`. Qualify ops (`Clock.now()`, `Fs.open(...)`, `Env.args()`);
  only `yield` is bare. `print`/`eprint` are prelude functions (`needs Out`/`Err`).
- Ambient effects: `Out Err In Alloc Fs Net Clock Rand Env Proc` (faked in `test`). `Sys` gates
  unchecked/FFI ops. Op kinds: `fn` (resumes; may declare constant default), `esc` (may abort
  `with`, running `defer`s, §12.2), `ctl` (suspends/resumes, §14).
- Handlers: `h :: handler E { op(x) => ... }; with h { ... }` or `handler E for T { op(self, x) => ... }`.
- Iterators: functions with `needs Yield(T)` calling `yield(v)`; consumed by `for x in it()`,
  `collect(it)`, `count(it)`, `nth(it, n)`. `break` runs iterator `defer`s. Core iterators:
  `range`, `each`, `enumerate`, `reversed`, `zip`, `bytes`, `runes`.
- Concurrency: `std/thread` (OS threads, `thread.spawn`, `Mutex`, `thread.defaults`); `std/fiber`
  (cooperative tasks: `with &s on stack { ...; fiber.Sched.join() }`, `gamma doc std/fiber`).
- C FFI (§19): `foreign "c" { f :: fn(...) }` (adds `Sys` unless `needs not`; a dependency
  that uses either needs `foreign = true` in `gamma.toml`), `std/c`, `cstring`,
  `rawptr` (`p.cast(^T)`), `xs.ptr`, `#export("sym")`. Runs on C backend only.

## Core & Standard Library Map

- **Always in scope (core):** `print`, `eprint`, `List`/`list`, `new`/`destroy`/`make`/`free`,
  `trap`, `expect`/`expect_eq`/`ok`, core iterators, slice/string/int methods (`sort`,
  `sort_by(fn(a, b: ^const T) -> bool => ...)`, `index_of`, `starts_with`, `min`, `max`, `fill`).
  `<` compares strings and slices lexicographically.
- **`std/` modules** (`mod :: import "std/..."`, inspect with `gamma doc --brief std/...`):
  `str` (`trim`, `split`, `fields`, `lines`, `find`, `parse_int`, `format`, `join`),
  `io` (`reader().next_line()`, `read_to_list`), `fs`, `path`, `arena`,
  `collections/hash_map` (`hash_map`, `entry`, `get`, `put`), `thread`, `fiber`, `fiber/channel`,
  `process`, `cli`, `json`, `csv`, `regex`, `big`, `math`, `stats`, `time`, `url`, `http`, `log`,
  `term`, `testing` (`property`, `fail_each_allocation`), `c`.

## Verified Idioms

```gamma
str :: import "std/str"

Err :: enum { Empty, Bad(usize) }
Log :: effect { write: fn(msg: string) }

parse_u8 :: fn(s: string) -> Err!u8 {
    if s.len is 0 { return !.Empty }
    n: u8 = 0;
    for i, c in enumerate(s) {
        if c not in '0'..='9' { return !.Bad(i) }
        n = n *? 10 +? (c - '0') or return !.Bad(i)
    }
    n
}

evens :: fn(limit: u32) needs Yield(u32) {
    for i in 0..limit {
        if i % 2 is 0 { yield(i) }
    }
}

largest :: fn(T: type, xs: []const T) -> ?T where Ord(T) {
    best := xs.first() or return null;
    for x in xs {
        if x > best { best = x }
    }
    best
}

main :: fn() needs Alloc + Out {
    n := parse_u8("42") or 0;
    if !e = parse_u8("9x") { print("err={}\n", e) }
    xs := collect(evens(6));
    defer xs.deinit();
    seen := 0;
    h :: handler Log { write(msg) => { seen += msg.len } };
    with h { Log.write("ok") }
    print("n={} max={} seen={}\n", n, largest(xs.items), seen)
}
```

```output
err=.Bad(1)
n=42 max=4 seen=2
```

```gamma test
str :: import "std/str"

test "parse and split" {
    expect_eq(ok(str.parse_int(u32, "12")), 12);
    parts := collect(str.split("a,b", ","));
    defer parts.deinit();
    expect_eq(parts.items, [_]string("a", "b")[..])
}
```
