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

## 3. `break v` from a clause not coerced to the `with`'s type (s95 editor): FIXED
- A `break v` to a `with` (clause of a handler literal, or its label) now wraps into the
  `with`'s `?T`/`E!T` as a `return` does (spec §12.7.1 "The `with`'s value").
  check/handlers.gm `wraps_into` + rewriting the break's value node in place
  (`HandlerBreak.value`, `LabelBreak.value`); a literal bound with `::` and installed
  twice is not wrapped twice. Handler-declaration clauses still need the exact type (one
  declaration serves many `with`s). Test run/with_break_wraps.gm.

## 4. Forwarding `exhausted` in every custom `handler Alloc for T`: fix-it, no default
- Rejected a forwarding default: the `Alloc` handler is where OOM policy is decided
  (§15.2, 082 item 1); a silent default would decide it unseen. Instead any handler
  declaration that `needs` the effect it handles gets, for a missing non-`ctl` clause, a
  note + fix inserting `op(self, a…) => Eff.op(a…)` (check/handler_decls.gm
  `missing_decl_clause`; harness fix `fix_forwarding_clause`).

## 5. `x else null` on `E!?S` is `??S`: REJECTED (principled)
- Flattening for a bare `null` would make `else null` mean different things per type,
  and inside a generic body with `T = ?S` per instantiation, against "checked once"
  (§16.1). The mismatch error already shows `?S` vs `S`. Idiom stays in the guide.

## 6. `#simd` needs `-march`: no `--cpu`, documented instead
- `cflags` in a `gamma.toml` profile and `CFLAGS` already carry it; a portable `cpu` key
  would need a per-compiler/per-target mapping (x86 `-march`, aarch64 `-mcpu`, wasm
  `-msimd128`) for one benchmark. Guide 04-types.md now says how (x86-64-v3, native).

## 7. Mask `first()`: DONE (second use appeared: core `index_of`, fannkuch count)
- `m.first() -> ?usize`: TIR `Builtin.MaskFirst`; cgen/vector.gm `vec_mask_first` (8-byte
  words, ctz on little-endian, clz minus padding on big-endian, chosen by
  `__BYTE_ORDER__`); interp/vector.gm loop. Test run/vector_mask_first.gm (2..64 lanes).
  s390x path only exercised by the CI lane.
