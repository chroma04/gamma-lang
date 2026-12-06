# Recurring usability pain points (candidates for language/library changes)
Log a pain point when it recurs while writing Gamma: where, how often, and the candidate
fix. Flag it to the user. Minor ones with a clear design get implemented (CLAUDE.md).
Before flagging, check "Settled" below: those are decided.

## Open
- (none) The s103 sweep (decisions/087) redesigned or rejected every open entry. Log new
  ones here with where, how often and the candidate fix.

## Settled — do not re-flag (reason)
- Blocks valued in some places only (s104, user): every block's value is its last
  expression now, incl. function bodies, `{…}` and `when` (decisions/088).
- s103 sweep (decisions/087): mask `first()` added; `break v` wraps into the `with`'s
  `?T`/`E!T`; missing forwarding clause gets a fix-it (no default); `x else null` → `??S`
  rejected (uniform per type, §16.1); `--cpu` rejected (cflags/CFLAGS, guide 04);
  core `index_of` on one-byte types searches 32 bytes at a time (`@size_of(T) is 1`);
  Debug helper cost, `fn(sink)` format args, 2-stage intrinsic builds rejected with
  reasons; `Alloc.current()` devirtualization is a perf candidate, not a pain point.
- Earlier fixes (s91-s95): cli subcommands, optional chaining, `out_of_memory`, image
  `format_of`, `b is 'é'` (also `u8('é')`), 082 items 1-8/10/11.
- Borrowed results a reused buffer overwrites (s90 csv): field-path contracts
  `#tied(r.fields)`/`#invalidates(r.buf, …)` make the kept record a compile error (087 §2).
- Compile-time value parameters: re-opened by the user s103, now `const N: usize`
  (decisions/087 §1); the declaration matches a type's `N: usize`.
- Integer limits written `T.MAX`/`i64.min` (s89, twice): §5.2 + §23.4 now name
  `@max_value(T)`; check/construct.gm `integer_limit` reports it with a fix.
Done: format template code size (s78, decisions/073: shared bodies, no language change), function value as a format value / inferred type argument is an error (s75, §16.2), stale-element-pointer through struct pointers (060), dangling-address lint + errors (044/045), pub(package) (044), composite keys
(044), `?x` (047), `[a, b]` note (045), mutated-copy lint, if-branch join (s45), flush before
blocking (049), temp array slicing (049), process-group kill + SpawnOptions env (053), `in`
joins (s48). Checked s50 as already working: `if .V(b) := x and n > 0` (§8.2 chains),
`if !e := r`, `a is not b and c`, unused constants are checked, `[_]T(…)` constants,
thread entries with fewer effects (subsumption), `?T`-in-variant diagnostic suggests `?x`,
`<` and `sort` on strings (§7.5), sorted map = std/collections/ordered_map.
By design / not worth conceding:
- Lifting into struct-typed errors, `!.V` through a struct field (071; spec §10.6, C.8).
- No shadowing (user, 045). `usize(u64)`/`.trunc` (§6.6, 32-bit targets).
- `f :: fn` only (functions are constants, second-class literals). One namespace per
  module across files. Variant at the start of a line (`T.V(…)` reads fine; §2.8).
- A name hiding a predeclared one hides it completely (§4.6); rename instead.
- `defer` may perform only `fn` ops: a helper `needs Env` could `exit` (§8.8 rationale).
- `!e` inside a nested result targets the outer error type: a type-directed choice would
  make meaning depend on the error types; the typed temporary states it.
- `make(bool|string, n)`: `make` is uninitialized storage; `make_fill` exists.
- Postfix `?` traps (that is its meaning; `try` propagates). `?string is string` (§7.6).
- `[_]string("a")` (one construction
  syntax; note on `[...]`). `for` over a heterogeneous tuple; tuples are not sequences.
- Arena lifetimes (no ownership system, C.8; decisions/084 phase 2 plans a partial static answer via lexical `with` regions). `with … on` locals (implementation detail).
- `assert` messages are runtime strings (like `trap`); format with `eprint` first.
- getpid (unique names come from `Rand`), env var set (unsafe with threads; child env via
  SpawnOptions), `Test.fail` loc (`expect(false, msg)`), `make_dir` mode (set_mode after).

Implemented in s50 (decisions/054): `else` join, const-adding coercions in `?`/`!`, array joins (if/match/for-tuple), contextual
`needs`/`handler`/`foreign`, `{0}` + `{:q}`, local struct/union, lint stale-element-pointer,
std/text Unicode trim/fields, Channel drained, Fs canonical/read_link/symlink/set_mode/
set_modified, Proc try_wait + SpawnOptions.program, pub handles, Env on threads.
