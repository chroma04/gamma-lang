# Module `std/big`

[All modules](index.md)

Arbitrary-precision integers: exact arithmetic on integers of any size, such as the
factorial of 1000.

```gamma test
big :: import "std/big"

test "a factorial and a power" {
    f := big.from_i64(1);
    defer f.deinit();
    for i in 1..=30 { f.mul_i64(i) }                // f is now 30!
    s := f.to_string();
    defer free(s);
    expect_eq(s, "265252859812191058636308480000000");

    p := ok(big.parse("-2"));
    defer p.deinit();
    p.pow(127);
    p.add(f);                                       // p = -2^127 + 30!
    expect_eq(p.sign(), -1);
    expect_eq(p.compare(f), -1);
    expect(p.to_i64() is null)                          // too large for an i64
}
```

An `Int` owns its digits, which it keeps in memory from the allocator current when it
was made; `deinit` gives them back. The operations change their receiver in place,
as `+=` does: `x.add(y)` makes `x` the sum and leaves `y` alone, and `x.add(x)` doubles
`x`. To keep an operand, copy it first with `clone`. An operation that can need more
memory returns nothing; running out performs `Alloc.exhausted` and leaves the receiver
unchanged.

The arithmetic is that of mathematical integers, with Gamma's rules where they choose:
`div` truncates toward zero and `rem` takes the sign of the dividend (as `/` and `%`
do), `shr` rounds toward negative infinity (as `>>` does on signed integers), and
dividing by zero traps. Multiplication is schoolbook below a few dozen limbs and
Karatsuba above; division is Knuth's algorithm D.

## Structs

### `Int`

```gamma
Int :: struct {
    // private fields omitted
}
```

An integer of any size. Make one with `new`, `from_i64` (and its siblings) or
`parse`, and release it with `deinit`.

## Enums

### `ParseError`

```gamma
ParseError :: enum {
    Syntax(usize),
}
```

Why `parse` failed.

Variants:

- `Syntax`: The byte at this index is not a digit of the base, or the text ends without one.

## Functions

### `new`

```gamma
new :: fn() -> Int needs Alloc
```

Zero. It takes no memory until it grows.

### `from_i64`

```gamma
from_i64 :: fn(x: i64) -> Int needs Alloc
```

`x` as an `Int`.

### `from_u64`

```gamma
from_u64 :: fn(x: u64) -> Int needs Alloc
```

`x` as an `Int`.

### `from_i128`

```gamma
from_i128 :: fn(x: i128) -> Int needs Alloc
```

`x` as an `Int`.

### `from_u128`

```gamma
from_u128 :: fn(x: u128) -> Int needs Alloc
```

`x` as an `Int`.

### `clone`

```gamma
clone :: fn(a: Int) -> Int needs Alloc
```

A copy of `a`, with memory from the same allocator.

### `deinit`

```gamma
#invalidates(z)
deinit :: fn(z: ^Int)
```

Releases the memory of `z`, which is zero afterwards.

### `set`

```gamma
set :: fn(z: ^Int, b: Int) needs Alloc
```

Makes `z` equal to `b`.

### `set_i64`

```gamma
set_i64 :: fn(z: ^Int, x: i64) needs Alloc
```

Makes `z` equal to `x`.

### `sign`

```gamma
sign :: fn(a: Int) -> i32
```

-1, 0 or 1 as `a` is negative, zero or positive.

### `is_zero`

```gamma
is_zero :: fn(a: Int) -> bool
```

Whether `a` is zero.

### `is_even`

```gamma
is_even :: fn(a: Int) -> bool
```

Whether `a` is even.

### `compare`

```gamma
compare :: fn(a, b: Int) -> i32
```

-1, 0 or 1 as `a` is less than, equal to or greater than `b`.

### `compare_i64`

```gamma
compare_i64 :: fn(a: Int, x: i64) -> i32
```

-1, 0 or 1 as `a` is less than, equal to or greater than `x`.

### `equal`

```gamma
equal :: fn(a, b: Int) -> bool
```

Whether `a` and `b` are equal.

### `bit_len`

```gamma
bit_len :: fn(a: Int) -> usize
```

The number of bits of the magnitude of `a`: 0 for zero, 1 for ±1, 10 for 1000.

### `to_i64`

```gamma
to_i64 :: fn(a: Int) -> ?i64
```

`a` as an `i64`, or `null` if it does not fit.

### `to_u64`

```gamma
to_u64 :: fn(a: Int) -> ?u64
```

`a` as a `u64`, or `null` if it is negative or does not fit.

### `to_i128`

```gamma
to_i128 :: fn(a: Int) -> ?i128
```

`a` as an `i128`, or `null` if it does not fit.

### `to_u128`

```gamma
to_u128 :: fn(a: Int) -> ?u128
```

`a` as a `u128`, or `null` if it is negative or does not fit.

### `wrap_u128`

```gamma
wrap_u128 :: fn(a: Int) -> u128
```

