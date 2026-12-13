# Open Work & Bugs

Delete items when finished (`git log` records history). Keep items concrete and actionable.

## Standing maintenance
- Keep `CHANGELOG.md` (`## Unreleased` above `0.6.0`) and `docs/primer.md` in sync with
  language/stdlib changes.
- Regenerate `docs/std` after stdlib API changes: `gamma doc lib/std --all -o docs/std`.
- Diagnostics follow `gamma-spec.md` ch. 23; run `cli/section_citations_name_sections` after
  spec edits.

## Prioritized backlog

### Testing & robustness
- **Guide fragments:** ~60 `gamma fragment` blocks in `docs/guide/` stay unchecked because
  they use an earlier block's declarations (`first_even`, `parse_u16`, `Shape`, `Log`, ...).
  A "continues the previous block" kind in `doc_examples.gm` would let them type-check.
- **Differential testing coverage:** areas covered: generics, strings, effects, fibers,
  memory, enums (`program/enums.gm`), control (`program/control.gm`: `#bits`, slices of
  structs, labeled loops, iterator unwinding, `defer`/`errdefer` order). Not yet: `#simd`/
  `#vec`, floats beyond leaves, `#soa`, closures escaping loops, `with` labels. Extend the `memory` oracle whenever
  §15.6/§15.7 dead-value rules grow. New areas pick on/off with their own `rng.new(seed ~ K)`
  so other seeds keep their programs.

### Generics gaps (found by stress tests; reported, not crashes)
- **Computed compile-time arguments:** `Inner(N + 1)` in a field type and `rec(n - 1)` in a
  generic body are "not supported yet" (`const_hook` in `check/consts.gm`). For `usize`,
  could reuse `LenExpr` (as `[N + 1]T` does) via `length_hook` in `sema.comptime_value`.
- **`#bits` structs as compile-time values:** eval cannot build `#bits` values
  (`eval/eval.gm` "`#bits` structs"), so they are excluded from §16.5; pass `U` instead.
- **Field defaults naming value params** (`struct(N: usize) { len: usize = N }`): an error
  by design, but `[N]u8(..0)` as a default also reports a spurious "unknown name `N`".

### Tooling & platforms
- **Safe mode on Windows/macOS:** Peregrine Fil-C (Cosmopolitan APEs) passed 845/891
  conformance tests previously but lacked `ucontext` (fibers). Re-evaluate when upstream
  Fil-C adds fiber/ucontext support.
- **32-bit freestanding targets (`thumbv7em-none-eabi`, `riscv32-unknown-none-elf`):**
  blocked on `__int128` check in `compiler/driver/native.gm` (~50 uses in `cgen/` + ~37 in
  `runtime/`). Needs software `i128`/`u128` struct fallback when C compiler lacks `__int128`.
- **Desktop-only / release items (user-owned):** verify `v0.6.0` tag; real Zed extension
  smoke test; package registry, hosted website, Homebrew, macOS signing, extension
  marketplaces, FreeBSD testing.

### Evidence-gated (do NOT build without real usage demand)
- **Compile-time memory safety phase 4:** `#keeps` store tracking, wrong-allocator free
  checks, `with ... on` kills, merging `escape.gm`/`dangling.gm`.
- **Stdlib follow-ups:** `std/big` subquadratic D&C `to_string` (currently O(n²)), negative
  bitwise ops; `std/http` `Date` header, keep-alive, threaded server.
- **Language / perf:** `fn(sink)` format args; splitting `gamma-spec.md`; compiler
  `bigint` (value API) vs `std/big` (in-place API) unification; `HashMap` `Slot` reorder
  (`state` last using `@offset_of(Slot(K, V), state)` — now supported by the compiler;
  safe to apply in `lib/core/map.gm` once the refreshed seed is committed).

## Open bugs
- *(none known)*

## Allowed backend differences
- `print("{}", bytes)` on `[]u8` writes raw bytes (§21.6.1).
- Stack-overflow backtrace depth differs between interpreter and C (different frame sizes).
- UB programs in Checked/Fast modes may exit with different signals (139 vs 134).
