# Failure and absence

C reports failure with return codes and `errno`, and absence with null pointers and
sentinels, and checks neither. Gamma makes both part of the type: `E!T` may have failed and
`?T` may be absent. Failures that the nearest caller should not decide are effects instead.

## Results versus effects

Failure could be an effect too, and Gamma deliberately does not make it one. The rule is:
*if the nearest caller is the right one to decide, return a result; if whoever installed the
context is, perform an `esc` operation.*

A parse error or a missing file is the caller's business, so it is data (P1) in the return
type (P2), and it costs a branch, as an error code does in C. Abort this request, exit the
process (`Env.exit`), fail this test (`Test.fail`, §3.8), stop this iteration (`yield`, §13):
these are decisions made far up the stack, so they are `esc` operations, whose cost, a flag
test after the call, the signature shows (§12.2). `try` and error lifting (§10.5, §10.6) make
results cheap to propagate, so neither mechanism is stretched to do the other's job.

### Out of memory is an effect

Running out of memory is an `esc` operation of `Alloc` rather than an error result because
almost no caller of an individual allocation can do anything about it but pass it up. As a
result type it put a `try` on every `push`, a `Memory` variant in error unions that had
nothing to do with memory, and a choice on every call site that was the same at nearly all of
them. As an effect operation the choice is made once, by the `with` that knows what to do,
and recovery stays precise: the frames in between unwind through their `defer`s and
`errdefer`s (§15.2).

An `Allocator` forwards `exhausted` rather than trapping, so that a library that switches
allocators (`with arena.allocator()` inside `json.parse`) cannot override its caller's
choice.

## No null by default

Every pointer kind is non-null; `?^T` is nullable and costs nothing extra. Optionals and
results mirror each other and wrap implicitly, so success paths read like plain code (§10).

The sigil of an unwrap is the sigil of its type: `?` always concerns absence and `!` always
failure, in types, patterns and expressions alike (§10.3). A reader who knows the type of `x`
knows which one is right, and one who sees `x?` knows `x` is an optional, even though `x?`
propagates in Rust and chains in Swift. Gamma spells propagation `try` and chaining `and`.

Patterns follow the same rule (§9.3). A bare name that tested for presence once made the
same pattern bind a `T` in a condition and a `?T` in a destructuring, and needed a second
form for the value as it is. With `x?`, a pattern says what it tests.

## Enums are tagged unions, and matches are exhaustive

Invalid states are not representable: an enum is a tagged union, and a `match` must cover
every variant (§8.6). A table indexed by an enum is `[E]T`, built by naming every variant, so
it cannot miss an entry or list one against the wrong variant, and indexing it cannot go out
of range (§5.6.1).

## Error lifting

The one implicit conversion between two distinct nominal types is error lifting (§10.6): a
`try` or `return` wraps an error in the one variant of the function's error union that
carries it. It is allowed because it is decided at the site, by one unambiguous variant, and
it is a compile error when ambiguous. The same lift can be written, as the conversion `F(e)`
(§6.5): lifting keeps the whole error, so it is lossless, and one rule decides both forms. A
result converts part by part for the same reason, `F!U(x)`, while implicitly only its error
lifts: a changed success value is a conversion like any other, and is written.

An error type that composes others could either nest them (`Read(ReadError)`), so that a
caller matches two levels and the variants of `ParseError` are no longer at hand, or repeat
their variants and convert by hand. Spreading an enum into another (§5.11) keeps one flat
enum, written once, whose values the inner errors lift into by name.

## `never` in results and optionals

A generic interface whose operations may fail, implemented by something that cannot, gives
`never!T`; the same with absence gives `?never`. Nothing about them needs a rule of its own:
`never` has no values, and the rules that count values say so (§5.17). A `match` asks for an
arm for each value there is, a pattern that matches each of them is irrefutable, and an error
that cannot exist lifts into any error type. An earlier version contradicted itself here:
`match` asked for a `!e` arm on a `never!T`, and then reported that the arm could never be
chosen.

A type parameter counts as having values, because a generic body is checked once for all
arguments (P5).

## Rejected alternatives

**Conversions between types that hold the same values.** Several pairs of types have a
sound, lossless and canonical conversion that no program has needed:

| Between | Written today |
| --- | --- |
| unit types: `()`, `[0]T`, a struct without fields | construct the other one |
| `never!T` and `T` | `r!`, which cannot trap; `T` to `never!T` wraps as in any result |
| `?never` and `()` | construct the other one: `null` or `()` |
| `()!T` and `?T` | `r or null`; `x or !()` |
| `?()` and `bool` | `x is not null`; `if b { () } else { null }` |

None of them is a conversion, implicit or as `T(x)`:

- *Each is a rule that the others must work with.* A coercion takes part in inference, in the
  joins of `if` and `match`, and in the soundness argument, however rarely it is used, and
  each of these already has a short spelling. When two features could do one job, one is
  removed.
- *Some contradict the rules there are.* `()` coerces to `?()` as a *present* value, like every
  `T` to `?T`. As a conversion between unit types, `()` to `?never` would be the *absent* one.
- *Some erase what the type says.* `?` is absence and `!` is failure, so discarding an error is
  written (`r or null`). That a present `()` means `true` is a convention, which the program
  should choose where it can be read.

That two types have equally many values is not a reason to convert between them: a type also
says what its values mean. Lifting `never!T` to `F!T` (§10.6) is no exception. It keeps the
type a result and its success what it was, and is the rule for every other error type applied
to one that has no errors.

**Exceptions.** `esc` exits and results cover early exit and failure, and both are visible: in
the signature, and at each call that can fail. There are no unwinding tables and no
`setjmp`.

**A postfix `?` that propagates, or `?.` that chains.** `try` propagates and `and` chains, on
optionals and results alike. `x?` keeps one meaning, the unwrap of an optional.

**Lifting into a struct error type** (the other fields from their defaults), **or variant
shorthand through a struct's enum field** (`!.Memory(e)` for
`CalcError(kind: .Memory(e), pos: 0)`). A struct error's other fields are context, such as
where the error happened, that the lift would make up, and the made-up value reads as a real
one; an enum variant adds nothing that is not there. A function that builds the error from
what the site knows says what is filled in (§10.6).
