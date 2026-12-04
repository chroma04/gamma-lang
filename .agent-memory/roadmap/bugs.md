# Open bugs and accepted behaviour differences (delete entries when fixed)

## Bugs
- difftest seed 91451: gcc 15.2 (Debug) prints `null 229 !.Worse` where interp, clang and
  gcc 13/14 print `null 0` for `((p1 -? 1u32 else p1) & e122.sat(u32)).checked(u8)` inside
  `match … { !.Bad(e122) => …}`, p1 = 0. A gcc 15 bug or latent UB (UBSan on gcc 14
  clean); reproduce with gcc 15 (not installable here).

- `gamma run`/`gamma test` print one check error 3–4 times (`gamma check` once), e.g. a
  `{:.2}` placeholder given `?f64`, or `try x else d` in std code (s90). Probably the
  front end runs once per consumer (backend/units) and each reports.

- Literal inference through `&` differs between declaration and assignment (s98):
  `x := 5; q := &x; p = q` with `p: ?^i32` is "expected `?^i32`, found `^{integer}`",
  while `r: ?^i32 = q` and `p: ?i32; p = x` check. Assignment into an optional should
  infer like the declaration does.

## Allowed behaviour differences (documented)
- `print("{}", bytes)` of `[]u8` prints raw bytes (§21.6.1).
- Stack-overflow backtrace depth differs between back ends (frame sizes): no shared stderr
  goldens for fiber overflow.
- UB programs under forced checked/fast modes may exit differently (139 vs 134).
