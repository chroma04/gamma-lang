# 2. Basics

[Contents](README.md) · [Previous: Getting started](01-getting-started.md) · [Next: Control flow](03-control-flow.md)

This chapter covers the everyday vocabulary of the language: how to name things, how literals get their types, what the numeric types are, and how operators behave. Gamma's operators look like C's, but the ones that C programmers routinely misread are compile errors here.

## Bindings

Every name is introduced by one of a small family of forms (§4.1 of the [specification][s4]):

| Form | Meaning |
| --- | --- |
| `x :: e` | immutable binding; the type comes from `e` |
| `x := e` | mutable variable; the type comes from `e` |
| `x: T : e` | immutable binding of type `T` |
| `x: T = e` | mutable variable of type `T` |
| `x: T = ---` | mutable variable of type `T`, its value deliberately unspecified |
| `(a, b) := e` | destructure a tuple |

The pattern is regular: `::` binds immutably and `:=` mutably, with the type from the value. To choose the type, write it between two parts: `x: T = e` is a mutable variable of type `T`, and `x: T : e` is an immutable binding of type `T`. Both convert `e` to `T` as an assignment would.

```gamma
demo :: fn() needs Out {
    greeting :: "hello";           // immutable, type string
    count := 0;                    // mutable; the type is inferred from use
    ratio: f32 = 0.5;              // mutable with an explicit type
    LIMIT: usize : 4096;           // immutable with an explicit type
    count += 1;
    print("{} {} {} {}\n", greeting, count, ratio, LIMIT)
}
```

At the top level only immutable bindings exist, and each initializer is evaluated at compile time ([chapter 11](11-compile-time.md)). Mutable variables live inside function bodies, where a `::` binding with a constant initializer is a local constant that compile-time expressions such as array lengths (`[N]u8`) may use. (The one exception, `#global`, is for C interop; see [chapter 14](14-interop.md).)

Immutability is what it says. A `::` binding cannot be assigned, its fields cannot be assigned, and `&x` gives a `^const T` rather than a `^T`. It is shallow with respect to pointers: if `p :: &v` and `v` is mutable, `p` itself cannot be rebound, but `p^ = 3` still works.

### Parameters are immutable

Function parameters are immutable bindings. If you want to modify a copy, say so:

```gamma
digits_in :: fn(n: u32) -> u32 {
    m := n;              // a mutable copy
    count: u32 = 0;
    while m > 0 {
        m /= 10;
        count += 1
    }
    count
}
```

### Reserved words

