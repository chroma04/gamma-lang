# 5. Optionals and errors

[Contents](README.md) · [Previous: Types](04-types.md) · [Next: Functions](06-functions.md)

C signals "no value" with `NULL` or `-1` and "this failed" with an `errno` or an out-parameter, and nothing makes you check either. Gamma has two types for these two ideas, and they mirror each other:

- `?T` is a `T` that may be absent (`null`).
- `E!T` is either a success `T` or an error `E`.

Both wrap implicitly (a `T` can be used where a `?T` or `E!T` is expected), both unwrap with the same few operators, and neither can be used as its payload without saying what happens in the failure case. Exceptions do not exist in Gamma; failure is a value, and propagating it is a visible `try`.

| | Optional `?T` | Result `E!T` |
| --- | --- | --- |
| Absent / failed value | `null` | `!e` |
| Present / success value | `x` (wraps implicitly) | `x` (wraps implicitly) |
| Trust-me unwrap | `x?` | `x!` |
| Chain | `x and v => d` | `x and v => d` |
| Propagate | `try x` | `try x` |
| Fallback | `x or d` | `x or d`, `x or e => d` |
| Checked unwrap | `if v? = x` | `if v! = x { } else e => ...` |
| Pattern | `null`, `p?` | `!p`, `p!` |

## Optionals

```gamma
first_even :: fn(xs: []const i32) -> ?i32 {
    for x in xs {
        if x % 2 is 0 { return x }       // an i32 becomes a present ?i32
    }
    null
}
```

A `?T` is declared with a prefix `?`, and the prefix applies to everything after it: `?^Node` is an optional pointer, and `[]?u8` is a slice of optional bytes. For non-null pointer types, `?T` has the same layout as the pointer (null is address 0), so it costs nothing and is C-compatible.

There are four ways to get a value out of an optional, in decreasing order of how often you want them:

```gamma continued
use_optional :: fn(xs: []const i32) needs Out {
    // 1. Test and bind: the value exists only inside the block.
    if v? = first_even(xs) {
        print("first even: {}\n", v)
    }

    // 2. Supply a fallback.
    n := first_even(xs) or -1;

    // 3. Leave the function if absent (the fallback has type `never`).
    w := first_even(xs) or return;

    // 4. Assert that it cannot be absent. Traps if it is.
    z := first_even(xs)?;

    print("{} {} {}\n", n, w, z)
}
```

`x or d` evaluates `d` only when `x` is absent. `d` may be a `T`, another `?T` (which makes the whole thing optional, so `a or b or c` tries each in turn), or something of type `never` such as `return`, `break`, `continue` or `trap(...)`. When `d` has another type that `T` reaches by only adding `const`, the result has `d`'s type: with `name: ?[]u8`, `name or "anonymous"` is a `string`, as an `if` with those two branches would be. `d` may also be a block, whose value is the fallback or which leaves the function:

```gamma continued
first_or_report :: fn(xs: []const i32) -> i32 needs Out {
    n := first_even(xs) or {
        print("no even number\n");
        return -1
    };
    return n
}
```

(Inside an `if` or `while` condition, where `{` starts the body, put such a fallback in parentheses.)

`x?` is a **checked operation**: if `x` is `null`, the program traps in Debug and Checked builds and produces an unspecified value in Fast builds. It says "this cannot fail here", so reserve it for places where that is actually true; to *handle* absence use `if`, `or`, `try` or a chain. On a result the same operation is `x!` (below): the sigil of an unwrap is the sigil of its type, so `?` always concerns absence and `!` always failure. `x?` does not propagate as in Rust; Gamma spells propagation `try`.

In a binding condition the pattern says what is tested: `v? = x` matches a present value and binds it, while a bare name matches any value, so a condition made of one would always succeed: `if v = x` is an error. The same `p?` and `null` are patterns in a `match`, and the bare name binds the optional itself.

### Reaching into an optional with `and`

`x and v => d` goes on with the present value of `x`, bound to `v`, and is `null` when `x` is. Nothing in `d` is evaluated after a `null`, and a chain through functions that return optionals stays one level deep:

```gamma
Server :: struct { port: ?u16 }

port_of :: fn(servers: []const Server, i: usize) -> u16 => (servers.get(i) and s => s.port) or 8080

main :: fn() needs Out {
    servers := [2]Server(Server(port: 80), Server(port: null));
    print("{} {} {}\n", port_of(servers[..], 0), port_of(servers[..], 1), port_of(servers[..], 5))
}
```

`servers.get(i)` is a `?Server` and `s.port` a `?u16`, so the chain is a `?u16`, not a `??u16`, and one `or` handles both kinds of absence. The parentheses are needed: `and` and `or` do not mix without them. A chain whose body gives `()` is a statement: `log and l => l.flush()`.

