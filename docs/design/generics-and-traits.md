# Generics and traits

Generic code in Gamma is ordinary code with compile-time parameters, checked once where it
is written and monomorphized (§16.1). Everything else in this document follows from one
requirement: legality never depends on global resolution, and a reader can tell from a call
which code runs (P5).

## Checked once, with closed constraints

Constraints are a closed set (`Eq`, `Ord`, `Num`, `Int`, `Neg`, `Float`, `Plain`) that
describe which built-in operators a body may use, and each is named for what it grants:
`Neg` grants unary `-`, so it covers the signed integers and the floats (§16.3).

## Inference never depends on reading order or on positions

A compile-time parameter that another parameter's type mentions is inferred, or written by
name; it is never bound by position, so a reader can tell which argument binds which
parameter without counting (§16.2). Function literals are matched after the other
arguments, so writing them first or last does not change what a call means.

## Operators never call user code

`a + b` costs what it looks like it costs: there is no operator overloading. `is` and `in` are
the operators whose cost grows with the data. `is` compares slices by content, so that
`name is "admin"` means what it says (§7.6), and `x in xs` scans an array or slice (§7.7).
Both are loops over values, never user code, and both are words, which mark logic rather than
a machine operation. No sigil operator hides a loop.

## Structure, not declarations

`T(x)` is legal by type, never by value (§6.5), and `@hash`, `is` and formatting are derived
from a type's structure, which nothing can override and nothing needs to resolve (§7.6,
§16.8, §21.6). Compile-time introspection of a type's *shape* (`@size_of`, `@variants`,
`@type_name`) is part of this structural derivation; open run-time reflection is not part of
the language.

## No user-defined traits

Gamma has no user-defined traits, interfaces or typeclasses (§16.9). Traits combine five
jobs:

| Job | In Gamma |
| --- | --- |
| Bounding a generic body | closed constraints, plus function parameters |
| Implementation fixed per type, called directly | compile-time parameters of functions and types (a hash map's `hash` and `eq`, §16.4) |
| Implementation chosen at run time | a struct with a vtable of `^fn` (as `Allocator`), or an enum |
| Implementation supplied by context | effects and handlers |
| Implementation found **implicitly** and **composed** (`Hash` for `(A, B)` from `Hash` for `A` and `B`) | deliberately absent |

The first four already exist, each with its cost and its code visible where it is used. The
fifth is the part that makes a trait system: coherence and orphan rules, overlap resolution,
associated types, conditional implementations, and, in a language with effects, either fixed
effect sets on trait methods or effect variables in value types. It is the largest and least
predictable component of the languages that have it, and it means a reader cannot tell from
`m.put(k, v)` which code runs.

What implicit composition is usually *for* is covered structurally instead: hashing
(§16.8), ordering by key tuples (`xs.sort_by_key(fn(p) => (p.last, p.first))`), and printing
(§21.6.1). What remains costs one explicit argument, such as a constant struct of operations
for generic arithmetic over user-defined number types (§16.9).

### Handler declarations are the one exception

Handler declarations are the one place where a type supplies an implementation (§12.6):
`with x` installs the handlers declared for `x`'s type. This is type-directed, and it is
admitted because it is confined:

- it happens only at a `with`, a syntactically marked site;
- it is resolved against one value's static type;
- it is never composed from other declarations;
- declarations may not overlap, so finding a value's handlers is a lookup, never a choice
  between candidates.

A declaration lives in the module of the effect or of the type, as methods live in the type's
module (§7.10).

## Compile-time evaluation is ordinary code

There is no `constexpr` and no compile-time sublanguage. A function whose effect set is empty
can run at compile time (§17.1), because without `Sys` it has no hidden state. Tables and
constants are computed by the same functions a program calls at run time.

## Rejected alternatives

**User-defined traits, interfaces or typeclasses.** Implicit, global resolution; see above.

**Operator overloading.** Operators would hide calls and their costs.

**Binding inferred type arguments by position.** Which argument binds which parameter would
depend on counting them.

**Lexicographic ordering of structs.** A struct's field order records its layout, not a
priority. Order a tuple of keys instead.

**Relational constraints over several types** (`Contains(C, T)`, `Iterable(C, T)`), to make
`in` or `for` generic over containers. With no traits, a relation can only cover built-in
types, where it buys little: a generic body that scans takes the elements as a slice or an
iterator, and one that tests membership takes a predicate. Opening it to library containers
needs associated types and implementations found by type, which is the trait machinery Gamma
omits.

**`in` on library containers (`k in m`).** A privilege that the core's containers would have
and no library container could. `m.contains(k)` reads as well and works the same way for
every container.

**More containers in the core library.** The core holds what the language definition refers
to (§22.1). `List` is the one container it refers to (§21.5); the others are library code that
needs nothing a program lacks.

**Field reflection (`@fields(T)`).** A field list without the fields' types drives no code, and
with them it needs loops whose variable is a type: a compile-time sublanguage. Equality,
hashing and printing are derived from structure already, and serialization is code a program
writes for its types. The one job reflection would do that ordinary code cannot, storing a
struct by field, is `#soa` (§5.6.4).

**Macros.** Compile-time evaluation of ordinary functions covers tables and constants, and
`when` covers configuration.

**A nominal `string`** (a struct over `[]const u8`, or a distinct built-in text type), **or a
separate owned `String`.** `string` would carry no encoding guarantee (§5.8), and formatting is
the only place text and bytes behave differently, so the type would be a label. Substrings and
buffers would cross between it and `[]u8` constantly. Text buffers are `List(u8)`, and a
format spec writes bytes as numbers (`{:d}`, §21.6.1). The evidence is in
[`string` is an alias](string-type.md).

## Future directions

If experience shows heavy dictionary-passing boilerplate for user-defined numeric types, a
compile-time parameter could default to a constant found by name in the type's own module,
which would still involve no global resolution.
