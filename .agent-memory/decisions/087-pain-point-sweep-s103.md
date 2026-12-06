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

## 8. 082 leftovers
- `b is 'é'`: DONE already (s94); checked s103 that `B :: u8('é')` and `c: u8 = 'é'` are
  errors too (the missing `B: u8 : 'é'` form no longer exists). Closed.
- Item 9 `fn(sink)` format args: REJECTED. Re-checked s95: the `.show(` calls are
  diagnostics, dumps and cgen hash keys that need a `string`; none on a clean build's
  path. A second-class value in a rest tuple would need a new escape rule for no
  measured gain. Reopen only with a profile showing string formatting on a hot path.

## 9. Small helpers costly in Debug (s96 json): REJECTED as a language issue
- Debug's per-call frame, backtrace link and 0xDD poison are what Debug is for (§1.4,
  trap reports with call chains). Measure in Checked/Fast (where gcc inlines);
  `#inline` exists for a helper on a Debug-hot path. Cheaper leaf frames would trade
  away backtrace entries; not worth a mode-specific rule.

## 10. Adding an intrinsic the prelude uses needs a 2-stage build: BY DESIGN
- Inherent to self-hosting from a seed; procedure in docs/contributing.md ("The bootstrap
  seed"); done three times this session (const params, mask first). Closed.

## 11. `Alloc.current()` through the vtable (binary-trees ~12%, 086): not a pain point
- The design (allocation as an effect handled by an `Allocator` value, §15.2) stays.
  Devirtualizing a `with a.allocator()` whose value is known is an optimization; it
  stays a perf candidate in roadmap/next.md, to be done with a profile, not a language
  change.

## 12. `index_of` on `[]u8` a plain loop (086): core specializes by size (DONE)
- No language change: lib/core/slice.gm `index_of` starts with `if @size_of(T) is 1`
  (a constant per instantiation, folded by the C compiler) and searches with a private
  `index_of_byte` (32-lane `#simd`, `first()`). Valid because every one-byte `Eq` type
  compares as its byte (integers, bool, u8-tagged enums, 1-byte structs/arrays).
  std/str `find_byte` deleted (find's one-byte path calls `index_of`).
- Measured (Fast, baseline x86-64, 1 GB absent byte): 94 ms vs 292 ms = 3.1×. Works in
  the interpreter and in compile-time evaluation (`AT :: "…".index_of('w')`).
