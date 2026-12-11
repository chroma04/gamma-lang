# 089 Dual front end for the syntax move (s105, 2026-12-11)
Refines 088's flag-day plan: the compiler reads BOTH syntaxes, chosen per file, so the
sources move gradually (module by module, the test suite as oracle at each step) and
`main` always builds. The seed is C, so bootstrapping is syntax-free throughout.

## Mechanism (shipped s105)
- Marker: a line `// syntax: revised` among a file's leading comments
  (`syntax.SYNTAX_MARKER`, detected by `syntax.marks_revised`). Conformance directives
  (`//!`) may follow it. Remove the marker and the old paths at the end of the move.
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

## Not done yet (next chunks, in this order)
1. Translator `gamma migrate` (088 "Migration facts"): old parser + checker, token edits
   by span, inserts the marker. Then migrate lib/ and compiler/ module by module.
2. Missing revised semantics: `and` chaining of results with different error types
   (lifting), `and`/`or` mixing check inside capture bodies, `defer` scoped to its
   sequence (now: to the block, same in practice), anonymous `struct {…}` types and
   coercion, type functions/generic aliases, integer members `u8.max`, `else`-less `if`
   branch must be `()`, `[N]T(..x)` fill, `Mode(..u)`, `S(x)` error, `enumerate` names,
   payload groups `V(a, b: T)` share one type node (node id reused: watch for issues).
3. Diagnostics wording in revised files still says `else` in places (`try x else`).
4. Editors/LSP/tree-sitter, guide, primer, CHANGELOG "Breaking" when the default flips.
