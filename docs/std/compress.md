# Module `std/compress`

[All modules](index.md)

DEFLATE compression (RFC 1951) and its two common wrappers, zlib (RFC 1950) and gzip
(RFC 1952): what `.gz` files, PNG images and HTTP's `Content-Encoding: gzip` use.

```gamma test
compress :: import "std/compress"

test "a round trip through gzip" {
    text := "to be or not to be, that is the question; to be or not to be"
    packed := list(u8)
    defer packed.deinit()
    ok(compress.gzip_compress(text, &packed))
    expect(packed.items.len < text.len)

    back := list(u8)
    defer back.deinit()
    ok(compress.gzip_decompress(packed.items, &back))
    expect_eq(back.items, text)
    expect(compress.gzip_decompress("not gzip", &back) is !.BadHeader(0))
}
```

Each format has a pair of functions that append their result to a `List(u8)`:
`deflate`/`inflate` for raw DEFLATE data, `zlib_compress`/`zlib_decompress` and
`gzip_compress`/`gzip_decompress`. They work on data held in memory: read a file with
`fs.read_all`, then decompress it.

Decompression accepts every valid stream and checks the wrappers' checksums (Adler-32
for zlib, CRC-32 and the length for gzip). A gzip file of several members, as
`cat a.gz b.gz` makes, decompresses to their concatenation, as the `gzip` tool does.
Since a few bytes can expand to gigabytes, the decompressors take a `limit` on the size
of their output, unlimited by default; set one for data you did not produce.

Compression takes zlib's `level`, from 0 (stored, no compression) through 1 (fastest) to
9 (smallest), 6 by default. Its output is valid DEFLATE that any decompressor reads,
though not byte for byte what zlib writes.

Left out: streaming over data that does not fit in memory, preset dictionaries (a zlib
stream that needs one is a `BadHeader`), and the names, comments and times of gzip
headers, which decompression skips and compression leaves empty.

## Unions

### `Error`

```gamma
Error :: union {
    Truncated
    Malformed: usize
    BadHeader: usize
    Checksum
    TooLarge
    Alloc: AllocError
}
```

Why decompression failed. The offsets count bytes from the start of the compressed data.

Variants:

- `Truncated`: The data ended in the middle of the stream.
- `Malformed`: Malformed compressed data near this offset: an unknown block type, a stored block
  whose length check fails, Huffman codes that are not a valid code, or a reference
  to data before the start of the output.
- `BadHeader`: The header at this offset is not a zlib or gzip header this module reads: wrong
  magic bytes, a method other than DEFLATE, reserved flags, or a preset dictionary.
- `Checksum`: The checksum or length stored after the data does not match the data.
- `TooLarge`: The output would be longer than the `limit` given.
- `Alloc`: The output did not fit in memory.

## Constants

### `NO_LIMIT`

```gamma
NO_LIMIT :: @max_value(usize)
```

The `limit` of the decompressors when none is given: no limit.

## Functions

### `inflate`

```gamma
inflate :: fn(data: []const u8, out: ^List(u8), limit: usize = NO_LIMIT) -> Error!usize
```

Decompresses the raw DEFLATE stream at the start of `data`, appending the output to
`out`. Returns the number of bytes of `data` the stream took: anything after it is not
read.

### `zlib_decompress`

```gamma
zlib_decompress :: fn(data: []const u8, out: ^List(u8), limit: usize = NO_LIMIT) -> Error!()
```

Decompresses the zlib stream `data`, appending the output to `out`. Bytes after the
stream are an error (`Malformed`).

### `gzip_decompress`

```gamma
gzip_decompress :: fn(data: []const u8, out: ^List(u8), limit: usize = NO_LIMIT) -> Error!()
```

Decompresses the gzip data `data`, which may hold several members one after another,
appending the output to `out`.

### `deflate`

```gamma
deflate :: fn(data: []const u8, out: ^List(u8), level: u8 = 6) -> AllocError!() needs Alloc
```

Compresses `data` into a raw DEFLATE stream appended to `out`, at `level` 0 to 9
(zlib's levels; a larger one traps).

### `zlib_compress`

```gamma
zlib_compress :: fn(data: []const u8, out: ^List(u8), level: u8 = 6) -> AllocError!() needs Alloc
```

Compresses `data` into a zlib stream appended to `out`, at `level` 0 to 9.

### `gzip_compress`

```gamma
gzip_compress :: fn(data: []const u8, out: ^List(u8), level: u8 = 6) -> AllocError!() needs Alloc
```

Compresses `data` into a gzip member appended to `out`, at `level` 0 to 9. The header
has no name, comment or time.
