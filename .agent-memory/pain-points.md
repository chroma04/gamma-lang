# Active Usability Pain Points

Log a pain point here when it recurs while writing Gamma (compiler, std, examples, bench):
note where, how often, and the candidate fix. Flag it to the user. If minor with a clear
design in the spirit of Gamma, implement it (spec + compiler + tests + docs) and move the
outcome to `design.md`.

## Open
- **Printing byte data:** `print("{}", bytes[..])` writes raw bytes; no spec prints a byte
  slice as numbers, and `{:q}` passes invalid UTF-8 through unescaped (spec silent).
  Candidate fix (`docs/design/string-type.md` §6): integer kinds `x X o b` + new `d` apply
  elementwise to integer arrays/slices; `{:q}` escapes bytes outside valid UTF-8 as `\xHH`.
  Awaiting user go-ahead (format change touches cgen, interp, `runtime/rt_format.c`).
