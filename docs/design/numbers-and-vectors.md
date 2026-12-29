# Numbers, conversions and vectors

Arithmetic is where C's undefined behavior does the most damage and where its implicit
conversions are hardest to see. Gamma keeps C's machine types and makes two promises about
them: arithmetic is never undefined, and no operator hides a loop or a conversion.

## Arithmetic is never undefined

Overflow without a check gives an unspecified value, so an optimizer cannot use overflow to
delete a program's own safety checks. Undefined behavior is confined to a closed list of
memory and concurrency errors that cannot be checked cheaply (§18.4).

The overflow flavors are spelled by the sigil story: `+%` wraps, `+|` saturates, and `+?`
gives an optional. Their method forms follow the conversions, where `wrap`, `sat` and
`checked` name the flavors and the plain name is checked: `x.to(T)`, `x.wrap(T)`,
`x.checked(T)`; `x.pow(n)`, `x.pow_checked(n)`.

## Literals are typed by inference, not defaults

`count := 0` takes its type from how `count` is used, and a literal that does not fit its
type is an error, not a wrap (§6.1). This is unification restricted to literals: it keeps
`count := 0` working in every common case while never converting between types implicitly.
Only a literal that nothing constrains falls back: to `usize` if it counts or positions
something (a range bound, a length, an index, a shift amount), otherwise to `i32` or `f64`.

## No hidden conversions

Lossless widening happens only at coercion sites and on the right of a compound assignment.
`T(x)` converts only when the conversion is lossless for every value of the source *type*;
lossy conversions are named methods (`to`, `wrap`, `trunc`, `round`, `checked`, `sat`,
`bits`, §6). The conversion written most often is the one that says "this fits", and it is
checked, like `+`. Keeping the low bits is the deliberate case, and `wrap` names it. A
single name for both, as C's cast and Rust's `as` have, hides which one a program meant.

Integers become enums only through `?E(x)`, which checks, because values arriving from C or
the network may be out of range (§5.11).

`T(x)` looks into the types that hold one value, `?T` and `E!T`, since what they add (absence,
failure) is kept. It does not look into arrays, tuples and structs: those are constructed,
`[4]i64(..a)`, and each element coerces as it would anywhere. Nor does it turn a tag or a set
of bits into a float: they are integers only by representation, and `f64(u8(e))` says so. A
`bool` does convert, because 0 and 1 are its values in arithmetic. Function pointers do not
become `rawptr`, which points to data.

`usize` is not `u64`: code that is correct on a 64-bit target must not silently break on a
32-bit one (§5.1).

## Vectors and math vectors

Ordinary arrays have no arithmetic, since `+` on an array of any length would be a loop
(P2). Two marked kinds of array have operators, and they differ in what they promise:

- **Vectors** (`#simd [N]T`, §5.6.2) promise one instruction and an alignment. Their layout
  is fixed (the array of the lanes, aligned to its size), so they are plain data like any
  array. Lane comparisons are methods that give masks, so `is` keeps its one meaning.
- **Math vectors** (`#vec [N]T`, §5.6.3) promise a C layout: that of `[N]T`, so they belong in
  C structs and buffers. They have at most four elements, so an operator is at most four
  scalar operations and hides no loop.

Both follow the same operator rules, with the checks of the scalar operator for each
element or lane (§7.4.6, §7.4.7).

## Structure-of-arrays

`#soa [N]S` stores an array of structs by field (§5.6.4): the layout of the parallel arrays a
C program would declare and keep in step by hand, which a library cannot generate from a
struct, since Gamma has no field reflection. The costs are the C program's: `a[i].f` is one
access, `a[i]` as a whole one per field. Indexing gives the element by value and fields of
elements as places, so no element needs an address it does not have.

## Rejected alternatives

**A default literal type without inference.** `i := 0; while i < xs.len` would fail to
compile or wrap.

**`T(x)` succeeding when the *value* is provably in range.** Legality would depend on how
clever the compiler's analysis is (P5).

**Bitwise equality for floats**, to find NaN keys in a table. Two notions of equality are
worse than one documented caveat.

**Integers wider than 128 bits.** Arithmetic on them is a loop over machine words behind an
operator. A library type makes those calls visible.

**Complex numbers with operators and imaginary literals (`3 + 4j`).** Operators never call
library code, so a built-in complex type would be a core struct with a privilege no library
type has. `std/complex` gives `Complex(T)`, with the layout of C's `_Complex` types and
arithmetic as methods (`a.mul(b).add(c)`). Complex arithmetic is too rare in systems code to
earn literals and a fourth kind of literal inference.

**Elementwise arithmetic on arrays.** `+` would hide a loop of any length. Vectors do the job
in one instruction, math vectors for two to four numbers, and loops do the rest.

**Arithmetic on arrays of any length up to some bound.** An arbitrary cliff: `[4]f32` would
add and `[5]f32` would not. Math vectors are marked, so a reader sees which arrays have
arithmetic.

**Target-specific SIMD types and intrinsics.** Their layouts and meanings differ by target.
`#simd [N]T` has one layout and one meaning everywhere, and anything beyond it is reached
through foreign C or `@asm` (§19).

**Integer division of vector lanes.** No target has the instruction, so `/` would hide a loop.

**`is` on vectors giving a mask.** A word would mean two things depending on the type. Lane
comparisons are named methods.

**A scalar added to a math vector (`v + 1`).** Adding a number to every element is not an
operation of the vector space; `*` and `/` by a scalar are.

**Matrix types with a `*` that multiplies them.** `*` would be a matrix product on matrices
and an element-wise product on math vectors, and an `M×N` product costs `M·N·K`
multiplications behind one sigil. Storage order and the algorithms of inversion are
policies. A library type built on math vectors states them.

**Quaternion types.** Nothing asks for them in the admission test, and nothing they would
replace is broken. `p / q` would have to choose between `p·q⁻¹` and `q⁻¹·p`. A library type
over `#vec [4]T` serves them.

**Growable structure-of-arrays containers, or `#soa` of chunks (AoSoA), in the language.** A
container is generic library code over `#soa []T` slices, which need no fields:
`make_unchecked` and `free` are the only allocation the layout needs. The name marks what the
container must see to, that no element is read before it is assigned; `make` cannot be used, as
it is only for plain data (§5.6.4). A chunked layout is `[K]#soa [N]S`.

**Addressable elements of a `#soa`.** No `S` exists in memory, so `&a[i]` would need a gather
into a temporary that writes back: a hidden copy.

**A packed set type over an enum.** `[E]bool` is a set indexed by the enum (§5.6.1), a `#bits`
struct packs named flags (§5.10.5), and the library has integer bit sets.
