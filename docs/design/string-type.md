# `string`: alias, not a nominal type

**Status: decided and implemented.** `string` stays an alias for `[]const u8` (§5.1, §5.8).
The one ambiguity the alias causes, printing byte data, is settled by the format spec
(section 6, §21.6.1).
[Generics and traits](generics-and-traits.md#rejected-alternatives) records the decision; this document keeps the evidence.

## 1. The question

Today `string` is exactly `[]const u8`: a byte buffer and a piece of text are the same type,
so nothing can tell them apart. The one visible symptom is `print`. A byte slice passed
directly to `print` is written as raw bytes, and inside an aggregate as a quoted string:

```gamma
digest :: [_]u8(0xde, 0xad, 0x41, 0x42);
print("{}\n", digest[..]);   // the four raw bytes, not [222, 173, 65, 66]
print("{}\n", digest);       // [222, 173, 65, 66]: an array is not a slice
```

Three alternatives were considered:

- **B.** A one-field nominal struct, `string :: struct { using bytes: []const u8 }`.
- **C.** A distinct built-in type with the operations of a slice, as in Odin, Jai or Go
  (`string(b)` and `[]const u8(s)` convert in O(1)).
- **D.** C or B plus a separate owned, growable `String` (Rust's `str`/`String` split).

## 2. What a distinct type would buy in Gamma

In languages with traits, a text type drives `Display`, `Debug`, `Hash` and the like. Gamma
has no traits or overloading ([Generics and traits](generics-and-traits.md)). Equality, ordering, hashing and printing come
from structure, so the only place in the language or the core library that treats text
differently from bytes is `@write` (§21.6.1). That includes `print`, `str.format`,
`expect_eq` notes and `{:q}`. The other gains would be documentation (a signature
saying "text") and diagnostics that call a `[]const u8` by its own name instead of `string`.

An encoding guarantee would be a real invariant, but Gamma rules one out on purpose: `string`
values carry no encoding guarantee (§5.8), and data is bytes (P1). A validated `str` is
the Rust model. It would put a UTF-8 check, or an `unsafe` escape, at every boundary where
bytes become text: `Fs`, `Net`, `Env.args`, `In` and foreign calls. Without the invariant, a
distinct type is only a label.

## 3. Measurements

Measured on the self-hosted compiler (`compiler/`, 90 kLOC of Gamma) and the harness, by
an instrumented checker that reported each site as a warning:

| Site | `compiler/` (unique sites) | Mostly |
| --- | --- | --- |
| `[]u8` coerced to `string` | ~2,840 (one every ~32 lines) | `str.format(…)` results, `list(u8).items`, `buf[0..n]`, `str.join` |
| `string` indexed (`s[i]`) | ~390 | lexers, parsers, escapes |
| `string` sliced (`s[a..b]`) | ~340 | substrings |
| `print` argument of type `[]u8` | 13 in `compiler/` and `examples/` (vs ~330 of type `string`) | formatted or joined text |

Representation: a one-field struct has the layout of its field, and the backends confirm
it. With `--mode=fast`, `fn(s: struct { b: []const u8 })` compiles to the same machine
code as `fn(s: []const u8)`: identical loop bodies, the same two-register passing, and
three identical instructions for a re-slice. The SysV, AAPCS64 and Win64 C ABIs classify a
single-member aggregate exactly like its member. The interpreter showed no measurable
difference over 3·10⁶ calls (5.1–5.5 s for both). Performance is not an argument either
way.

## 4. The alternatives

**B, a one-field struct**, cannot be a library type, because string literals, `match`
literal patterns and `<` would all have to produce or accept it. Even with those added to
the core, `using bytes` (§5.10.3) makes it worse than an alias:

- `s[a..b]` slices the embedded field and gives `[]const u8`, so every substring
  (`str.trim`, `str.split`, `name[0..3]`) silently stops being text, and prints as numbers.
- Structs are deliberately unordered, so `<`, sorting and ordered maps of strings
  stop working unless `string` is made an exception.
- `T(x)` of a struct is construction (§7.11), so the ~2,840 inbound sites would need
  `string(bytes: x)`, or else a conversion that no other struct has.

**C, a built-in distinct type**, avoids those problems, but it has to settle which way
the conversions between `string` and `[]u8` are implicit, and both choices are bad:

- **Explicit conversions both ways.** The ~2,840 `[]u8`→`string` sites need `string(…)`
  unless the producers change type. `list(u8).items`, `make(u8, n)` buffers and in-place
  edits are mutable bytes by nature and stay `[]u8`. `free` and the slice builtins
  (`index_of`, `starts_with`, `sort`, `[]const T` generics) would need either a second copy
  for `string` or an inference rule that sees through it. The same split appears in the
  library: `std/str` against `std/bytes` and `std/ascii`.
- **Implicit `[]u8`→`string` where `string` is expected.** Signatures stay quiet, but
  `print` is generic (`args: ..A`) and expects nothing, so `print("{}", out.items)` would
  compile and print `[104, 105, …]`. That is the current problem turned around and made
  silent, at exactly the 13 sites above and at every `str.format` argument of the same
  kind. The compiler cannot flag them, because printing bytes as numbers is the behavior
  the change asked for.

**D, a separate `String`**, adds a third text type. `List(u8)` already does that job:
`using items` gives indexing, `.len`, iteration and coercion to `string`, and `.write`
appends formatted text. Owned results of `str.format` are `[]u8`, released with `free`.
Without destructors, a `String` would be `List(u8)` with a different print rule. No
recurring pain point asks for it.

## 5. Decision

Keep `string` as an alias. Gamma takes the type from the representation (P1), the
representation is a byte slice, and nothing in the language besides formatting needs to
know the intent. A distinct type would tax about one line in thirty of real code to settle
one formatting choice. The cases it would catch are rare, while the cases it would break
are common: substrings, ordering, and text in mutable buffers.

## 6. Where the ambiguity is resolved instead

The intent is known where the value is printed, so the format spec carries it. Zig does
the same with `{s}`, but Gamma keeps text as the default because text is far more common.
The rule generalizes the existing integer kinds instead of adding a mode:

- A new kind `d` writes an integer in decimal (the display form, made explicit).
- The integer kinds `d`, `x`, `X`, `o` and `b` on an array or slice of integers apply to
  each element, together with every other part of the spec (width, fill, alignment, `+`,
  `#`, `0`). So `{:d}` of a `[]u8` writes `[222, 173, 65, 66]`, `{:02x}` writes
  `[de, ad, 41, 42]` and `{:#04x}` writes `[0xde, 0xad, 0x41, 0x42]`.

As a consequence, `{:x}` of a `string` is no longer an error: it writes the bytes in hex.
That follows from `string` being a byte slice, and is what such a spec can only mean.

§21.6.1 also now defines *quoted with escapes*, as `{:q}` and aggregates use it. Printable
ASCII and well-formed UTF-8 are written as themselves, `"`, `\`, newline, CR, tab and NUL
have short escapes, and every other byte, including each byte of an ill-formed sequence,
is written `\xHH`. Both backends already behaved this way; the rule was unwritten.