Absent values compare as you would hope: `x is null` and `x is not null` work, and two optionals are `is`-equal if both are `null` or both hold equal values. An optional also compares with a plain value, which an absent value simply does not equal, so a lookup needs no unwrapping to be tested: `if s.get(i) is 'x' { … }`, and `if s.get(i) in (' ', '\t') { … }` for one of several. The binding form loops as well: `while c? = lx.peek() { … }`.

### Propagating absence with `try`

In a function that itself returns an optional, `try x` unwraps a present value and otherwise makes the whole function return `null`:

```gamma continued
sum_of_first_evens :: fn(a, b: []const i32) -> ?i32 {
    x := try first_even(a);
    y := try first_even(b);
    return x + y
}
```

### Arithmetic and lookups that return optionals

Several operations produce an optional so that "did it work" is a value rather than a trap or a wrap:

- `a +? b`, `a -? b`, `a *? b`, `a <<? b` give `null` on overflow ([chapter 2](02-basics.md)).
- `x.checked(T)` gives `null` if the value does not fit in `T` ([chapter 4](04-types.md)).
- `xs.get(i)`, `xs.first()`, `xs.last()` and `xs.index_of(v)` give `null` instead of trapping or returning `-1`.
- `?Dir(n)` gives `null` for an integer that is not an enum tag.

```gamma
scaled :: fn(xs: []const u16, i: usize, k: u16) -> u16 {
    x := xs.get(i) or return 0;
    x *? k or 65535                // saturate to the maximum on overflow
}
```

### Nested optionals

Wrapping is one level at a time. `??i32` has two distinct absent values: the outer `null`, and an inner absent value written `?i32(null)`. This matters for containers: a `HashMap(K, ?V)` lookup returns `??V`, so "missing key" and "key present with no value" are different.

## Results and errors

A result type is written `E!T`: success holds a `T`, failure holds an `E`. `!` binds looser than the prefix type operators, so `E!?T` is a result holding an optional; an optional *result* is written `?(E!T)`, and plain `?E!T` is an error that asks for the parentheses. The error type can be anything, but the convention is an enum with one variant per kind of failure, so callers can `match` on it exhaustively:

```gamma
ParseError :: enum { Empty, BadDigit(usize), TooBig }

parse_u16 :: fn(s: string) -> ParseError!u16 {
    if s.len is 0 { return !.Empty }
    n: u16 = 0;
    for i, c in enumerate(s) {
        if c not in '0'..='9' { return !.BadDigit(i) }    // `i` says where
        n = n *? 10 +? u16(c - '0') or return !.TooBig
    }
    n                                                     // wraps as a success
}
```

Three pieces of syntax appear here:

- `!e` builds an error value. With an enum error type known from context, variant shorthand works: `return !.TooBig`.
- `return n` returns a success; the `u16` wraps into `ParseError!u16` implicitly.
- `n *? 10 +? u16(c - '0') or return !.TooBig` combines optional-returning arithmetic with an early error return. The `?` flavors accept an optional operand, so they chain: the result is `null` if any step overflows. This is the idiom for checked arithmetic in a function that returns a result.

Printing a result shows the success value or `!` followed by the error, for example `80` or `!.BadDigit(2)`.

### Handling a result

Everything you can do with an optional you can do with a result, with one addition: you can see the error.

```gamma continued
handle_results :: fn(text: string) needs Out {
    // Bind on success.
    if port! = parse_u16(text) {
        print("port {}\n", port)
    } else e => {
        print("failed: {}\n", e)         // `e` is the ParseError
    }

    // Supply a fallback, ignoring the error.
    a := parse_u16(text) or 8080;

    // Supply a fallback that depends on the error.
    b := parse_u16(text) or e => match e {
        .TooBig => 65535,
        _       => 8080,
    };

    // Assert success. Traps (reporting the error value) if it failed.
    c := parse_u16("443")!;

    print("{} {} {}\n", a, b, c)
}
```

A `match` can handle every case at once. `!p` matches an error and `p!` a success:

```gamma continued
report :: fn(text: string) needs Out {
    match parse_u16(text) {
        !.Empty        => print("empty input\n"),
        !.BadDigit(at) => print("bad digit at {}\n", at),
        !.TooBig       => print("too big\n"),
        port!          => print("port {}\n", port),
    }
}
```

To test without binding, use `is`: `r is !_` is true for any error and `r is not !_` for success, and `r is !.TooBig` tests a particular variant.

> **Common mistake: discarding an error.** A result is a value, and the language does not let a statement silently drop a non-`()` value. `parse_u16(text)` on its own line is an error. To ignore a result on purpose, write `_ = parse_u16(text)`, which keeps the decision visible in the source.

## `try` and error propagation

`try x` evaluates `x`; if it holds a success, the value is the result, and otherwise the *enclosing function returns the error immediately*, running its `defer` and `errdefer` statements on the way out. It is Gamma's replacement for the `if (rc != 0) return rc;` ladder.