These 32 words are keywords everywhere and cannot name anything: `and` `break` `continue` `ctl` `defer` `effect` `else` `enum` `errdefer` `esc` `false` `fn` `for` `if` `import` `in` `is` `match` `not` `null` `or` `pub` `resume` `return` `struct` `true` `try` `union` `using` `when` `while` `with`. Note `esc`, `ctl` and `resume` among them, which come from effects (chapter 7). A few more words are keywords only in one place (`const`, `on`, `where`, `test`, `bench`, and `needs`, `handler` and `foreign`, which are keywords only where a signature's effects, a handler or a foreign block begins, so `needs := deps(x)` is an ordinary variable), and `type` and `cont` are reserved type names (§B.3).

### No shadowing

Within a function, a local may not reuse the name of another local or parameter that is in scope. Nested blocks do not get a fresh start:

```gamma error
bad :: fn(n: u32) -> u32 {
    n := n + 1;                    // error: `n` is already a parameter
    total := 0;
    for i in 0..n {
        total := total + 1         // error: `total` is already in scope
    }
    return 0
}
```

This removes a whole class of "which `x` did I mean?" bugs, and it is why you will see `m := n` above. The rule applies to function literals and handler literals nested inside the function, and to names bound by patterns (`for` variables, `match` arms, binding conditions). Sibling blocks are fine, because the first name's scope has ended:

```gamma
ok :: fn(xs: []const i32, ys: []const i32) -> i32 {
    total := 0;
    for x in xs { total += x }     // `x` goes out of scope with the loop
    for x in ys { total += x }     // so this `x` is a new binding
    total
}
```

A local *may* reuse a name from outside the function: a top-level name, an imported module's name or a predeclared name. It hides that name for its scope. The names of types are the exception: a local, parameter or pattern binding cannot be called `u8`, `string` or `Point` when those name types (nor like a type parameter of the function), and that includes every sized integer type, so `i1`, `u2` and `i24` are not available as variable names either. Otherwise `x: u2` could change meaning halfway through a function.

### Unspecified values: `---`

The literal `---` means "some value, I don't care which". Like `null`, it takes its type from where it stands, and `T(---)` states the type where nothing else does:

```gamma
Header :: struct { kind: u8, reserved: u32 }

demo :: fn() {
    buf: [256]u8 = ---;                       // to be filled in later
    h := Header(kind: 1, reserved: ---);
    h.reserved = ---;                         // no longer matters
    scratch := u8(---);
    _ = buf;
    _ = h;
    _ = scratch
}
```

The compiler may pick any value, and the cheapest choice for a variable is to leave its memory as it is, so `buf: [256]u8 = ---` is how you declare uninitialized storage.

`---` exists only for **plain-data** types: integers, floats, and arrays, tuples and structs made only of those. Reading one gives an unspecified value (until you assign it, perhaps a different one each time), but it is never undefined behavior. Types with invariants, such as `bool`, optionals, enums, pointers and slices, have no `---`, so you cannot produce an invalid value by forgetting to initialize. Nor does another module's struct with a private field, which may have an invariant too ([chapter 4](04-types.md#visibility-and-layout)). Debug builds fill `---` storage with `0xAA` bytes so mistakes stand out.

So a pointer or a slice that depends on a condition is chosen with an expression and bound once, rather than assigned later: `msg := if args.len is 0 => default_msg() else check(args[0])`, where a branch that cannot produce a value leaves through `return`.

### Destructuring

A function that returns a tuple is unpacked with several names on the left:

```gamma
divmod :: fn(n, d: u32) -> struct { q: u32, r: u32 } => (n / d, n % d)

use_it :: fn() -> u32 {
    (q, r) := divmod(17, 5);         // q is 3, r is 2
    (_, rest) := divmod(100, 7);     // `_` discards one element
    q + r + rest
}
```

The number of names must equal the number of elements. Individual names cannot be annotated; annotate the whole binding instead: `q, r: (u32, u32) = divmod(17, 5)`.

Assignment can also be multiple, which makes a swap trivial: `(a, b) = (b, a)`. All the right-hand values are computed before any store.

## Literals

### Integers

```gamma
decimal :: 1_000_000
hex     :: 0xFF
octal   :: 0o755
binary  :: 0b1010_0101
typed   :: 200u8           // suffixes: u8, i16, u128, usize, isize, ...
```

There is no octal-by-accident: a decimal literal may not have a leading `0` (`017` is an error). Underscores may separate digits. An integer literal has an exact, unbounded mathematical value, and it only gets a type when it is used.

A character literal such as `'a'` is also an *integer literal* whose value is the Unicode code point. Gamma has no character type; `'a'` is a number that you can use as a `u8` or a `rune` (an alias for `u32`) as long as it fits. As a `u8`, a character literal must be ASCII: `'é'` is U+00E9, which takes two bytes in UTF-8 text, so comparing a byte with it would never succeed and the compiler rejects it. Compare a decoded `rune` instead.

### Floats

Both sides of the `.` are required, which keeps `1..10` a range and `t.0` a field access:

```gamma
pi    :: 3.14159
small :: 1.5e-3
big   :: 2.5E10
f32v  :: 1.5f32
one   :: 1f32              // a float suffix makes a whole number a float
hexf  :: 0x1p4             // 16.0: hexadecimal floats use a binary exponent `p`
```

`1.` and `.5` are not float literals. In a hexadecimal literal `f` is a digit, so `0x1f32` is an integer.

### Strings

```gamma
plain   :: "tab\there, quote \" and newline\n"
unicode :: "caf\u{e9}"
raw     :: `C:\dir\file`          // no escapes
multi   ::
    \\first line
    \\second line               // this is text too
cstr :: c"for C functions"     // a cstring, NUL-terminated
```

A `string` is a `[]const u8` slice of UTF-8 bytes in read-only static memory. A regular string literal is *not* NUL-terminated; a `c"..."` literal is. A raw string in backticks ends on its line. Longer text starts every line with `\\`: the spaces before `\\` are not part of the string, and every line, the last one included, ends in a newline. A `;`, `,` or `)` after such a string goes on the next line. Adjacent literals are never concatenated, so a missing comma in a list of strings is an error rather than a silent bug.

### Literal inference

Untyped literals get their types by *inference over the whole function*, not from a default that is applied immediately. Each untyped literal gets a type variable that is unified with whatever the literal meets:

```gamma
sum_to :: fn(xs: []const u32) -> u32 {
    total := 0;               // becomes u32: it is returned as u32 and added to u32s
    for x in xs { total += x }
    total
}

index_demo :: fn(items: []const u8) -> usize {
    count := 0;               // usize: compared with items.len
    while count < items.len { count += 1 }
    other := 0;               // nothing constrains it: falls back to i32
    scale := 1.5;             // falls back to f64
    count + 0
}
```

If nothing constrains a literal, it falls back to `i32` (integers), `f64` (floats), or `usize` (anything that counts or positions: range bounds, array lengths, indexes, slice bounds and shift amounts). The order of statements does not matter. What never happens is a silent conversion: the variable gets exactly one type, and a literal that does not fit it is an error.

```gamma error
literals :: fn() {
    big: u8 = 256;          // error: 256 does not fit u8
    x: i32 = 3.0;           // error: a float literal never has an integer type
    y: f32 = 3              // fine: 3 converts exactly
}
```

### Untyped constants

An immutable binding with no type annotation whose initializer is built only from literals and other untyped constants is an *untyped constant*. It is computed exactly and re-typed at each use, as if you had pasted its value there:

```gamma
PAGE :: 4096
MASK :: PAGE - 1              // 4095
PI   :: 3.14159265358979323846
TAU  :: 2 * PI

mask_demo :: fn(addr: u64) -> u64 => addr & MASK    // MASK is u64 here
```

`x: u8 = PAGE` is a compile error, because 4096 does not fit. Give the type when you want a fixed one: `MAX: usize : 4096`.

## Numeric types

| Type | Meaning |
| --- | --- |
| `u1` ... `u128`, `i1` ... `i128` | fixed-width unsigned and signed (two's complement) integers |
| `usize`, `isize` | pointer-sized integers; **distinct** from every `uN`/`iN` |
| `f16`, `f32`, `f64` | IEEE 754 floating point |
| `bool` | `true` or `false`; not an integer |

Any width from 1 to 128 bits, such as `u3` or `i24`, makes protocol fields exact; there are no integer types wider than 128 bits. They are stored in whole bytes in memory (1, 2, 4, 8 or 16 bytes for widths up to 128 bits), with unspecified padding bits; bit-level packing is opt-in through `#bits` structs ([chapter 14](14-interop.md)). `usize` is deliberately not an alias of `u64`, so that code which is correct on a 64-bit target does not silently break on a 32-bit one.

The range of an integer type is available as `@min_value(T)` and `@max_value(T)`, constants of type `T`: `@max_value(u8)` is 255 and `@min_value(i16)` is -32768. They also work for a type parameter constrained with `Int(T)` (chapter 10). Integer types have no members, so the `i64.MAX` of other languages is an error that names the intrinsic, and `gamma fix` rewrites it.

**There are no implicit conversions between numeric types in expressions.** Binary operators need operands of the identical type. Lossless *widening* happens only at coercion sites: initialization, assignment, argument passing, return, and the like.

```gamma error
widen :: fn() -> u16 {
    a: u8 = 200;
    b: u16 = a;               // ok: coercion site, widening u8 -> u16
    c := a + b;               // error: u8 + u16, operand types differ
    d := u16(a) + b;          // ok: u16(a) is an explicit lossless conversion
    return d
}
```

The one other place where an operand widens is the right side of a compound assignment: with `total: u64` and `x: u32`, `total += x` is allowed, because every `u32` fits in a `u64` (the result always has the type of the variable on the left).

`T(x)` and the named lossy conversions (`to`, `wrap`, `checked`, `sat`, ...) are in [chapter 4](04-types.md).

## Operators

### Arithmetic and overflow flavors

`+ - * / %` and unary `-` work as in C on integers; `%` does not apply to floats. The difference is overflow. Plain `+ - *` and `<<` are **checked**: on overflow they trap in Debug and Checked builds, and give an unspecified (but valid) value in Fast builds. Overflow is never undefined behavior. When you actually want a different behavior, say which, by choosing a flavor:

| Form | Result type | On overflow |
| --- | --- | --- |
| `a + b` | `T` | checked (trap) |
| `a +% b` | `T` | wraps modulo 2^N |
| `a +\| b` | `T` | saturates at the type's min or max |
| `a +? b` | `?T` | `null` |

The same four flavors exist for `-`, `*` and `<<` (`-%`, `*|`, `<<?`, ...), and as compound assignments (`+%=`, `-|=`, ...; there is no `+?=`).

```gamma
overflow_demo :: fn() needs Out {
    x: u8 = 250;
    a := x +% 10;             // 4
    b := x +| 10;             // 255
    c := x +? 10;             // null, of type ?u8
    d := x +? 10 or 255;    // 255: the fallback type is u8
    print("{} {} {} {}\n", a, b, c, d)
}
```

The `?` flavors chain: an operand of `+?`, `-?` or `*?` may itself be optional, and the result is `null` if any step overflowed, so `x *? 2 +? 1 or 255` checks both steps.

Division and remainder truncate toward zero, and dividing by zero (or computing `MIN / -1`) **always traps, in every build mode**. There are no flavors of `/` or `%`. Float division follows IEEE 754 and does not trap.

### Shifts and bitwise operators

`a << n` and `a >> n` need `n` to be an unsigned integer of any width, and the amount must be less than the width of `a`. `>>` is arithmetic on signed types, logical on unsigned. Bitwise operators are `&`, `|`, `~` (binary `~` is exclusive-or, because `^` is the pointer sigil; unary `~` is complement).

```gamma
bit_demo :: fn(flags: u32, n: u32) -> u32 {
    low := flags & 0xff;
    has_bit := flags & (1 << n) is not 0;
    mask := (1 << n) - 1;
    if has_bit { return low ~ mask }
    low
}
```

Here `flags & (1 << n) is not 0` reads as `(flags & (1 << n)) is not 0`: bitwise operators bind tighter than comparisons, so the C bug `x & 1 == 0` does not exist.

> **Common mistake.** Gamma refuses to guess the precedence of operators that C programmers routinely misread.
>
> ```gamma
> a & b | c          // error: mix of different bitwise operators; parenthesize
> 1 << n - 1         // error: shift mixed with arithmetic; write (1 << n) - 1
> a < b < c          // error: comparisons do not chain
> p and q or r       // error: mixing `and` and `or`; parenthesize
> ```
>
> Parenthesize the part you mean. The language does not pick a meaning for you.

### Equality and comparison

Equality is the word `is`; its negation is `is not`. There is no `==` and no `!=`. `=` is only assignment, and assignment is a statement, so `if x = 0` cannot even be written.

```gamma
check :: fn(x: i32, name: string, v: f64) -> bool {
    if x is 0 { return true }
    if name is "admin" { return true }       // compares contents, not addresses
    if v is not 1.5 { return false }
    x < 10 and name.len <= 5
}
```

`is` is value equality, defined for each type: integers and floats by value (IEEE for floats, so `nan is nan` is false), pointers by address, aggregates field by field, **slices and strings by content**. `<`, `<=`, `>`, `>=` apply to integers, floats, enums, and to tuples, arrays and slices of those, which compare lexicographically (so strings compare bytewise). Structs are deliberately not ordered; compare a tuple of keys instead.

### Membership

`x in c` and `x not in c` test membership in a range, array, slice, or an inline tuple:

```gamma
classify :: fn(c: u8) -> u32 {
    if c in '0'..='9' { return 1 }                 // inclusive range
    if c in ('a', 'e', 'i', 'o', 'u') { return 2 } // inline tuple
    if c not in 'a'..='z' { return 3 }
    4
}
```

### Logical operators

`and`, `or` and `not` take and return `bool` and short-circuit. There are no truthy values: conditions must be `bool`, so `if n { ... }` on an integer is an error; write `if n is not 0`.

### Precedence

Tightest first (the full table is §7.3 and Appendix B of the specification):

| Level | Operators |
| --- | --- |
| 1 | postfix: `x?` `x!` `p^` `f(...)` `a[i]` `.name` |
| 2 | prefix: `-x` `~x` `&x` `!e` `try x` |
| 3 | `*` `/` `%` and flavors |
| 4 | `+` `-` and flavors |
| 5 | `<<` `>>` and flavors (cannot be mixed with levels 3-4 unparenthesized) |
| 6 | `&` `\|` `~` (one operator kind per chain) |
| 7 | `..` `..=` |
| 8 | `is` `is not` `in` `not in` `<` `<=` `>` `>=` (never chain) |
| 9 | `not` |
| 10 | `and`, `or` (one kind per chain) |
| 11 | bindings and assignment: `x := e`, `x = e`, `x += e`, `P = e else d` |
| 12 | `a; b` (sequence) |

One lexical note: `---` is always a single token, so `a---b` is an error (write `a - -b`).

## Statements, `;` and `,`

Line breaks mean nothing to the grammar: they are whitespace, like spaces, so an expression can be broken across lines anywhere a space may appear. Two tokens give the structure instead (§2.8):

- `;` separates the statements of a block. `a; b` runs `a`, then `b`, and its value is `b`'s. A `;` after the last statement is allowed and changes nothing.
- `,` separates the items of a list: arguments, parameters, struct fields, enum variants, the arms of a `match`.

A statement that begins with `if`, `match`, `while`, `for`, `with`, `defer {`, or a block `{` ends at its closing `}`, and the `;` after it may be left out. So can the `,` after a match arm whose body is such a form. Any other statement needs its `;`, including a binding whose value ends in a block (`x := if c { 1 } else { 2 };`).

```gamma
continuation_demo :: fn(a, b, c: i32, delta: i32) -> i32 {
    total := a
        + b                            // a line break is only whitespace
        + c;
    ok := a > 0 and
        b > 0 and
        c > 0;
    step := delta
        .abs()
        .min(100);
    if ok { return total + step }      // no `;` needed after the `}`
    total
}
```

> **Common mistake.** A missing `;` is not filled in by the end of the line. `x := 1` followed by `y := 2` on the next line is an error ("expected `;` or `}` after the element"), and a block-like form at the start of a statement takes no operators after it: `if c { a } else { b } + 1` is the `if` followed by a stray `+ 1`. Parenthesize the form to use its value: `(if c { a } else { b }) + 1`.

Other rules about statements:

- An expression used as a statement must have type `()` (or `never`). To throw a value away on purpose, assign it to `_`: `_ = f()`. This applies to results and optionals too, so an ignored error is always visible in the source.
- Code after something that never completes (`return`, `break`, `continue`, a call to `trap`) in the same block is a compile error ("unreachable code").
- A block `{ ... }` introduces a scope. As an expression, a block's value is the value of its last statement, and `{}` is `()`.
- Assignment is a statement, never an expression, so `a = b = c` and `while (x = next())` do not exist. Compound assignments such as `+=` exist for all the arithmetic, bitwise and flavored operators.

## Summary

- `::` immutable, `:=` and `: T =` mutable, `---` an unspecified value of plain data; no shadowing inside a function.
- Literals are typed by inference, never by silent conversion; untyped constants are re-typed at each use.
- No implicit numeric conversion in expressions; overflow is an explicit choice of `+`, `+%`, `+|` or `+?`.
- `is` is equality; precedence mistakes from C are compile errors.

Next, [chapter 3](03-control-flow.md) covers control flow.

For the full rules, see [§4 Bindings][s4], [§6 Literals, constants and conversions][s6], and [§7 Expressions][s7] of the specification.

[s4]: ../../gamma-spec.md#4-bindings-scopes-and-mutability
[s6]: ../../gamma-spec.md#6-literals-constants-and-conversions
[s7]: ../../gamma-spec.md#7-expressions
