# Recurring usability pain points (candidates for language/library changes)
Log a pain point when it recurs while writing Gamma: where, how often, and the candidate
fix. Flag it to the user. Minor ones with a clear design get implemented (CLAUDE.md).
Before flagging, check "Settled" below: those are decided.

## Open
- s93 review (decisions/082; user accepted 1-5 + dropping complex, PR #153, progress in
  082 "Status"). Fixed: OOM as `!` (now `Alloc.exhausted`), one-function-
  per-name splitting modules (`T.f :: fn`), `trunc` as "fits" (now `to`/`wrap`),
  error unions one level deep (union spread `..E`), `.items` (List embeds it; 2,690
  removed from compiler/). Still only proposed: `b is 'é'` never
  matching bytes, `s.show(t)` strings only to format again (376).
- Vector masks have no "index of the first set lane" (s96, std/str find, once): the
  candidate loop tests all 16 lanes after `.any()`. Candidate: mask `first() -> ?usize`
  (movemask+ctz); would also enable deflate's match-length compare (083). Add only if a
  second use appears.
- Small helper fns are costly in Debug builds (s96, std/json masks): frame + backtrace +
  0xDD poison per call; inlining the expression made Debug parse 1.8× faster. Not a
  language issue; consider cheaper frames for leaf fns without locals' addresses taken.
- Borrowed results that a reused buffer overwrites (s90, std/csv `Reader.next`): I kept
  header fields from `next()` and they were overwritten by later rows. Fixed for the
  common case by `header()` (own copy); general rule for std: a reader that reuses its
  buffer must say "valid until the next call" in the first sentence and offer a keeping
  form for the record users keep. Watch for it in future readers (TOML, regex captures).
- `x else null` on `E!?S` is `??S`, not `?S` (s91, chat example, once): I wrote
  `line := (r.next_line() else null) else break` expecting a string. Spec §10.4 now says a
  bare `null` fallback always discards the error (uniform whatever T is); conformance
  run/else_null_on_optional_result.gm. Idiom: `got := x else break; v := got else break`.
  If it recurs, consider a diagnostic note when `??S` meets an expected `S`.
- Fixed s91: std/cli had no subcommand support (csvtool example): added `cli.Command`,
  `find_command`, `commands_help` (composes after `help`; no change to `parse`, which mixes
  options and positionals, so the program takes `args[0]` as the command itself).
- Optional chaining: fixed s94 (`x?.f`, §10.3).
- OOM recovery handler literal (s95, 4 lines, recurred in std/http, examples/allocators,
  6 conformance tests): added core `out_of_memory(f) -> bool`. Watch: `break v` from a
  clause is not coerced to the `with`'s type (`E!T` vs `T`): needed an annotation once
  (example2_editor); generalize if it recurs. Every custom `handler Alloc for T` needs a
  forwarding `exhausted` clause (`=> Alloc.exhausted(size, align)` + `needs Alloc`): 2
  sites; consider a forwarding default for `esc` ops only if it recurs.
- Choosing an output format by file extension (s91): all three image starter programs had
  the same 10 lines → added `image.Format`, `format_of`, `write` (§22.4 req. 3 "appears in
  most programs of its domain"). Done.
- Adding an intrinsic that the prelude uses needs a 2-stage build + seed refresh (s50 sys
  worker); procedure now in docs/contributing.md. Watch.


- Benchmarks Game (s102, decisions/086). Fixed: named scalar constants not folded
  (lowered to values), no realloc for growing buffers (allocator `remap`), regex and
  bigint slowness, no run-time byte shuffle (`v.swizzle`), one-byte `str.find` (32 lanes).
  Still open, flag if recurs: `index_of` on `[]u8` is a plain loop (3.3 GB/s; callers
  must know to use `str.find`; core generics cannot specialize on `T is u8`);
  `#simd` code needs `CFLAGS=-march=…` to get SSSE3+ (Gamma targets baseline x86-64):
  candidate `gamma build --cpu=native|x86-64-v2`; mask `first()` still missing (C used
  movemask+ctz in fannkuch's count step); arena allocation through `Alloc.current()`
  vtable costs binary-trees ~12% (devirtualization idea, 086).

## Settled — do not re-flag (reason)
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
