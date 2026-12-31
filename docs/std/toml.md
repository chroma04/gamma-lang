# Module `std/toml`

[All modules](index.md)

TOML 1.0 (toml.io/en/v1.0.0), the configuration format: a parser into a tree of
values, and a writer.

```gamma test
toml :: import "std/toml"

test "read a configuration" {
    doc := ok(toml.parse("title = \"demo\"\n\n[server]\nport = 8080\nhosts = [\"a\", \"b\"]\n"));
    defer doc.deinit();
    cfg := doc.root;
    expect_eq(cfg.get_string("title"), "demo");
    expect_eq(cfg.get_int("server.port"), 8080);
    expect_eq(cfg.get("server.hosts")?.at(1)?.as_string(), "b");
    timeout := cfg.get_float("server.timeout") or 2.5; // a default
    expect_eq(timeout, 2.5);

    out := list(u8);
    defer out.deinit();
    toml.write(&out, doc.root.as_table()?);
    expect_eq(
        string(out.items),
        "title = \"demo\"\n\n[server]\nport = 8080\nhosts = [\"a\", \"b\"]\n",
    )
}
```

**Parsing.** `parse` accepts exactly the documents TOML 1.0 describes and rejects the
rest, each with the byte offset of the problem (`position` turns it into a line and a
column): keys defined twice, tables defined twice or extended where the format forbids
it, integers outside the range of `i64`, invalid dates, ill-formed UTF-8, and control
characters other than tab in strings and comments. Choices where the format leaves
room:

  - Integers are `i64` and floats `f64` (the nearest, ties to even).
  - A date-time keeps its kind: offset date-time (with `date`, `time` and `offset`),
    local date-time (no `offset`), local date or local time. Fractions of a second
    beyond nanoseconds are truncated. A leap second (`:60`) is rejected, as by
    `std/time`.
  - A line break inside a multi-line string becomes a line feed, also when the
    document uses CR LF.
  - Entries keep the order of the document; a table's entries come in the order their
    keys first appear.
  - Arrays, inline tables and dotted keys nested deeper than `max_depth` (default 512)
    are an error, so hostile input cannot exhaust the stack.

A parsed `Document` owns all its memory, taken from the allocator current when `parse`
was called, and gives it back at once with `deinit`; strings and slices in the tree are
valid until then.

**Reading values.** `get` finds a value by its key or dotted key (`"server.port"`),
`at` an element of an array, and `as_string`, `as_int`, `as_float`, `as_bool`,
`as_datetime`, `as_array` and `as_table` give a value of the expected kind or `null`.
`get_int` and its siblings do both, so a setting that is missing or of the wrong kind
falls back to a default with `or`: `cfg.get_int("server.port") or 8080`. `entry`
also gives the offset of the key, for messages about a bad setting.

**Writing.** `write` turns a table into a document that parses back to the same tree:
plain entries first, then each sub-table under a `[header]` and each array of tables as
`[[header]]` sections. Strings must be UTF-8 (an ill-formed byte is written as
U+FFFD) and years between 0 and 9999.

## Structs

### `Time`

```gamma
Time :: struct {
    pub hour: u8,
    pub minute: u8,
    pub second: u8,
    pub nanosecond: u32 = 0,
}
```

A time of day, as in a date-time or a local time.

Fields:

- `hour`: 0 to 23.
- `minute`: 0 to 59.
- `second`: 0 to 59.
- `nanosecond`: 0 to 999_999_999.

### `Datetime`

```gamma
Datetime :: struct {
    pub date: ?time.Date = null,
    pub clock: ?Time = null,
    pub offset: ?i16 = null,
}
```

One of TOML's four kinds of date-time: an offset date-time has all three parts, a
local date-time no `offset`, a local date only `date` and a local time only `clock`.

Fields:

- `offset`: Minutes east of UTC (`Z` is 0); `null` for a local date-time.

### `Entry`

```gamma
Entry :: struct {
    pub key: string,
    pub value: Value,
    pub at: usize = 0,
}
```

