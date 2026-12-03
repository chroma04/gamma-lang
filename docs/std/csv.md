# Module `std/csv`

[All modules](index.md)

Comma-separated values as in RFC 4180: records of fields separated by a delimiter,
fields in double quotes when they hold the delimiter, a quote or a line break, and a
quote inside a quoted field written twice.

```gamma test
csv :: import "std/csv"

test "read and write" {
    r := csv.reader("name,qty\r\n\"Smith, J\",3\n")
    defer r.deinit()
    header := ok(r.header())                    // valid until deinit
    expect_eq(header, [_]string("name", "qty")[..])
    row := ok(r.next())!
    expect_eq(row[0], "Smith, J")
    expect(ok(r.next()) is null)

    out := list(u8)
    defer out.deinit()
    w := csv.writer(&out, csv.Options(crlf: false))
    ok(w.record([_]string("a b", "say \"hi\"", "x,y")))
    expect_eq(out.items, "a b,\"say \"\"hi\"\"\",\"x,y\"\n")
}
```

Reading follows RFC 4180 with the leniencies most files need: records end with CRLF or
a lone LF, the last record may lack a line break, a byte order mark at the start is
skipped, and lines with nothing on them are skipped. Records may have different numbers
of fields; compare `row.len` with the header's if your data must be rectangular. A quote
inside an unquoted field, text after a closing quote and a quote that is never closed
are errors that give their position.

Fields are bytes as they appear in the file: no trimming, no type conversion (use
`str.parse_int` and `str.parse_float`) and no check that they are UTF-8.

## Structs

### `Options`

```gamma
Options :: struct {
    pub delimiter: u8 = ','
    pub crlf: bool = true
}
```

The dialect: the field delimiter, and the line break used when writing.

Fields:

- `delimiter`: The byte between fields: `,` by default; `\t` or `;` for other common files. It
  may not be a quote, CR or LF.
- `crlf`: Whether records written end with CRLF, as RFC 4180 says, rather than LF. Reading
  accepts both.

### `Position`

```gamma
Position :: struct {
    pub line: usize
    pub column: usize
    pub offset: usize
}
```

Where in the text a problem is: the line and the column (a byte count), both from 1,
and the offset from the start of the text.

### `Reader`

```gamma
Reader :: struct {
    // private fields omitted
}
```

Reads the records of a text one at a time. It holds the current record's fields, so it
must be released with `deinit`.

### `Writer`

```gamma
Writer :: struct {
    // private fields omitted
}
```

Writes records, field by field or a whole record at a time, appending to a list.

## Unions

### `ParseError`

```gamma
ParseError :: union {
    QuoteInField: Position
    AfterQuote: Position
    UnterminatedQuote: Position
}
```

Why reading failed.

Variants:

- `QuoteInField`: A quote in a field that did not start with one, such as `ab"c`.
- `AfterQuote`: Something other than a delimiter or a line break after a closing quote, such as
  `"ab"c`.
- `UnterminatedQuote`: A quoted field still open at the end of the text; the position is its opening quote.

### `Error`

```gamma
Error :: union {
    Parse: ParseError
    Alloc: AllocError
}
```

The error of `Reader.next`: the text was malformed, or the record did not fit in memory.

## Functions

### `reader`

```gamma
reader :: fn(text: string, opts: Options = Options()) -> Reader needs Alloc
```

A reader of `text` with the dialect `opts`. It captures the current allocator, which it
uses for the fields of the current record.

### `deinit`

```gamma
deinit :: fn(r: ^Reader)
```

Releases the reader's memory. Fields it returned are no longer valid.

### `next`

```gamma
next :: fn(r: ^Reader) -> Error!?[]const string
```

The next record, or `null` at the end of the text. The fields stay valid until the next
call of `next` or `deinit`; copy those you keep (`dupe`).

### `header`

```gamma
header :: fn(r: ^Reader) -> Error![]const string
```

Reads the next record, as `next` does, as the header: its fields stay valid until
`deinit` rather than until the next call. Call it first for a file whose first record
names the columns; it returns the empty list at the end of the text.

### `writer`

```gamma
writer :: fn(out: ^List(u8), opts: Options = Options()) -> Writer
```

A writer appending to `out` with the dialect `opts`.

### `field`

```gamma
field :: fn(w: ^Writer, s: string) -> AllocError!()
```

Writes one field of the current record, in quotes if it needs them.

### `formatted`

```gamma
formatted :: fn(A: type, w: ^Writer, template :: string, args: ..A) -> AllocError!()
```

Writes one field formatted like `print` (a number, say: `w.formatted("{:.2}", x)`), in
quotes if the result needs them.

### `end_record`

```gamma
end_record :: fn(w: ^Writer) -> AllocError!()
```

Ends the current record with a line break. A record that would be an empty line (no
fields, or one empty field) is written as one empty quoted field (`""`), since readers
skip empty lines.

### `record`

```gamma
record :: fn(w: ^Writer, fields: []const string) -> AllocError!()
```

Writes a whole record: each of `fields`, then the line break.
