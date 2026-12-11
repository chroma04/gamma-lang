# 088 Syntax redesign (s104, 2026-12-11): `;` sequences, `enum`, `or`/`and`, `x?`
User-designed (an ephemeral SYNTAX.md shared in chat, not in the repo; do NOT copy its
presentation or examples anywhere). Reviewed with the user in s104; every item below is
their answer or a gap I closed and recorded. Status: SPEC MERGED (PR #165, s104);
implementation IN PROGRESS: dual front end (089, s105); plan = roadmap/next.md §S.

## User decisions (settled; do not re-litigate)
- Newlines are whitespace everywhere (§2.8 rules deleted). `;` is a binary SEQUENCE
  operator: `a; b` runs a (must be `()`; `never` = unreachable error), value b. It binds
  looser than every operator but tighter than `,`, which is a separator, never an
  operator. Declarations in `a` scope over `b` ("rest of the sequence"). Intended use:
  inside `( )` or `{ }`. Top level has no separators at all.
- Block `{ seq [;] }`: dangling `;` is purely stylistic (value unchanged; discard with
  `_ = x` as always, §7.14 rule kept). `{…}` cannot take postfix ops (`{…}.x`).
- `;` optional after an element that BEGINS with a block-like form (`if`/`match`/`while`/
  `for`/`with`/`when`/`defer {`/`{`/label) and ends at its `}` (Rust rule; such an element
  takes no postfix/binary continuation). Same for `,` after such arm/clause/item bodies.
- Typed immutable `x: T : e` is back (symmetry with `x: T = e`); reverses old §6.3.
- Integer limits as members: `u8.min`, `u8.max` (fixed-width `uN`/`iN`, also via aliases
  of them). Not on `usize`/`isize` (target-dependent) nor type params (P5: checked once):
  those keep `@min_value(T)`/`@max_value(T)`.
- `x?` unwraps an optional only, `x!` a result only (reverses old §10.3 rationale: "?
  for optionals, ! for results" beats foreign readability). `?.` chaining removed.
- `else` fallback operator → `or`; plus `and`. Both extend bool: bool is the degenerate
  conditional (false = failure). `or`: both sides share success type (old `else` typing
  + joins; plain right side ⇒ plain result). `and`: result takes RIGHT's success type;
  failure kinds must match (optional/optional, result/result with equal-or-lifting error
  types, bool/bool). Captures `x or e => d` (error), `x and v => d` (success value);
  case blocks `x or { pat => …, }` / `x and { … }` (= capture + match). Mixing and/or
  needs parens, also through a capture body. `try x or d` unparenthesized = error.
- Case block vs expression block after `or`/`and`: contextual (first element followed by
  `=>` or `where` ⇒ case block). Same cover grammar as match arms.
- Patterns: `p?` = present optional matching p, `p!` = success matching p, `!p` error.
  Bare binding is IRREFUTABLE (binds as-is); old `?x` removed. Non-binding patterns
  (literal, variant, constant, range, struct/tuple) still implicitly match the
  present/success value (values wrap implicitly). `is` stays binding-free.
- Binding conditions: `if user? := find(id)`, `while line? := next()`,
  `if v! := r {…} else e => …`. A refutable `p := e` is a condition, valid only as an
  if/while condition (or a part joined by `and`, or the last element of a condition
  sequence) or in let-else. Irrefutable pattern there = "condition always succeeds"
  (fix: `x?`/`x!`).
- `else`-less `if` branch must be `()`/`never` (no silent discard).
- `enum` replaces tagged `union`; payloads `V(T)`, `V(T, U)`, `V(a: T, b: U)`; tag type
  `enum u8 { … }` (generic `enum(T: type) u8 { … }`); `union { a: A, b: B }` is now the
  untagged C union (`#c_union` attribute removed).
- Nominal vs structural: a `struct`/`enum`/`union` literal that is the WHOLE initializer
  of a binding, or the whole body of a type function, is nominal; anywhere else it is
  anonymous and structural (same names/types/order, enums also tag type+values). No
  attributes, defaults or `pub` on anonymous types; no methods. Anonymous value → named
  type of the same shape (all fields visible) is an implicit coercion; the reverse is a
  spread `(..p)`.
- Tuples are unnamed only; old named tuples are anonymous structs `struct { q, r: u32 }`
  with literal `(q: 1, r: 2)`. Tuple↔struct name erasure removed.
- `T(…)` on structs/tuples/arrays is construction, never conversion. Structs stay
  named-args only. Special spreads: `[N]T(..x)` with x of the ELEMENT type is a fill
  (replaces `fill:`; arrays, `[E]T`, `#simd`, `#vec`, `#soa`; not `[_]`; sole argument);
  `Mode(..u)` with u of a plain `#bits(U)` struct's U converts. Array↔vector by spread
  (`V(..a)`, `[N]T(..v)`); vector lane conversion `W(v)` stays (N ≥ 2, unambiguous).
- Match alternatives by stacking arrows `.A => .B => body`; guards `p where c => body`
  (`where` contextual). Arms comma-separated.
- Type functions `F :: fn(T: type) -> type => <type expr>`: body is a single type
  expression (no block); params all compile-time (no `const`); memoized per argument
  list. Nominal-literal body ≡ the generic sugar `struct(T: type) {…}` (namespaces,
  handlers, everything); other bodies are generic aliases (expand before inference).
  Constant results allowed (no real parametricity issue); no branching on params (§16.7).

## Gaps I closed (s104; user may override)
- `and .name(…)` sugar DROPPED: write `x and v => v.name(…)`. Reasons: `?.` had 30 uses
  in 203k lines (no evidence for sugar), `.X` keeps one meaning (target-typed variant),
  grammar stays naming-convention-free (C.8 row). Fallback if the user wants it: after
  `and`, `.ident` is always member access on the success (variants qualified).
- Let-else keeps `else`: `P := e else d` (P refutable). `or` cannot work: it binds
  tighter than `:=`, so `P := e or d` is `P := (e or d)`. Plain names: `x := opt or d`.
- `resume k, v` → `resume(k, v)` / `resume(k)` (`,` is a separator; 48 uses with a value).
- `target` module → `@target` compile-time struct (user's "environment-dependent through
  intrinsics" principle; precedent `@min_stack`). 273 uses.
- `for i, x in` kept (head context, unambiguous). Destructuring needs parens:
  `(a, b) := e`, `(a, b) = (b, a)`, typed `(q, r): (u32, u32) = e`. Left of `:=`/`::`
  is a pattern: irrefutable declares (`:=` mutable, `::` immutable); refutable = condition.
- Separators: struct fields, enum variants, effect ops, handler clauses, match arms: `,`.
  Foreign blocks and top-level `when` bodies hold declarations: no separators.
- `defer e; rest`: runs after `rest`, scoped to its sequence (same as block end except in
  parenthesized sequences); condition sequences scope over the branches/loop body.
- Assignment/declarations are `()`-typed expressions at a level just above `;`; `=>`
  bodies (fn literal, `if c =>`, captures) and `return`/`break` operands stop at `;`/`,`.
  Separator-delimited items (args, tuple elements, arm/clause bodies) are full sequences.

- Written into the spec in s104 (second half), also mine:
  - `=>` bodies (fn literal, `if c =>`, captures) and `return`/`break` operands extend over
    level 11 too (stop only at `;` `,` `else` closer), so `if c => n += 1` and
    `fn(x) => total += x` work. Bindings' initializers stop at level 10.
  - Condition sequences are PARENTHESIZED `if (n := f(); n > 0) {…}` (user's SYNTAX.md
    example); names reach every branch incl. `else` (not after the `if`); the one place
    names outlive their parentheses. Binding-condition initializers with `and` need parens.
  - `x and y`: plain right operand wraps (`?U`/`E!U`); `?U` flattens; result error type =
    whichever of E/F lifts into the other; optional with result = error; optional `and`
    with `()` right side gives `()` (old `log?.flush()` rule). `or` keeps old `else` typing.
  - Block body value is returned (`return` not needed at the end: user's SYNTAX.md).
  - Patterns: `(p)` is grouping; `.V(args)` matches the payload against `(args)`, so
    `.Rect(r)` binds a whole struct payload, `.Rect(w, h)` takes fields BY NAME. Against
    any struct, list elements are `f`/`f: p` by name; against tuples by position.
    Non-binding patterns still unwrap implicitly; `null?` matches inner null of `??T`.
  - `S(x)` positional on a struct = error (not conversion); `U(b)` bits→int stays a
    conversion, the reverse is `B(..u)`. Fill only from the ELEMENT type, sole argument.
  - Type functions: params without `const` (as a type's); applied only at compile time.
  - Keywords: 32 (`enum` added; `cancel` removed — it was never lexed, §14.5 uses a method).

## Migration facts (measured s104, `git ls-files '*.gm'`)
203k lines / 1,469 files (compiler+lib 113k). Rough grep counts: `union {` 587, `else`
fallback ~4,900, fallback blocks `else {` ~360, `else e =>` 551, `?.` 30, if-binding
2,953, while-binding 170, let-else 565, `?x` patterns ~160, match 2,067, arm
alternatives ~584, guards ~83, `fill:` 484, `for a, b in` 419, `#c_union` 45,
`@min/max_value` 74, `resume` 190. Translation is TYPE-directed in places (bare pattern
→ `x?` vs `x!`; `x!` on optionals → `x?`; bool vs optional `and`), so the translator
must be old front end + checker + new printer. Plan: roadmap/next.md §S; the per-file
dual front end that makes the move gradual: 089.
