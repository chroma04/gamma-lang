# Recurring usability pain points (candidates for language/library changes)
Log a pain point when it recurs while writing Gamma: where, how often, and the candidate
fix. Flag it to the user. Minor ones with a clear design get implemented (CLAUDE.md).
Before flagging, check "Settled" below: those are decided.

## Open
- s93 review (decisions/082; user accepted 1-5 + dropping complex, PR #153, progress in
  082 "Status"): OOM as `!` (3,437 line-final `)!` in compiler/), one-function-per-name
  splitting modules (Waiters, WaitGroup). Fixed: `trunc` as "fits" (now `to`/`wrap`),
  error unions one level deep (union spread `..E`), `.items` (List embeds it; 2,690
  removed from compiler/). Still only proposed: `b is 'é'` never
  matching bytes, `s.show(t)` strings only to format again (376).
- Borrowed results that a reused buffer overwrites (s90, std/csv `Reader.next`): I kept
  header fields from `next()` and they were overwritten by later rows. Fixed for the
  common case by `header()` (own copy); general rule for std: a reader that reuses its
  buffer must say "valid until the next call" in the first sentence and offer a keeping
  form for the record users keep. Watch for it in future readers (TOML, regex captures).
- `?E!T` is `(?E)!T` (s91, examples/fractal.gm, once): I wrote `-> ?AllocError!()` meaning
  "maybe a result"; returning an `AllocError!()` then failed with "expected
  `?AllocError!()`, found `AllocError!()`", which reads as nonsense. Candidate: print such
  types as `(?AllocError)!()` in diagnostics, and/or a note "did you mean `?(E!T)`?". Worked
  around by passing `?Format` instead. Small; do it if it recurs.
- `x else null` on `E!?S` is `??S`, not `?S` (s91, chat example, once): I wrote
  `line := (r.next_line() else null) else break` expecting a string. Spec §10.4 now says a
  bare `null` fallback always discards the error (uniform whatever T is); conformance
  run/else_null_on_optional_result.gm. Idiom: `got := x else break; v := got else break`.
  If it recurs, consider a diagnostic note when `??S` meets an expected `S`.
- Fixed s91: std/cli had no subcommand support (csvtool example): added `cli.Command`,
  `find_command`, `commands_help` (composes after `help`; no change to `parse`, which mixes
  options and positionals, so the program takes `args[0]` as the command itself).
- No optional chaining (s91, std/toml design + doc test, twice): I wrote
  `doc.root.get("server")?.get("port")?.as_int() else 8080` expecting `?.` to chain; `x?`
  is a trapping unwrap (§10.3), so a missing table trapped. Methods can't take a `?S`
  receiver either (§7.10 resolves on the declaring module of S). Worked around in the
  library: `get(v, "server.port")` takes dotted paths and `get_int`/`get_string`/… return
  `?T`, so `cfg.get_int("server.port") else 8080`. Candidate language fix: `e?.name(...)`
  (null-propagating member access, result `?R`), §10.3 + parser/sema/both back ends; not
  minor. Watch for recurrence in json (same shape: `get(..)` then `.at(..)`).
- Choosing an output format by file extension (s91): all three image starter programs had
  the same 10 lines → added `image.Format`, `format_of`, `write` (§22.4 req. 3 "appears in
  most programs of its domain"). Done.
- Adding an intrinsic that the prelude uses needs a 2-stage build + seed refresh (s50 sys
  worker); procedure now in docs/contributing.md. Watch.


## Settled — do not re-flag (reason)
- `N: usize` in a type's parameters vs `N :: usize` in a function's (s89 trial 2): user
  decided "fine as is". The primer states the asymmetry.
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
- `str.format(...)!` (allocation fails visibly, 037). `[_]string("a")` (one construction
  syntax; note on `[...]`). `for` over a heterogeneous tuple; tuples are not sequences.
- Arena lifetimes (no ownership system, C.8). `with … on` locals (implementation detail).
- `assert` messages are runtime strings (like `trap`); format with `eprint` first.
- getpid (unique names come from `Rand`), env var set (unsafe with threads; child env via
  SpawnOptions), `Test.fail` loc (`expect(false, msg)`), `make_dir` mode (set_mode after).

Implemented in s50 (decisions/054): `else` join, const-adding coercions in `?`/`!`, array joins (if/match/for-tuple), contextual
`needs`/`handler`/`foreign`, `{0}` + `{:q}`, local struct/union, lint stale-element-pointer,
std/text Unicode trim/fields, Channel drained, Fs canonical/read_link/symlink/set_mode/
set_modified, Proc try_wait + SpawnOptions.program, pub handles, Env on threads.
