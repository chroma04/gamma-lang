# 089 Dual front end for the syntax move (s105, 2026-12-11)
Refines 088's flag-day plan: the compiler reads BOTH syntaxes, chosen per file, so the
sources move gradually (module by module, the test suite as oracle at each step) and
`main` always builds. The seed is C, so bootstrapping is syntax-free throughout.

## Mechanism (shipped s105)
- Marker: a line `// syntax: revised` among a file's leading comments OR as its last
  line (`syntax.SYNTAX_MARKER`, detected by `syntax.marks_revised`). Conformance
  directives (`//!`) may follow it. `gamma migrate` puts it in the blank line after the
  leading comments, else at the end, so NO line moves (trap/caller-location lines and
  test expectations stay valid; deleting it at the flip moves nothing either).
  tree-sitter's corpus check skips marked files (`grep -qx`).
- Lexer (`revised` flag): no `Newline` tokens, every line break into `joined_lines`
  (parser recovery and doc comments use them), `;` = `Punct.Semi`, `enum` keyword
  (an identifier in old files). `Keyword.Enum` + `Punct.Semi` added for both modes.
- Parser: `Parser.revised` branches in the shared functions; revised-only code in
  `compiler/parse/revised.gm`. Maps onto the OLD AST (no new expression kinds):
  seq elements → `Block.stmts`; `=> e` branch → block holding e; cond seq → Block around
  the `if`; `while (s; c) b` → `while true { s; if c b else break }`; `enum` → tagged
  `UnionLit`; untagged `union` → `#c_union` (`Attributed`); payload `(a: T)` → named
  tuple type; captures/case blocks → `Else` (`ElseExpr.chain` true for `and`; a case
  block's capture is named `or`/`and`, which no user name can be); `a or b` stays
  `Binary(.Or)`; bare pattern name → `Whole`; `p?`/`p!` → NEW `PatternKind.Present` /
  `Success`; `x?` → `Unwrap`; `resume(k, v)` → `Resume`; `@target` → `Ident("target")`;
  `(a, b) := e` with plain names → old destructuring `Binding.names`; `(a, b) = …` →
  `Assign` with several places; `x: T : e` → typed `Const` binding (checker accepts it).
- Checker: `cx.revised(span)` = `sm.is_revised(span.file)` (`SourceFile.revised`, set by
  the loader). Revised-only rules: `Whole` binds any type; shape patterns
  (`check/pattern.gm shape_pattern`); `x?`/`x!` sigil checked from the source byte at
  `span.hi - 1` (`check/optionals.gm unwrap`); `or`/`and` on optionals/results
  (`else_checked`, `and_expr`: TIR `Match` on Some/Null or Ok/Err); block body returns its
  last `Expr` element (`check/func.gm block_body`, also non-inferred literals);
  "condition always succeeds" suggests `x?`/`x!`.
- fmt works unchanged on revised files (token-based); only `;` spacing was added.
- Tests: `tests/conformance/revised/` (run: sequences, optionals, declarations; check:
  errors; parse: syntax_errors).

## Translator `gamma migrate PATH` (shipped s106, `compiler/migrate/`)
- Checks the program in the OLD syntax with `Sema.migration = &edits`; the checker
  records type-decided edits (`check/pattern.gm migrate`): a bare `Bind` that unwraps in a
  refutable context gets `?`/`!` (any depth), `x!` on an optional becomes `x?`
  (`optionals.gm unwrap`). Refuses a program with errors.
- Then re-parses each non-revised file under PATH (file root: that file only) and walks
  the tree (`walk.gm`) for syntactic edits; applies by span (`fix.apply`), adds marker.
- Validated s106 (scratch copies, AST dumps normalized + `gamma tir` diff + runs):
  all 227 compiler files, all 69 std files, 38 examples, 530 conformance run/test files:
  identical trees except `a else b else c` → `(a or b) or c` (same meaning; 5 places);
  TIR differs only where a fn's last statement became its tail (`never` → `T` types);
  all run tests print the same. Only `?.` chains (30 in repo) need hand work (reported,
  exit 1). Recipe scripts: rerun on a scratch copy, compare `gamma parse --dump`.
- Revised-parser gaps it exposed, fixed s106: `#attr` value at element start
  (`attributed_binding_ahead`), `(a, b): T = e`, `x!` right before a declaration
  (`declaration_at`, A.7 rules 3/13), `?i32(3)?` (postfix `?` left to the prefix type),
  `when` members block-like in enum/struct bodies, `needs not` before a declaration.

## Not done yet (next chunks, in this order)
1. Repo migration: done except old-grammar tests, text fixtures, editor samples and
   docs code blocks (roadmap §S step 3 lists them). Diagnostics tests: `--allow-errors`. How it was done:
   `gamma migrate DIR` per program root (`--target=x86_64-freestanding` for
   tests/freestanding/firmware.gm); `gamma migrate lib/core` checks core as its own
   program (`check.check_core_library` resolves every core decl: core decls and bodies
   are otherwise lazy) and maps `<core>/X.gm` back to files, skipping the synthesized
   `<core>/target.gm`. Validate: same normalized `gamma parse --dump` before/after, then
   `gamma check --mode=M --target=T` over std/compiler for all modes and several targets:
   the migration checks one target+mode, so a bare bind in a `when` branch taken only
   elsewhere is missed (found one: std/arena `when @target.mode is .Safe`, fixed by hand).
   The only tree difference: `a else b else c` → `(a or b) or c`. `x!.f` on optionals
   becomes `x?.f` (unwrap then field; no optional chain).
2. Missing revised semantics: `defer` scoped to its sequence (now: to the block, same
   in practice). `enumerate` names: DONE s110 (yields `(usize, T)` as §21.1 says). Payload groups `V(a, b: T)` share one type node
   (node id reused: watch for issues).
   DONE s110, ANONYMOUS STRUCTS (3 commits around a seed refresh): revised-file
   `struct {…}` not a binding's whole initializer → `sema/ty_expr.gm anonymous_struct`
   = interned named `.Tuple` (errors: params/where, `when`, pub/using/default/attrs, dup
   field). Coercion anon → named struct: `check/coerce.gm anonymous_fits` (same
   names/types/order, no hidden field, same layout) → `.TupleRename`; reverse mismatch
   gets a "spread it" note. `(x: 1, y: 2)` where a struct is expected (through ?/!) →
   construction (`check/expr.gm tuple`, `struct_literal`: named + spreads only);
   `struct {…}(args)` callee → `conversion` (call.gm). `(a: T)` as a type: §5.9 error +
   fix (revised) / migrate edit (old), both = two paren edits so nested ones apply in one
   pass (`named_tuple_type`); payloads exempt via `Sema.in_payload` (set in adt.gm).
   Repo rewritten with `gamma fix`/`lint --diag-format=json` + a JSON-edit applier (core
   and std files are not reached by `gamma fix compiler`). Fix in alias position
   (`X :: (a: T)`) yields a NOMINAL struct (2 cases: ScopeMark, a test's NamedTup) —
   accepted. Positional tuple spread into an anonymous struct `struct{a,b: T}(..t)` still
   works (named-tuple heritage; tests rely on it). Guide still old-syntax (step 6).
   DONE s110: `and` on results lifts (`check/optionals.gm and_expr`, `lifts_into` =
   coercion E!() → F!() exists; G is the side the other lifts into). Mixing in capture
   bodies: `Parser.capture_chain` set before a non-block capture body, taken by the next
   `parse_logic_revised` as its chain. Revised wording: `try (x or !.Missing)`, lift
   error says "an enum … `or e => return`" (`LiftResult.NotUnion`, worded in try_expr).
   DONE s110, TYPE FUNCTIONS (§16.4): nominal body → the revised parser rewrites the
   binding to `struct(params) {…}`/`union(…)` (`parse/revised.gm
   generic_type_function`, called from `stmt.gm parse_binding` for `::` without type);
   other bodies → `DeclValue.GenericAlias(i)` (`sema/ty_expr.gm declare_generic_alias`:
   params scoped like a generic ADT's, body resolved once to a Ty with `.Param`s;
   `apply_alias` = `generic_args` (shared with generic types via `GenericParams`) +
   `subst`). Expression position `Opt(u8)(null)` via `type_of_name`. Not done: `where`
   on aliases (error), aliases in `gamma doc`/LSP beyond `decls` dump.
   DONE s109 (all files, not syntax-gated): `u8.max`/`T.min` members (check/construct.gm
   `integer_limit`; type params reach it via `type_of_name`); lone-spread fill
   `A(..x)` (`spread_fill`: fill iff x coerces to the element, else tuple/array spreads)
   and `B(..u)` (`bits_spread` in call.gm); a lone spread is checked once and the spread
   path re-reads it via `FnCx.prechecked` (expr() returns it for the same id+span).
   Revised-only errors with fixes: `Mode(u)`, `fill: x`. `else`-less `if` with a
   non-`()` branch is already an error (unused value). Migrate: `@max_value(u8)` →
   `u8.max` (fixed-width only), `Mode(u)` → `Mode(..u)`, `fill: x` → `..x`,
   `union(u8)` → `enum u8`. Bootstrap lesson: the `fill:` error needed two steps (accept
   `..x`, refresh seed, then rewrite compiler/lib and add the error).
3. Diagnostics wording: the known `else`→`or` places are fixed (s110); other messages
   may still say `union` for enums (not swept).
4. Editors/LSP/tree-sitter, guide, primer, CHANGELOG "Breaking" when the default flips.
