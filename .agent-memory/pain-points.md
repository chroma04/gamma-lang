# Active Usability Pain Points

Log a pain point here when it recurs while writing Gamma (compiler, std, examples, bench):
note where, how often, and the candidate fix. Flag it to the user. If minor with a clear
design in the spirit of Gamma, implement it (spec + compiler + tests + docs) and move the
outcome to `design.md`.

## Open
- **Slices of array literals in constants:** `M :: [_]S((xs: [_]string("a")[..]))` fails with
  "constant contains a pointer to memory that does not outlive compile-time evaluation"; one
  must name each array (`XS :: [_]string("a")`, then `XS[..]`). Seen once
  (`tests/harness/freestanding/freestanding.gm` `MACHINES`). Candidate fix: give an array
  literal sliced inside a constant static storage, as a named constant gets.
