# Open bugs and accepted behaviour differences (delete entries when fixed)

## Bugs
- difftest seed 91451: gcc 15.2 (Debug) prints `null 229 !.Worse` where interp, clang and
  gcc 13/14 print `null 0` for `((p1 -? 1u32 else p1) & e122.sat(u32)).checked(u8)` inside
  `match … { !.Bad(e122) => …}`, p1 = 0. A gcc 15 bug or latent UB (UBSan on gcc 14
  clean); reproduce with gcc 15 (not installable here).

- Seen s90: one check error printed 3–4 times (a `{:.2}` placeholder given `?f64`, `try x
  else d` in std code). s99 found and fixed one cause: errors in generic bodies re-reported
  per instance (check/program.gm mono_expr re-checks; `(in an instantiation used here)`).
  Not reproduced otherwise (s99: check/run/test each print once). If seen again, look for
  another per-instance re-check in mono_expr first.

- tree-sitter grammar (s110, also on main): `if args? := a.args and args.len is 1 and
  .Str(lit) := args[0].kind {` gives an ERROR node: a binding pattern after a comparison
  in an `and` chain. 6 files in compiler/ (check/call.gm:6, check/expr.gm:181,
  interp/vm_lir.gm:927, sema/foreign.gm:74, sema/sema.gm:932, sema/ty_expr.gm:502);
  CI's corpus dirs (lib, tests/conformance, examples) pass. Check:
  `cd editors/tree-sitter-gamma && STRICT=1 ./scripts/parse-corpus.sh ../../compiler`.

## Allowed behaviour differences (documented)
- `print("{}", bytes)` of `[]u8` prints raw bytes (§21.6.1).
- Stack-overflow backtrace depth differs between back ends (frame sizes): no shared stderr
  goldens for fiber overflow.
- UB programs under forced checked/fast modes may exit differently (139 vs 134).
