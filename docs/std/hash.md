# Module `std/hash`

[All modules](index.md)

Fixed, unkeyed digests and checksums for integrity checks.

```gamma test
hash :: import "std/hash"
hex :: import "std/encoding/hex"

test "checksums and digests" {
    expect_eq(hash.crc32.checksum("123456789"), 0xcbf43926);
    d := hash.sha256.sum("abc");                        // a [32]u8
    buf: [64]u8 = ---;
    expect(hex.encode(d[..], buf[..], false).starts_with("ba7816bf"))
}
```

Each algorithm also comes as a streaming state (`init`, `update`, `final`) for data that
arrives in pieces, with the same result however the data is split. Neither allocates or
performs effects. These are digests for detecting corruption and for identifying
content; ciphers, keyed MACs, signatures and password hashing are not part of the
standard library.

Each algorithm is a module of its own (their functions share names), reachable through
this one or imported directly (`std/hash/sha256`).

## Imports

### `adler32`

```gamma
adler32 :: import "./adler32"
```

Adler-32 (RFC 1950, the checksum of zlib).

### `crc32`

```gamma
crc32 :: import "./crc32"
```

CRC-32 (ISO-HDLC, the checksum of zlib, gzip, PNG and Ethernet).

### `sha256`

```gamma
sha256 :: import "./sha256"
```

SHA-256 (FIPS 180-4).
