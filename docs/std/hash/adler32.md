# Module `std/hash/adler32`

[All modules](../index.md)

The Adler-32 checksum of RFC 1950, as used by zlib: two sums modulo 65521, the first
of the bytes plus one and the second of the first's running values. The checksum of
"Wikipedia" is 0x11E60398.

```gamma test
adler32 :: import "std/hash/adler32"

test "adler32" {
    a := adler32.init();
    a.update("Wiki");
    a.update("pedia");
    expect_eq(a.final(), 0x11e60398);
    expect_eq(adler32.checksum("Wikipedia"), 0x11e60398)    // the same in one call
}
```

Adler-32 is faster than CRC-32 but weaker on short inputs; use it where a format asks
for it.

## Structs

### `Adler32`

```gamma
Adler32 :: struct {
    // private fields omitted
}
```

The running state of a checksum over the bytes given to `update` so far.

## Functions

### `init`

```gamma
init :: fn() -> Adler32
```

A state for the empty input.

### `update`

```gamma
update :: fn(s: ^Adler32, data: []const u8)
```

Adds `data` to the checksum.

### `final`

```gamma
final :: fn(s: ^const Adler32) -> u32
```

The checksum of everything given to `update`. The state is unchanged, so more data can
still be added.

### `checksum`

```gamma
checksum :: fn(data: []const u8) -> u32
```

The checksum of `data`.