One key of a table, with its value and the byte offset of the key in the document
(for a table defined by a header, the offset of the header's last key).

### `Document`

```gamma
Document :: struct {
    pub root: Value,
    // private fields omitted
}
```

A parsed document: its root table and the memory behind it.

Fields:

- `root`: Always a `.Table`.

### `Position`

```gamma
Position :: struct {
    pub line: usize,
    pub column: usize,
}
```

A line and a column, counting from 1; the column counts bytes.

## Enums

### `Value`

```gamma
Value :: enum {
    String(string),
    Integer(i64),
    Float(f64),
    Bool(bool),
    Datetime(Datetime),
    Array([]Value),
    Table([]Entry),
}
```

A TOML value.

### `Error`

```gamma
Error :: enum {
    Invalid(at: usize, what: string),
    TooDeep(usize),
}
```

Why parsing failed.

Variants:

- `Invalid`: The document is not valid TOML at this byte offset; `what` says why.
- `TooDeep`: Nesting deeper than the limit, at this byte offset.

## Functions

### `parse`

```gamma
parse :: fn(text: string, max_depth: usize = 512) -> Error!Document needs Alloc
```

Parses the TOML document `text`.

### `position`

```gamma
position :: fn(text: string, offset: usize) -> Position
```

The line and column of byte `offset` in `text` (an offset past the end is the end).

### `entry`

```gamma
entry :: fn(v: Value, path: string) -> ?Entry
```

The entry that `path` names in table `v`, or `null` if there is none. The path is a
key or a dotted key as in a document: `"port"`, `"server.port"`,
`"site.'example.com'"` (quoted keys without escapes). A malformed path is a
trap.

### `get`

```gamma
get :: fn(v: Value, path: string) -> ?Value
```

The value that `path` names in table `v` (as for `entry`), or `null`.

### `get_string`

```gamma
get_string :: fn(v: Value, path: string) -> ?string
```

The string at `path` in table `v`, or `null` if there is none or it is not a string.

### `get_int`

```gamma
get_int :: fn(v: Value, path: string) -> ?i64
```

The integer at `path` in table `v`, or `null`.

### `get_float`

```gamma
get_float :: fn(v: Value, path: string) -> ?f64
```

The float at `path` in table `v` (as `as_float` gives it), or `null`.

### `get_bool`

```gamma
get_bool :: fn(v: Value, path: string) -> ?bool
```

The boolean at `path` in table `v`, or `null`.

### `get_datetime`

```gamma
get_datetime :: fn(v: Value, path: string) -> ?Datetime
```

The date-time at `path` in table `v`, or `null`.

### `get_array`

```gamma
get_array :: fn(v: Value, path: string) -> ?[]Value
```

The elements of the array at `path` in table `v`, or `null`.

### `get_table`

```gamma
get_table :: fn(v: Value, path: string) -> ?[]Entry
```

The entries of the table at `path` in table `v`, or `null`.

### `at`

```gamma
at :: fn(v: Value, i: usize) -> ?Value
```

Element `i` of an array, or `null` if `v` is not an array or `i` is out of range.

### `as_string`

```gamma
as_string :: fn(v: Value) -> ?string
```

`v` if it is a string.

### `as_int`

```gamma
as_int :: fn(v: Value) -> ?i64
```

`v` if it is an integer.

### `as_float`

```gamma
as_float :: fn(v: Value) -> ?f64
```

`v` if it is a float, or an integer that a float represents exactly (`timeout = 5`
where a float is expected).

### `as_bool`

```gamma
as_bool :: fn(v: Value) -> ?bool
```

`v` if it is a boolean.

### `as_datetime`

```gamma
as_datetime :: fn(v: Value) -> ?Datetime
```

`v` if it is a date-time (of any kind).

### `as_array`

```gamma
as_array :: fn(v: Value) -> ?[]Value
```

The elements of `v` if it is an array.

### `as_table`

```gamma
as_table :: fn(v: Value) -> ?[]Entry
```

The entries of `v` if it is a table.

### `utc`

```gamma
utc :: fn(d: Datetime) -> ?time.DateTime
```

The moment an offset date-time names, in UTC; `null` for the local kinds, which name
no moment, and for a moment that the offset moves out of the years 0 to 9999.

### `deinit`

```gamma
#invalidates(d)
deinit :: fn(d: ^Document)
```

Releases the document's memory. The root and everything reached from it are invalid
afterwards.

### `write`

```gamma
write :: fn(out: ^List(u8), table: []Entry) needs Alloc
```

Appends `table` to `out` as a TOML document.