```gamma continued
ConfigError :: enum { Parse(ParseError), Missing }

port_from :: fn(text: ?string) -> ConfigError!u16 {
    s := text or return !.Missing;
    return try parse_u16(s)             // a ParseError becomes ConfigError.Parse
}

main :: fn() -> ConfigError!() needs Out {
    port := try port_from("8080");
    print("port {}\n", port);
    return
}
```

Notice that `port_from` returns `ConfigError`, but `parse_u16` fails with `ParseError`. That is allowed because of **error lifting**: if the target error type is an enum with *exactly one* variant whose payload type is the source error type, the error is wrapped into that variant automatically. The same lifting applies to `return !e` and to any other place an `E!T` is converted to an `F!T`. Lifting goes one level only, and it requires exactly one match. If two variants carried a `ParseError`, the lift would be ambiguous and a compile error, and you would write the choice yourself:

```gamma continued
Both :: enum { First(ParseError), Second(ParseError) }

pick_first :: fn(s: string) -> Both!u16 {
    value := parse_u16(s) or e => return !.First(e);
    return value
}
```

Nesting keeps the step that failed: `.Parse(.BadDigit(2))` says the parse failed, not the read. When the extra level only gets in the way, an enum can instead **include** the variants of another with `..E`. The included variants become variants of the new enum, after the ones written before them, and an `E` lifts into it variant by variant, so `try` needs no wrapping at all:

```gamma continued
ReadError :: enum { NotFound(string), Denied }
LoadError :: enum { ..ReadError, ..ParseError, Missing }

read :: fn(name: string) -> ReadError!string {
    if name.len is 0 { return !.NotFound(name) }
    return "8080"
}

load :: fn(name: string) -> LoadError!u16 {
    text := try read(name);             // ReadError.NotFound becomes LoadError.NotFound
    return try parse_u16(text)          // ParseError.Empty becomes LoadError.Empty
}
```

A handler then matches `.NotFound`, `.BadDigit` and `.Missing` side by side. The names of all included enums share one namespace, so two that both declare `Empty` cannot be included together; nest them instead. An enum that includes `E` and also has a variant carrying an `E` is ambiguous to lift into, and a compile error at the `try`.

Lifting is implicit only for the error of a result. To lift an error value on its own, or to make a lift visible, convert it: `LoadError(e)` is the `LoadError` that `e` lifts into, by payload or by spread, and it is a compile error where the lift would be. A whole result converts in the same way when both of its sides do, so `LoadError!u32(r)` lifts the error of an `r: ParseError!u16` and widens its value:

```gamma continued
load_wide :: fn(name: string) -> LoadError!u32 {
    text := read(name) or e => return !LoadError(e);
    LoadError!u32(parse_u16(text))
}
```

A function that cannot fail may still have to return a result, because an interface it implements asks for one. Its error type is then `never`, the type without values, and nothing has to be written for an error that cannot happen: `x!` alone is an exhaustive `match`, `x! := r` needs no `else`, and `try` works whatever the function's error type is.

```gamma
ConfigError :: enum { Missing }

default_port :: fn() -> never!u16 => 8080

port_after :: fn(n: u16) -> ConfigError!u16 {
    port! :: default_port();                    // cannot fail: no `else`
    again :: try default_port();                // `never` lifts into any error type
    if port is not again { return !.Missing }
    port + n
}
```

Only an enum is lifted into. An error type that is a struct, such as one carrying a position next to a kind, gets no lifting: the other fields are information the lift would have to invent. Write a small function that builds the error from what the call site knows, and use it after `or`:

```gamma fragment
CalcError :: struct { kind: ErrorKind, pos: usize }

calc_error :: fn(kind: ErrorKind, pos: usize) -> CalcError => CalcError(kind: kind, pos: pos)

store(vars, name, value) or e => return !calc_error(.Memory(e), pos)
```

If `main` returns a result and ends with an error, the runtime writes the error's type name and variant to standard error and exits with status 1.

Some rules for `try`:

- It works only in a function that returns an optional (with an optional operand) or a result (with a result operand whose error type is the function's, or lifts into it). In any other function it is a compile error.
- It never converts between the two. If a lookup gives `null` and you want an error, say so: `v := lookup(k) or return !.Missing`. In the other direction, `parse(s) or null` turns a result into an optional, discarding the error.
- It is a prefix operator at the same level as unary minus, so `try a.b()` applies to `a.b()`, and `try x + 1` means `(try x) + 1`.
- Unparenthesized `try x or d` and `try x and y` are errors because they would read as `(try x) or d`. Write `try (x or d)` or `(try x) or d`, whichever you mean.
- Inside a function literal or a handler clause, `try` returns from the literal's function or, for a handler literal's clause, from the enclosing function ([chapter 7](07-effects.md)).

> **Common mistake: `try` in `main` with no result.** `try` needs somewhere to send the error. In `main :: fn() needs Out { ... }` there is nowhere, so `try` is a compile error. Either declare `-> E!()` for `main` (above), or handle the result with `or`, `match` or `if`. The same holds for a `test` body, which returns nothing: use `ok(x)`, which gives the success value of a result or fails the test with the error ([chapter 13](13-safety.md)).

### Return, trap or report?

Return a result when failure has a cause outside the program's control that a caller can act on. When failure is a bug, or nothing sensible can be done about it, unwrap with `x!` and let it trap with the error in the message. Decide this once per program and say so in its documentation; a library should usually return the error and let its user decide. Running out of memory is already decided that way: it is not an error value but an effect operation, `Alloc.exhausted`, which the `Alloc` handler decides about once for everything under it ([chapter 9](09-memory.md#running-out-of-memory)).

A problem in a tool's *input*, such as a syntax error or a bad option, is usually neither: report it to a collection of diagnostics and carry on, so the user sees every problem in one run.

### Errors that unwind a recursive descent

A parser reports a syntax error once and then unwinds to a point where it can recover. Give the error a type of its own (an empty struct is enough), return `Abort!T` from every parsing function, propagate with `try`, and make the report a function that *returns* the error value, so that failing reads `return !p.fail(…)`:

```gamma
Abort :: struct {}

Parser :: struct {
    text: string,
    pos: usize = 0,
    errors: u32 = 0,
}

fail :: fn(p: ^Parser, message: string) -> Abort needs Out {
    print("error at {}: {}\n", p.pos, message);
    p.errors += 1;
    Abort()
}

digit :: fn(p: ^Parser) -> Abort!u32 needs Out {
    c := p.text.get(p.pos) or return !p.fail("expected a digit, found the end");
    if c not in '0'..='9' { return !p.fail("expected a digit") }
    p.pos += 1;
    u32(c - '0')
}

sum :: fn(p: ^Parser) -> Abort!u32 needs Out {
    total := try p.digit();
    while p.text.get(p.pos) is '+' {
        p.pos += 1;
        total += try p.digit()
    }
    total
}
```

State that must be restored on every way out, such as a nesting depth or a mode flag, is saved and put back with `defer`, which also runs when a `try` propagates:

```gamma fragment
parse_head_expr :: fn(p: ^Parser) -> Abort!Expr needs Alloc {
    old := p.restr;
    p.restr = Restr(no_brace: true);
    defer p.restr = old;
    return p.parse_expr()
}
```

Behavior that varies inside a fixed frame, such as "parse one member" inside "loop to the closing brace and recover from errors", is a second-class function parameter ([chapter 6](06-functions.md)): `p.members("enum body", fn() -> Abort!() needs Alloc { … })`. The literal can use and change the caller's locals, and costs no allocation.

## Optional chains and iterators

Optionals and results compose with the loop constructs from [chapter 3](03-control-flow.md). `while line? = next_line() { ... }` runs until the producer returns `null`. An iterator that can fail returns a result, which the `for` loop's value carries:

```gamma fragment
try for token in tokens(src) {
    use_token(token)
}
```

(`tokens` is an iterator you would write, returning a result, and `use_token` is any function; [chapter 8](08-iteration.md) explains why a `for` can have a value.)

## Results or effects?

Gamma has algebraic effects, so you might expect failure to be one. It is not, and the line between the two is simple: **if the nearest caller is the right one to decide what to do, return a result; if whoever set up the context is, perform an `esc` operation** ([chapter 7](07-effects.md)). A parse error or a missing file is the caller's business, so it is a value in the return type, and propagating it costs a branch, like an error code in C. Abandoning a whole request, exiting the process (`Env.exit`), failing a test (`ok`, `expect`, [chapter 13](13-safety.md)) and stopping an iteration (`break` out of a `for`) are decided far up the stack, so they are `esc` operations, and the frames in between run their `defer`s on the way out.

## Summary

- `?T` for absence, `E!T` for failure. Both wrap implicitly; both unwrap via `if`/`while` binding, `or`, `try`, `match`, or the trapping `x?` and `x!`; `and` reaches into one.
- `try` propagates and runs cleanup; error types lift into enums with one matching variant, or that include them with `..E`.
- Overflow, conversions and lookups come in forms that return optionals, so "can fail" is part of the type.
- Ignoring a result takes an explicit `_ =`.

Next, [chapter 6](06-functions.md) returns to functions in detail.

For the full rules, see [§10 Optionals and results][s10] and [§9 Patterns][s9] of the specification.

[s9]: ../../gamma-spec.md#9-patterns
[s10]: ../../gamma-spec.md#10-optionals-and-results
