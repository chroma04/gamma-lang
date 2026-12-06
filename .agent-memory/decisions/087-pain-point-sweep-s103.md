# 087 Pain-point sweep (s103, 2026-12-06): every open pain point redesigned or rejected
User: "Address each of the open pain points with a redesign or a principled rejection.
Re-open compile-time function parameters." One section per item; the outcome is final
unless new evidence (a count) appears.

## 1. Compile-time value parameters: `const N: usize` (DONE, Breaking)
- Was `N :: usize` (re-opened Settled item, s89). User: `x :: v` binds x to a value, so
  `N :: usize` reads as "N is the type usize".
- Options weighed: `comptime N: usize` (Zig; new word, not Gamma vocabulary); `$N: usize`
  (sigil, Jai); a separate `fn[N: usize](…)` list (changes calls, named/positional
  binding of compile-time args, `list(string)`); `N: const usize` (looks like a type
  qualifier next to `^const T`). Chosen: `const` before the names. The spec already calls
  compile-time values "constants" (§6.2/6.3); the declaration part `N: usize` is now the
  same as a generic type's parameter, which removes the s89 struct/fn asymmetry.
- `const` is contextual (before a name, so a parameter may still be named `const`); it
  covers its group (`const R, C: usize`). Errors: `N :: T` (parse/types.gm
  `report_colon_param`, fix inserts `const ` and `:`), `const` on `type`/`effects`
  params (sema/fnsig.gm), on rest params, in a type's params (parse/lits.gm).
- Migration: 213 lists in 65 files by a paren-matching script (rewrites only inside
  `fn(…)`; destructuring `a, b :: e` untouched). Two-stage: parser accepted both →
  seed refreshed → sources migrated → `::` became the error.
- Editors: tree-sitter `parameter` has optional field `const` (parser.c regenerated with
  `npx tree-sitter generate`), TextMate rule for `const` after `(`/`,`.

## 2. Borrowed results a reused buffer overwrites (s90 csv): field-path contracts (DONE)
- Redesign: a contract argument may be a field path `p.f.g` (spec §15.7). sema.gm
  `apply_contract` resolves names to field indices (`FnSig.tied_path/tied_text`,
  `inval_places: []ContractPlace`); check/dead.gm `dv_declared_inval` feeds the same
  per-path kill loop the inferred summaries already used; `tied_path` extends the owned
  anchor. ide/info.gm prints the places as written.
- std/csv: `next` `#tied(r.fields)` `#invalidates(r.buf, r.ends, r.fields)`; `header`
  `#tied(r.head)` + all five fields. Keeping a record across `next` is now a compile
  error; the header stays valid (tests conformance/check/contract_field_paths.gm).
- Limit: a field string loaded from the record (`name := row[0]`) is a new value, not
  tracked; only the record slice is caught. io `next_line` NOT annotated: its buffer is
  inline and overwritten, not freed or moved (contracts are about lifetime, §15.6).
- The std rule stays: "valid until the next call" in the first sentence, plus a keeping
  form; now also the contract.