The low 128 bits of `a` in two's complement, as `.wrap(u128)` gives those of a built-in
integer: `-1` gives `@max_value(u128)`.

### `to_f64`

```gamma
to_f64 :: fn(a: Int) -> f64
```

The `f64` nearest to `a` (ties to even); infinite beyond the range of `f64`.

### `add`

```gamma
add :: fn(z: ^Int, b: Int) needs Alloc
```

Makes `z` the sum `z + b`.

### `sub`

```gamma
sub :: fn(z: ^Int, b: Int) needs Alloc
```

Makes `z` the difference `z - b`.

### `add_i64`

```gamma
add_i64 :: fn(z: ^Int, x: i64) needs Alloc
```

Makes `z` the sum `z + x`.

### `sub_i64`

```gamma
sub_i64 :: fn(z: ^Int, x: i64) needs Alloc
```

Makes `z` the difference `z - x`.

### `neg`

```gamma
neg :: fn(z: ^Int)
```

Makes `z` its negation `-z`.

### `abs`

```gamma
abs :: fn(z: ^Int)
```

Makes `z` its absolute value.

### `shl`

```gamma
shl :: fn(z: ^Int, n: usize) needs Alloc
```

Makes `z` the product `z * 2^n`.

### `shr`

```gamma
shr :: fn(z: ^Int, n: usize) needs Alloc
```

Makes `z` the quotient `z / 2^n`, rounded toward negative infinity (as `>>` on a
signed integer).

### `bit_and`

```gamma
bit_and :: fn(z: ^Int, b: Int) needs Alloc
```

Makes `z` the bitwise and `z & b`. Like every bitwise operation of this module, it
acts on two's complement forms of unbounded width, as `&` does on signed integers: a
negative number has ones in all its high bits, so `-1 & b` is `b`.

### `bit_or`

```gamma
bit_or :: fn(z: ^Int, b: Int) needs Alloc
```

Makes `z` the bitwise or `z | b` (on two's complement forms, as `bit_and` says).

### `bit_xor`

```gamma
bit_xor :: fn(z: ^Int, b: Int) needs Alloc
```

Makes `z` the bitwise exclusive or `z ~ b` (on two's complement forms, as `bit_and`
says).

### `bit_not`

```gamma
bit_not :: fn(z: ^Int) needs Alloc
```

Makes `z` its bitwise complement `~z`, which is `-z - 1`.

### `div_rem`

```gamma
div_rem :: fn(z: ^Int, b: Int, r: ^Int) needs Alloc
```

Makes `z` the quotient `z / b`, truncated toward zero, and `r` the remainder, which
has the sign of `z` (so `z == q * b + r`). `r` must be another `Int` than `z`.
Dividing by zero traps.

### `div`

```gamma
div :: fn(z: ^Int, b: Int) needs Alloc
```

Makes `z` the quotient `z / b`, truncated toward zero. Dividing by zero traps.

### `rem`

```gamma
rem :: fn(z: ^Int, b: Int) needs Alloc
```

Makes `z` the remainder of `z / b`, which has the sign of `z`. Dividing by zero traps.

### `pow_mod`

```gamma
pow_mod :: fn(z: ^Int, e: Int, m: Int) needs Alloc
```

Makes `z` the power `z^e` modulo `m`, from 0 to `m` - 1. `e` must not be negative and
`m` must be positive (a trap otherwise).

### `gcd`

```gamma
gcd :: fn(z: ^Int, b: Int) needs Alloc
```

Makes `z` the greatest common divisor of `z` and `b`, which is not negative (and 0
only when both are 0).

### `sqrt`

```gamma
sqrt :: fn(z: ^Int) needs Alloc
```

Makes `z` the integer square root of `z`: the largest integer whose square is at most
`z`. A negative `z` traps.

### `mul`

```gamma
mul :: fn(z: ^Int, b: Int) needs Alloc
```

Makes `z` the product `z * b`.

### `mul_i64`

```gamma
mul_i64 :: fn(z: ^Int, x: i64) needs Alloc
```

Makes `z` the product `z * x`.

### `pow`

```gamma
pow :: fn(z: ^Int, n: u32) needs Alloc
```

Makes `z` the power `z^n` (1 when `n` is 0).

### `write`

```gamma
write :: fn(a: Int, out: ^List(u8), base: u32 = 10) needs Alloc
```

Appends `a` in `base` (2 to 36, lowercase letters above 9; a trap otherwise) to
`out`, with a `-` before a negative number.

### `to_string`

```gamma
to_string :: fn(a: Int, base: u32 = 10) -> string needs Alloc
```

`a` in `base` (as `write` gives it), in new memory from the current allocator.

### `parse`

```gamma
parse :: fn(text: string, base: u32 = 10) -> ParseError!Int needs Alloc
```

The integer written in `text` in `base` (2 to 36; a trap otherwise): an optional `+`
or `-`, then digits, letters for those above 9 in either case, with single `_`
allowed between digits. Nothing else is accepted, not even blanks.
