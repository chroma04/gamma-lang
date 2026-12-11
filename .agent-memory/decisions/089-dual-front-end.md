# 089 Syntax move: dual front end (s105-s110), then the switch (s111)
Refined 088's flag-day plan: the compiler read BOTH syntaxes, chosen per file by a
`// syntax: revised` marker, so the sources moved gradually and `main` always built; the
translator `gamma migrate` (s106) rewrote them. s111 SWITCHED: every file is read in the
revised syntax; marker, earlier grammar, newline tokens, `?.` chains and `gamma migrate`
are DELETED (see git history before the s111 PR for the translator, `compiler/migrate/`).

## Current front end (after the switch)
- Lexer: no newline tokens (`TokenKind.Newline` gone); every line break into
  `joined_lines`; `;` = `Punct.Semi`; `enum` a keyword. `line_binds` stays in lexer.gm
  only for fmt's `.name` continuation indent.
- Parser: `compiler/parse/seq.gm` (was revised.gm): separators, recovery
  (`recover_element` = `recover_from(p.pos, true)`; `recover_from(start, comma)` counts
  brackets per kind from token `start`, stops before an unmatched closer, after `;`, or
  after `,` when `comma`; blocks pass comma=false), elements, `parse_logic` (or/and,
  captures, case blocks, `try x or y` error with 2 fixes), arms, `parse_cond_seq`,
  `parse_if`, `parse_while`, enum/union, `parse_resume`. Old-syntax functions removed:
  `parse_else`, `parse_stmt*`, `parse_let_else`, old `parse_if/arm/while/resume`,
  `parse_union_lit`, `expect_terminator`, `recover_to_stmt_end`, `skip_newlines`.
- Checker: all `cx.revised(span)` branches resolved to the revised rule; `opt_link`,
  `opt_chain`, `ChainLink`, AST `OptLink`/`OptChain` deleted. A `struct {…}` that is not
  a binding's whole initializer is always anonymous.
- LEFT (cleanup, optional): AST `PatternKind.Bind` vs `Whole`: the parser makes only
  `Whole` for bare names; `Bind` now comes only from the checker's expr→pattern
  (`check/matching.gm:363`) and carries the earlier unwrapping semantics in
  `check/pattern.gm` (`bare := p.kind is .Bind(_)`). Merging them needs care.

## How the tree is built (unchanged by the switch)
- Maps onto the earlier AST (no new expression kinds):
  seq elements → `Block.stmts`; `=> e` branch → block holding e; cond seq → Block around
  the `if`; `while (s; c) b` → `while true { s; if c b else break }`; `enum` → tagged
  `UnionLit`; untagged `union` → `#c_union` (`Attributed`); payload `(a: T)` → named
  tuple type; captures/case blocks → `Else` (`ElseExpr.chain` true for `and`; a case
  block's capture is named `or`/`and`, which no user name can be); `a or b` stays
  `Binary(.Or)`; bare pattern name → `Whole`; `p?`/`p!` → NEW `PatternKind.Present` /
  `Success`; `x?` → `Unwrap`; `resume(k, v)` → `Resume`; `@target` → `Ident("target")`;
  `(a, b) := e` with plain names → old destructuring `Binding.names`; `(a, b) = …` →
  `Assign` with several places; `x: T : e` → typed `Const` binding (checker accepts it).

## Translator (s106-s111, deleted at the switch)
`gamma migrate` checked a program in the earlier syntax, letting the checker record the
type-decided edits (bare binds that unwrap → `x?`/`x!`), then walked each tree for the
syntactic ones. Validated on the whole repo by comparing normalized `gamma parse --dump`
and TIR; the only tree change was `a else b else c` → `(a or b) or c`. Cross-mode/target
`gamma check` found one bind it missed (a `when` branch taken only elsewhere).

## Still open after the switch
- Guide PROSE (not code blocks) still names earlier forms in places: roadmap §S.
- Messages may still say `union` for enums (not swept).
- `defer` is scoped to the block, not the sequence (same in practice).

## Where the s109-s110 features live
- Anonymous structs: `sema/ty_expr.gm anonymous_struct` (interned named `.Tuple`);
  coercion `check/coerce.gm anonymous_fits` → `.TupleRename`; `(x: 1)` where a struct is
  expected constructs it (`check/expr.gm tuple`, `struct_literal`); `(a: T)` as a type is
  an error + fix (`named_tuple_type`), payloads exempt via `Sema.in_payload`.
- Type functions (§16.4): nominal body → `seq.gm generic_type_function` rewrites to
  `struct(params) {…}`; other bodies → `DeclValue.GenericAlias` (`declare_generic_alias`,
  `apply_alias`). `where` on aliases is an error; aliases not in `gamma doc`/LSP.
- `and` lifting: `check/optionals.gm and_expr`, `lifts_into`. Mixing in capture bodies:
  `Parser.capture_chain`.
- `u8.max` (`check/construct.gm integer_limit`), `A(..x)` fills (`spread_fill`), `B(..u)`
  bits (`call.gm bits_spread`); `FnCx.prechecked` avoids checking a lone spread twice.
- Bootstrap lesson: a new form the compiler's own sources use needs two steps (accept
  it, refresh the seed, then use it / add the error for the old form).
