# Settled Design Decisions

Do not re-litigate these without explicit user direction. Rationale contributors need lives
in `docs/design/` (one doc per topic; spec Appendix C only indexes them, and spec asides stay short).

## Architecture
- **C is the default backend, plus an own native one for build speed (no LLVM):** C gives
  portable ABI/FFI, cross-targets (x86-64, aarch64, s390x, Windows MinGW, WASI, freestanding),
  native GIMSO Safe mode, the seed, and Clang/GCC optimization. The `llvm` branch prototype
  stays unmerged (≈2% gain, miscompiles once optimized). The user asked (Dec 2026) for
  `compiler/native/` (`--backend=native`, after FTLC's design): x86-64 Linux first, then AArch64 Linux, Windows, macOS and WASI (opt-in). Its goal is
  build time; aim run time at ~Clang `-O3`, not past it. The runtime stays C, precompiled
  and cached; `cc` links. Both stay (user decision): native for Debug
  turnaround, C for shipping, other targets and the seed (Safe: C by default, native on request); it is the Debug default on x86-64
  Linux, and what it lacks or `CFLAGS` falls back to C without a message.
- **Self-hosted C seed bootstrap:** Rust reference implementation retired (`rust-reference-final`).
  `bootstrap/seed/` holds the compiler's own split C units so building requires only `cc`.
- **Backends must agree:** C, native and interpreter
  (`--backend=interp`, `repl`). Any observable difference (outside `backlog.md` allowed list)
  is a bug.
- **Schedule/I-O fuzzing lives in the interpreter only (`--seed`):** it owns the scheduler
  (coroutines on one host thread), so a seed reproduces exactly; the C backend's OS threads
  cannot. Unseeded runs keep `SLICE` turns, so default output never changes.
- **One big-integer implementation:** `compiler/bigint` is a value-API wrapper over `std/big`
  (each result `copy`'d into the current allocator: a `std/big` number grows through the
  allocator it was made with, which may be a shorter-lived arena). Keep `Int` opaque there
  (`v` field) so `x.add(y)` can never resolve to `std/big`'s in-place `add`.
- **A root without `main` is a library for checking tools:** `check`, `tir`, `lir`, `fix`
  check it with its tests (as `test` does); only `build`/`run` demand `main`. The
  `doc_examples` suite relies on it: a ```` ```gamma ```` block without `main` must type-check.

## Language design (settled)
- **Every line reads on its own** (user's call): multi-line raw strings are `\\` lines (Zig's
  prefix, but the last line ends in `\n` too: 92 of our 101 did), backticks end on their
  line, no `/* */` (not even on one line: too niche). The string's token span includes its last
  line terminator, so fixes and lints that insert after or splice an expression stay correct;
  tools that glue text after user input must start a new line (`repl`).
- **No shadowing:** local/parameter shadowing is a compile error everywhere (including nested
  blocks, loops, and patterns).
- **Explicit conversions & equality:** `is`/`is not`, `and`/`or`/`not`; no `==`/`!=`/`&&`/`||`/`!`.
  No implicit numeric casts, no `as`; lossless `T(x)` vs explicit `.to`/`.wrap`/`.checked`/`.sat`.
  `usize` != `u64` (32-bit target portability).
- **Refutable patterns match with `=`** (user's call): `P = e else d`, `if P = e`, `while P = e`.
  `:=` looked mutable and annotatable, `P : e` reads badly. Names, `_`, field paths and lists
  of them before `=` are always places (`pattern_binds_ahead`), so `if c => a.b = 1 else …`
  stays an assignment and `if x = 1` an error suggesting `is`.
- **Type changes are conversions, never builtins:** enum to tag is `T(e)` (any enum, payloads
  dropped; `.tag()` removed), integer to simple enum is `?E(x)` (any int type; `from_tag`
  removed; both have `gamma fix` rewrites). Conversion target is the operand's expected type
  (non-numeric targets only; numbers keep the literal-only rule). Any type may be a target if
  parenthesized: `(^fn() -> T)(f)`. An error converts to an enum it lifts into (`F(e)`, any `E`,
  integers included) and `E1!T1` to `E2!T2` part by part (user's call); implicitly only the error
  lifts. `?A` to `?B` too, and `T(x)` converts then wraps; wrapping wins over part by part.
  `convert_part` in `check/call.gm` makes a `match`, so no back end knows of it. Deliberately
  not conversions: enum/`#bits` to float, arrays and tuples element by element, `^fn` to `rawptr`.
- **Type literals are block-like in expressions:** `struct`/`enum`/`union` literals take no
  postfix ops (`(struct { … })(…)`, `[2](struct { … })(…)`), like `(if …) + 1`.
- **`---` is a literal for an unspecified value** (user's call), typed by context like `null`;
  uninitialized memory is only a permitted representation. `T(---)` works for numbers and type
  parameters; aggregates keep construction rules (`P(---)`, `[4]u8(---)` stay errors).
  No rule of its own in spreads (user's call): `[N]T(..---)` is a fill at `T`, as `..null` is;
  `(u8, u8)(..---)` has no type to take and is an error.
  Optimized C writes unassigned parts as zero (≤64 bytes) or freezes them with an empty
  `asm` `"=m"` (`GM_UNSPECIFIED`, `leave_unspecified` in `cgen/func.gm`); no measured cost.
- **`=>` bodies everywhere a block body is:** `if`, `while`, `for`, `with`. In heads,
  `or name =>` is not a capture (the `=>` starts the body); parenthesize a capture there.
- **Soundness goes through Safe builds** (user's call): the promise is §18.7 "Soundness"
  (defined, traps or diverges, without foreign code and `@asm`), not a static one, which would
  need regions/ownership and unsafe blocks. Every mode guarantees only handled performs and
  live captures. So second-class values never move outward: no `fn(…)` operation results,
  `ctl` parameters, effect type arguments, `break`/`with` values, or block values using the
  block's locals (`check/escape.gm` `second_class_exits`); `cast` never drops effects. A new way
  for a value to leave a scope must be added to those rules. Lowering that drops a check
  because a type bounds a value must keep it in Safe if `cast`/`union` can forge the value
  (`tag_unproven`). `proofs/` proves the core. Constants cannot
  depend on addresses (`EvalTrap.no_address`), while at run time `addr` needs no effect: user's call
  (making it a `Sys` effect would touch 71 compiler files and every allocator). An `fn` clause may perform outer `esc`/`ctl` (user's call).
- **No user-defined traits/interfaces (§16.9):** generics use closed `where` predicates
  (`Eq`, `Ord`, `Int`, `Float`, `Plain`, `Num`). Dynamic polymorphism uses `fn` params,
  vtable structs of `^fn`, or effect handlers.
- **Plain data follows visibility (§5.19, user's call):** `Sema.is_plain(t, module)` =
  `any_bits_valid` and no `hidden_inside`; `Plain(T)` is checked in the module giving `T`.
  Rejected: a `#sealed` attribute (forgetting it is a silent hole), and private = never plain
  (breaks a module's own `---`). §16.5 value params use `any_bits_valid` only (a
  representation question). `Thread` keeps a private handle; arrays hold `?Thread`.
  `#soa` slices follow it: `T.make` plain only, `T.make_fill` any `S`, `T.make_unchecked` for
  containers (`soa_list`). A `[^]T` container gets there with `cast`, which a `#soa` has no form of.
- **Syntax:** `;` sequences expressions, `,` separates lists, newlines are whitespace;
  `enum` (tagged) + `union` (C untagged, `#c_union` removed); `or`/`and` on `?T`/`E!T`;
  `p?`/`p!` patterns; single bare-name pattern semantics; `const N: usize` compile-time value
  parameters; anonymous structs; type functions; `resume(k, v)`; `@target`.
- **Compile-time value types (§16.5):** ints, floats, `bool`, simple enums, and arrays/
  tuples/structs of those, plain `#bits` structs (keyed by the packed integer, `pack_bits`;
  enum fields excluded since variant index is not the tag); `string` and `^fn`/`?^fn` only
  as the whole type. Computed args: `usize` ones a `LenExpr` expresses compare structurally;
  others are `TyKind.Computed(id, ty, args)` (`computed_arg`/`eval_computed` in
  `check/consts.gm`), keyed by (module, text, type, scoped params), evaluated in `subst`
  via `computed_hook`; `subst` must not evaluate for the `template_marker` probe.
  Field defaults may name the struct's params: checked once with `scope_adt_params`
  (`generic_default`), evaluated per instance (`instance_default`, cached by span+inst);
  in a generic body via `.Builtin(.InstanceDefault)` resolved in `mono_expr`.
  Checked at the declaration (`comptime_type_problem` in `sema/generics.gm`). Keys are
  canonical bytes (`-0.0` = `0.0`, one NaN); `check/program.gm` `key_expr` rebuilds the TIR
  constant per instance and `sema` `key_text` registers how type names show it. `?P` infers
  from a non-optional argument (§16.2). A generic type applied to arguments in value
  position is reported as a type ("found the type `Buf(10)`"); the construction hint is
  only for all-named arguments that do not form a type.
- **Temporaries in constant initializers are static (§15.1, §17.4):** a temporary array a
  constant/`#global`/default/compile-time-local initializer holds (outside fn-literal bodies,
  which reset `FnCx.const_init`) is `ExprKind.StaticTemp`, a static eval cell, so
  `TOOLS :: [_]Tool((flags: [_]string("-O2")))` works. Every such temp is static, even in a
  nested block of the initializer: it runs once, so nothing can dangle.
- **Effects & handlers:** `needs A + B`, `needs not` for pure foreign functions; ops always
  qualified except bare `yield`; `fn` ops may declare constant default results (§12.1);
  `defer` may perform only `fn` ops (a helper `needs Env` could `exit`, §8.8).
- **Memory safety without a borrow checker:** compile-time must-analysis for dead values
  (§15.6–§15.7, `#tied`/`#invalidates`, constant bounds §7.9) + may-mode lints + native
  GIMSO InvisiCaps `--mode=safe` (`cgen/safe.gm`, `runtime/rt_safe.c`) for runtime memory
  safety across all C targets including native fibers. C code is not checked (link ASan-built
  libraries for that, `etc/tools/test-asan.sh`): pointers from C get the bounds of the object
  they point into if it was given to C or is a `malloc` block (64-bit Linux/macOS/Windows), else C's memory
  unbounded. Freed memory waits for all threads (QSBR), not in a fixed-size quarantine,
  which a slow thread could outlast. No ownership/borrow checker and no
  stdlib handle pool (use guide idioms).
- **Errors & allocation:** OOM performs `Alloc.exhausted` (traps by default; `out_of_memory`
  recovers, §15.2) rather than making every allocation return `E!T`. Postfix `?`/`!` always
  traps (`try` propagates and lifts into wider enum errors).

- **`never` rules follow from "no values" (§5.17):** `no_values` in `check/exhaust.gm` drops
  impossible constructors (cached in `Sema.no_values`; pointers and type params count as
  inhabited); `never` lifts into any error type (`Coercion.NeverErr`). `P := e` with any
  irrefutable pattern is `StmtKind.LetPat`, a one-arm `match` whose names are copied out.
  Conversions between same-sized-set types (unit types, `never!T`/`T`, `?never`/`()`,
  `()!T`/`?T`, `?()`/`bool`) are rejected: `docs/design/failure-and-absence.md`.

## House code style (beyond `gamma fmt`; lint-enforced where noted)
Applies to all Gamma in the repo (compiler, lib, examples, bench, tools, tests, doc blocks).
- **Last element is the value:** `return` only for early exits (`needless-return`), also in
  `E!T` functions (tail `!.Bad`) and for bare `return` in `()`/`E!()` functions.
- **`=>` introduces a value, `{}` a block of effects** (`prefer-arrow`): `=> e` for
  one-expression bodies of value functions (`=> match …`, `=> if …`; break after `=>` past
  100 cols) and one-line value `if`s (`x := if c => a else b`). Keep braces for statement
  guards (`if c { return x }`, `{ continue }`), effect bodies and `()` functions.
- **Optionals/results** (`prefer-or-and`): `x or d`, `x or return …`/`or continue`,
  `x or e => …`, `x and v => f(v)`; `if v? = x` only when the branch does real work.
- **Constants** (`prefer-typed-constant`): `X: T : 5`, not `X :: T(5)` (§6.3); a suffix
  (`10u32`) is fine for a plain literal (§4.1).
- **Not linted, use when it reads better:** condition sequences `if (n := f(); n > 0)` /
  `while (c := s.peek(); c is ' ')` for a temp only the condition and branches use;
  `x or (log(); return)` for a short fallback sequence.
- **Exempt (pinned positions):** conformance `check`/`parse`/`lex`/`lint` diagnostics, LIR
  goldens (`tests/lir/consts.gm`, `control.gm`), backtrace/trap stderr goldens, editor
  highlight fixtures; lint tests `#allow` a rule where its long form is the subject.

## Standard library policy (§22)
- **`std/testing` shrinks by replaying recorded `Rand` words** (per-type generators would need
  traits); a trap ends the process, so it cannot shrink.
- **`foreign = true`** (`compiler/load/native.gm`): one rule for path, git and url, passed on
  only by allowed packages; covers `system_io`/`system_output`, which leave no trace in types.
- Closed ten-domain scope (all ten have tested reference examples in `examples/`). Admit
  new modules or APIs only with concrete recurring evidence.
- `HashMap` lives in `std/collections/hash_map` (backed by `lib/core/map.gm` for the test
  runner's allocation tracker); sorted map is `std/collections/ordered_map`. Its seed is
  fixed (`SEED`) unless the caller passes `seed:` (drawn from `Rand`): no hidden
  per-process secret, which would make iteration order, `--seed=N` runs and both backends
  differ and needs randomness without an effect. `@hash` is not a keyed PRF; a std keyed
  hash (SipHash) waits for evidence.

## Explicitly rejected proposals (do not re-propose)
- **Struct-typed error lifting / `!.V` through struct fields** (spec §10.6, `docs/design/failure-and-absence.md`).
- **`x or null` flattening `??S` -> `?S`** (breaks uniform per-type semantics, §16.1).
- **`--cpu` CLI flag** (use `CFLAGS=-march=...` or `[profile]` `cflags`).
- **Default forwarding clause on partial handlers** (emit a fix-it instead).
- **Automatic `fn(sink)` format args / splitting `gamma-spec.md`** (insufficient evidence).
- **Relational generic constraints** (e.g. `where A == B`).
- **Implicit destructors / RAII** (explicit `defer`/`errdefer` is core to Gamma).
- **Mutable `make(bool|string, n)`** (`make` is uninitialized plain storage; use `make_fill`).
- **`getpid` or process-global `setenv` in `std`** (use `Rand`, `SpawnOptions.env`).
- **Nominal `string` (one-field struct, Odin-style built-in, or `str`/`String` split)**: only
  `@write` treats text differently; struct form loses substring type, `<`, patterns, at ~2,840
  `[]u8`->`string` sites in `compiler/`. Evidence: `docs/design/string-type.md`.
- **Nested-line variant shorthand at start of line** (use `T.V(...)`, §2.8).
