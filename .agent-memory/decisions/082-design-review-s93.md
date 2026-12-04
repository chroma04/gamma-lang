# 082 Design review (s93, 2026-12-03): ACCEPTED in part, implemented in PRs #153 and #154
User asked for an opinionated whole-language review (spec + all Gamma in the repo). The
report went to the user in chat; this is its actionable record. Counts are from
`grep -rE --include=*.gm` over compiler/ lib/ examples/ (tests/ excluded unless noted) at
commit 6cfff94. Re-run the greps before acting; a count is the evidence.

## Status (PR #153)
User: "get started with the five big ones (1-5 below), and drop complex numbers".
- DONE complex dropped: no `j` literals, no `Untyped.Complex`/`VarKind.Complex`, no
  core/complex; `std/complex` declares generic `Complex(T)` + add/sub/mul/div/neg/scale/
  conj/abs methods. Seed refreshed for it (the old seed loads core/complex.gm: to build
  with an old seed, restore that file temporarily; gamma1 no longer needs it).
- DONE 2 narrowing: int→int `to` = TIR `Builtin.Narrow` (cgen `narrow_fits` 64-bit
  compares, skipped when the source range is within; interp/eval trap "integer conversion
  out of range"); `wrap` = old `Trunc`; int `trunc/round/floor/ceil` error, fix → `wrap`
  (check/methods.gm integer_rounding). Migration: `gamma fix` + scripts; `to` where it
  fits, `wrap` near `>>`/`&`/hash/bytes and in bigint/interp word code/eval/std hash,
  random, big, math, compress. Two-stage build + seed refresh. Measured (callgrind, `check
  compiler`): +3.0% Ir (2.020G vs 1.961G for an all-`wrap` build) after `#inline` on
  parse `bump` (one check had tipped gcc's inlining there: +5.1% before); wall clock min
  0.570-0.575s vs 0.576-0.578s, no measurable difference. Kept.
- DONE 5 union spread: grammar `variant | '..' type` (ast.UnionMember.Spread, parse/lits.gm);
  sema/adt.gm `union_kind` expands spreads transitively (tags sequential, duplicates named
  in one error per spread), AdtInfo.spreads (substituted in instantiate_adt),
  `spreads(f, e)`/`spread_variant(e, f, i)` (by name). Lifting: check/optionals.gm
  `LiftResult.Spread` (ambiguous if a variant also carries E), TIR Coercion
  `Spread`/`SpreadErr`; cgen/interp/eval switch on the tag. Not a value conversion. No
  seed refresh (compiler doesn't use it). Tests conformance/{run,check}/union_spread*.
- DONE 4 using slice: sema/adt.gm accepts `using x: []T`; check/expr.gm `using_slice(cx, b)`
  (follows the using chain, sees through one pointer) used by index_value, slice_of,
  field_of fallback, method_call step 4 (only names in SLICE_FNS + get/get_ptr/first/last,
  so other misses still say "type `S` has no method"), for_each_value, in_expr, coerce
  (S/^S → []T) and generic_call (slice param binds from the slice). `embeds` refuses a
  slice (no ^S → ^[]T). List is `pub using items: []T`. Lint `needless-embedded-field`
  (sema.needless_embedded, filled by check/expr.gm note_embedded_read at the same sites,
  not for coercions/values; skips when the struct has its own `len`/`ptr`); `gamma lint
  --fix` migrated compiler (2690), std, examples, harness, difftest. Two-stage build +
  seed refresh. Remaining `.items` are arguments/values (`extend(x.items)`) or other
  types' plain fields.
- DONE 3 type namespaces (additive): parse/items.gm `parse_type_member` makes a Binding
  named "T.f" (the dotted name is the scope key, so it never collides; fmt/doc print it
  as is); sema/fnsig.gm `namespace_owner` checks T is this module's struct/union, no
  variant f, not from_tag/make/load; a receiver-taking T.f is a method candidate (dup
  with free f → existing "two methods" error). check/methods.gm `type_member`,
  `namespace_member` (T, m.T, bare generic G; not `G(args).f`), module_method prefers
  T.f taking the receiver, call `T.f(…)`, value `T.f` (expr.gm field). Lint naming
  checks the part after the dot. Waiters/WaitGroup folded back (modules deleted).
  NOT done (deliberate): free functions stop being method candidates; that is a
  migration of every method in std/compiler for little gain now; revisit with evidence.
- CI fix: `.to(usize)` in core io_result trapped on wasm32 for packed results
  (next_entry kind<<32, proc read/wait, seek, stat): those use `io_value` (raw i64).
  Tree-sitter grammar: `variant_spread`; parse-corpus must pass on every repo file.
- DONE 1 OOM-as-esc (s94/95). Design as built:
  `Alloc :: effect { current: fn() -> Allocator; exhausted: esc(size, align) -> never }`.
  `handler Alloc for Allocator needs Alloc` FORWARDS exhausted (first version trapped:
  json.parse's internal `with arena.allocator()` then overrode a caller's recovery
  handler; std_json conformance test caught it). Roots that trap: `Trapping`/`trapping(a)`
  (pub), `default_alloc()` (codegen.gm entry_point provider), `CleanupAlloc` (defer
  statements; func.gm `cleanup_alloc_with`). Test runner: `trapping(TRACKING)` → OOM =
  test failure. `out_of_memory(f: fn() needs Alloc) -> bool` in prelude (pain point:
  the 4-line recovery literal recurred in http, tests, examples).
  Effect-free code that grows owned structures: `with trapping(x.allocator())` (fiber,
  channel, deinit fns that `free` through a stored allocator). Checker: effect_check.gm
  says "this handler passes `Alloc` on…; install `trapping(…)`" (FnCx.passing_on: with
  handlers whose clauses perform the effect they handle). generic.gm
  report_cannot_infer: "`ok` takes a result, but this is T" + fix removing `ok(…)`.
  optionals.gm: "remove `!`/`try`/else" fixes. Handler decl `exits` (break scan) in
  HandlerDeclInfo so `with x { return … }` ends a function.
  Gotcha: `break v` from a clause is not coerced to the with's type (E!T vs T): annotate
  the binding (`r: E!bool = with …`). Clause params can't shadow locals: `exhausted(_, _)`.
  Removed: AllocError, fs/io.ReadError, process.RunError (→ IoError), csv.Error wrapper
  (ParseError renamed Error), Memory/Alloc variants everywhere.

## Proposals, ranked (each: evidence → change → cost)
1. **Out-of-memory is context, not a result** (C.1's own rule: who decides? the installer).
   3,437 lines in compiler/ end in `)!` (~4% of lines; push 768, extend 463, format 253);
   156 `AllocError!` signatures; a zoo of `{X, Alloc: AllocError}` unions with three
   spellings (json.WriteError.Memory, csv.Error.Alloc, examples' Failure.Mem); 19
   `else return !.OutOfMemory`; calc example wraps OOM 3×. Change: `Alloc` gains
   `exhausted: esc(size, align: usize) -> never`; allocating fns and container growth
   become infallible `needs Alloc` (push then needs Alloc: honest); default handler traps;
   local recovery = a local `handler Alloc { current() => Alloc.current(); exhausted(_, _) =>
   break !.OutOfMemory }`. Cost: big migration (std + compiler), §15.2/§21.2/§21.5/§22.5.
2. **Integer narrowing vocabulary mirrors the overflow flavors.** 957 `.trunc(` vs 0
   `.checked(T)?` and 4 `.checked(T) else`: `trunc` is used as "I know it fits" and wraps
   silently (`5_000_000_000u64.trunc(u32)` = 705032704, verified); `fs.read_all` does
   `size.trunc(usize)` (wrong on 32-bit). `x.trunc(T)` on floats is checked, on ints it
   wraps: same name, opposite safety. Change: int→int `x.to(T)` checked (traps, §18.2),
   `x.wrap(T)` modular, `x.sat(T)`, `x.checked(T)` → `?T`; float `trunc/round/floor/ceil`
   unchanged. Then audit every `.trunc(` (most become `.to(`).
3. **Types are namespaces, like effects.** Method rule + one function per name per module
   forced std/fiber `Waiters` and std/thread `WaitGroup` into their own modules (comments
   at fiber.gm:123, thread.gm:176) and names like `close_dir`/`close_listener`. Builtins
   already have `Dir.from_tag`, `B16.load`, `T.make`. Change: declare `Waiters.deinit :: fn(…)`;
   methods = functions in the type's namespace; free functions stop being method candidates
   by first-parameter type. Also lets §7.10 rule 2 fold into rule 3 (builtin methods are
   already plain Gamma in lib/core/slice.gm).
4. **`using` on a slice field** promotes indexing, `len`, slicing, `for`, slice methods.
   4,953 `.items` (1,502 `.items[`, 987 `.items.len`, 517 `for … in x.items`). List and
   user containers get `l[i]`, `l.len`, `for x in l` with the cost visible in the decl.
5. **Union spread for error composition**: `LoadError :: union { ..fs.ReadError, Parse: P }`;
   a spread union's value lifts by variant name. `try fs.read_all()` into a program union
   fails today (§10.6 is one level). Do after 1 (it removes most Alloc unions first).
6. **Unwrap/chain sigils**: one force-unwrap `x!` for `?T` and `E!T`; `e?.f(…)` null-
   propagating member access (pain point logged twice, s91); bare postfix `?` becomes an
   error naming `try` (Rust's `f()?` today compiles and traps instead of propagating).
   DONE s94: parse/expr.gm (`?` + `.` → `OptLink`, whole postfix run wrapped in
   `OptChain`; bare `?` → error + fix `!`, parsed as `Unwrap`); check/optionals.gm
   `opt_link`/`opt_chain` desugar to nested `if v := x` (`FnCx.chain_links`). Chain of `()`
   or `never` is `()`. ast `ResUnwrap`→`Unwrap`, `OptUnwrap`→`OptLink`.
7. **`?E!T` without parentheses is an error** (P4, like mixing `and`/`or`); pain point s91.
   DONE s94: parse/types.gm `check_optional_error` (type and expression `Bang` positions).
8. **Non-ASCII character literal at a type narrower than 21 bits is an error**: `b is 'é'`
   over string bytes compiles and never matches (verified). Rust rejects `b'é'`.
   DONE s94, narrowed to 8-bit types: u16 legitimately holds a UTF-16 code unit ('é').
   check/finalize.gm `note_char` (spans in `FnCx.wide_chars`) + `byte_char_error`. Misses
   only `B: u8 : 'é'` (that form goes with item 11).
9. **Second-class `fn(sink)` values as format arguments** (rest tuples live only for the
   call): 376 `s.show(ty)` in compiler/ allocate a string just to be formatted again.
   RE-CHECKED s95, NOT DONE: of 339 `.show(` in compiler/, ~210 are in diagnostic text,
   the rest in `gamma decls/tir` dumps, tests, and cgen name keys (helpers.gm, names.gm,
   views.gm, consts.gm), which need a `string` anyway (hash keys, once per type). None is
   on the path of a clean `check`/`build`, so the allocation motive is gone. Revisit only
   if a profile shows formatting through strings on a hot path.
10. **`with` should show which effects it installs** when a type handles several:
    `with &lo` (io.ListOut) takes Out and Err; `system_io()` six. Adding a `handler E for T`
    silently changes distant `with` sites (P5). Candidate: `with Out: &lo`, required only
    when the type has more than one declaration.
    DONE s94: `with E1 + E2: h` (ast WithExpr.installs; parse/stmt.gm `parse_installs_opt`
    scans names/./+/brackets up to a depth-0 `:`); check/handlers.gm `installed_decls`,
    `report_unnamed_installs` (fix inserts the list); program.gm re-selects instantiated
    decls by the chosen effect ids. Prelude `SystemIo` effect set; struct renamed
    `SystemIoHandlers`. Measured first: 12 distinct sites + the prelude test runner.
11. Small: `resume k, v` / `k.cancel()` instead of A.7 rule 10 (scheduler example binds
    `r := self.next()` first); drop `x: T : e` (`X :: usize(4096)` already types it; 130
    uses); patterns' `:=` binds immutable names while statement `:=` is mutable.
    DONE s94: `resume k` / `resume k, v` (parse/expr.gm `parse_resume`), `k.cancel()`
    (check/methods.gm → handlers.gm `cancel_call`); keyword `cancel` removed (31 left;
    tree-sitter, editors, play.js updated). Migration script idea: text rewrite of the last
    call group, since every old `resume X(…)` was the call form.
    DONE s94: `x: T : e` is a parse error with a fix to `x :: T(e)` (parse/stmt.gm
    `report_typed_const`; type members accept only `::`). check/call.gm `conversion` folds
    any untyped literal tree first, so `f64(1 << 100)` stays exact. doc/collect.gm
    `constructed_type` keeps `X :: u8(3)` / `[N]T(…)` a Const (was read as a type alias).
    fmt/classify.gm lost its second-colon spacing. Migration: 83 files; `[N]T :` with a call
    initializer became a plain call (construction is not conversion).
    Pattern `:=` mutability, s94: kept immutable (a copy that changes reads as changing the
    matched value); instead tir.LocalDecl.origin (Binding/Param/Pattern) lets
    check/assign.gm `assignable_name` explain and suggest `v := x`. Spec §8.2, §9.2.

## Drops proposed (unused or privileged)
- Complex numbers as a language feature (`j` literals, complex untyped constants, complex
  literal inference, operators on a core struct): 1 example (julia.gm) + std/complex; the
  checker's hottest entry (`check/expr.gm` `expr`) special-cases complex constants; and it
  is the core privilege C.8 refuses `in` ("a privilege no library type could have").
- `[E]T` enum-indexed arrays: 0 uses outside tests/. `#simd`: 0 uses in lib/ or examples/
  (keep: table stakes for a C replacement, but dogfood it in std/str, hash, compress).
- `?x` pattern + `present-only-binding` lint, if implicit unwrap is limited to the top of a
  binding condition (consider only).

## Hygiene (no design question; any session may do these)
- 1,020 `[usize(x)]` index conversions in compiler/ are redundant (§7.9 takes any unsigned
  type); 375 `return ()` where `return` or falling off the end does. A `gamma lint` rule
  with a fix, then run it. Inline-tuple `in` members qualified needlessly (`ast.BinOp.Range`).
  DONE s95: lint `needless-qualified-member` (check/seq.gm `note_qualified_member` →
  `Sema.needless_qualified`; not for pattern members, optional elements or `T.f`
  namespace functions); compiler migrated (222; none in lib/examples).
  DONE s94: lints `needless-index-conversion` (check/index.gm `index_operand` →
  `Sema.needless_conversions`) and `needless-unit-return` (lint/syntax.gm); repo migrated.
  Bare `return` in `E!()`/`?()` fns was rejected against §8.7: fixed (check/jumps.gm
  `bare_return_value`), which needed a staged build. Migration tip: `lint --fix` on the
  compiler falls back to one fix at a time (hours) once a round breaks the build; apply
  the `--diag-format=json` fixes with a script instead and check once.
- DONE (s94): spec version wording (§1, §1.1), §20.3 cite, §20.1 library intrinsics;
  check/intrinsics.gm now says "unknown intrinsic" / "internal to the core and standard
  libraries" instead of "gamma cannot check intrinsic".
- Spec is 353 KB; §21.7's OS API detail and §22's governance belong in a library spec.
  NOT DONE s95: spec is 363 KB, §21.7 is 10.8 KB (3%); a split breaks `gamma spec` section
  numbers and cross-references for little gain. Revisit if the spec's size hurts readers.

## Settled, so not proposed (reasons in the report)
Traits, operator overloading, shadowing, effect inference for private functions, string
`+`, implicit widening in expressions, exceptions, `is` for equality, `~` XOR, `^` pointers.
