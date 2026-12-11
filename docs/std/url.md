# Module `std/url`

[All modules](index.md)

URLs as in RFC 3986: parsing into components, percent-encoding and decoding, query
strings, and resolving a relative reference against a base.

```gamma test
url :: import "std/url"

test "parse a URL" {
    u := ok(url.parse("http://example.com:8080/a%20b/c?q=1&lang=en#top"));
    expect_eq(u.scheme, "http");
    expect_eq(u.host, "example.com");
    expect_eq(u.port, 8080);
    expect_eq(u.path, "/a%20b/c");
    buf: [16]u8 = ---;
    expect_eq(ok(url.decode(u.path, buf[..])), "/a b/c");
    for key, value in url.query_pairs(u.query?) {
        if key is "lang" { expect_eq(value, "en") }
    }
}
```

Parsing takes a URL or a relative reference (`/search?q=x`, `../img.png`) and checks it
against the RFC's grammar. The components are slices of the text, still percent-encoded:
decode each where you use it, since decoding first would make `/` in a name (`%2F`)
indistinguishable from a separator. Nothing allocates except the functions that append
to a list.

The module follows RFC 3986 rather than the WHATWG URL standard of web browsers, which
also accepts malformed text (spaces, backslashes) and rewrites it. Host names are not
normalized (lowercase them with `str.to_lower` to compare), and international domain
names are taken as they are written.

## Structs

### `Url`

```gamma
Url :: struct {
    pub scheme: ?string = null,
    pub user: ?string = null,
    pub host: ?string = null,
    pub port: ?u16 = null,
    pub path: string = "",
    pub query: ?string = null,
    pub fragment: ?string = null,
}
```

A parsed URL or relative reference. Components that the text does not have are
`null`; `path` is always there, possibly empty.

Fields:

- `scheme`: `http` in `http://x`, without the colon.
- `user`: The user information before `@` in the authority (`user:password`).
- `host`: The host, for a URL with an authority (`//host`): a name, an IPv4 address, or an
  IPv6 address without its brackets (`::1` for `[::1]`). It may be empty (`file:///x`).
- `port`: The port after the host, if one is written.
- `path`: The path, `/a/b` or `a/b` or empty.
- `query`: The query after `?`, without the `?`.
- `fragment`: The fragment after `#`, without the `#`.

## Unions

### `ParseError`

```gamma
ParseError :: enum {
    BadChar(usize),
    BadPercent(usize),
    BadScheme(usize),
    BadPort(usize),
    BadHost(usize),
}
```

Why parsing failed, and where: the offset of the offending byte in the text.

Variants:

- `BadChar`: A byte that may not appear there (a space, a control character, a non-ASCII byte,
  or one of `"<>\^`{|}`), or a bracket outside an IPv6 host.
- `BadPercent`: A `%` not followed by two hexadecimal digits.
- `BadScheme`: A scheme that does not start with a letter or holds a byte other than letters,
  digits, `+`, `-` and `.`; also a relative path whose first segment has a colon.
- `BadPort`: A port that is not a decimal number from 0 to 65535.
- `BadHost`: A bracketed host that is not closed.

### `DecodeError`

```gamma
DecodeError :: enum {
    BadPercent(usize),
}
```

Why decoding failed: a `%` at this offset not followed by two hexadecimal digits.

### `Encoding`

```gamma
Encoding :: enum {
    Component,
    Path,
    Form,
}
```

Which bytes `encode` leaves as they are.

Variants:

- `Component`: Only the unreserved bytes (letters, digits, `-`, `.`, `_`, `~`): for a path segment,
  a query key or value, or anything else that must stay one component.
- `Path`: The unreserved bytes and `/`: for a whole path.
- `Form`: The unreserved bytes, with a space encoded as `+`: for HTML form data and query
  strings that `decode(…, form: true)` reads.

## Functions

### `parse`

```gamma
parse :: fn(text: string) -> ParseError!Url
```

Parses a URL or a relative reference.

### `decode`

```gamma
decode :: fn(s: string, buf: []u8, form: bool = false) -> DecodeError![]u8
```

Decodes the percent-encoding of `s` into `buf`, which must hold `s.len` bytes (a trap
otherwise), and returns the part written. With `form`, a `+` decodes to a space, as in
HTML form data (`application/x-www-form-urlencoded`) and most query strings. The
result may be any bytes; check it with `text.valid_utf8` if it must be text.

### `encode`

```gamma
encode :: fn(out: ^List(u8), s: string, how: Encoding = .Component) needs Alloc
```

Appends `s` to `out`, percent-encoding every byte that `how` does not keep (with
capital hexadecimal digits, as the RFC recommends).

### `query_pairs`

```gamma
query_pairs :: fn(query: string) needs Yield(struct { key: string, value: string })
```

The `key=value` pairs of a query (`a=1&b=&c`), still encoded: decode each part with
`decode(…, form: true)`. A pair without `=` has an empty value; empty pairs are skipped.

### `write`

```gamma
write :: fn(out: ^List(u8), u: Url) needs Alloc
```

Appends the text of `u` to `out`, as RFC 3986 section 5.3 recomposes it. An IPv6 host
gets its brackets back.

### `resolve`

```gamma
resolve :: fn(out: ^List(u8), base, ref: Url) needs Alloc
```

Appends to `out` the URL that the reference `ref` denotes relative to `base` (RFC 3986
section 5.2), as a link in the page at `base` does: `resolve(&out, base, ref)` with
`base` = `http://a/b/c/d` and `ref` = `../g` gives `http://a/b/g`. `base` should have a
scheme. Dot segments are removed from the result's path. Working space comes from
the current allocator.
