# 088 Every block's value is its last expression (s104, 2026-12-06)
User: blocks are expressions in some places (if/match arms, `else {…}`, clause and `with`
bodies) but not others (function bodies need `return`, standalone `{…}`, `when`);
generalize unless there is a good reason not to. Decided: generalize all three (DONE).

## What changed (spec §7.12, §8.1 "A block's value", §8.9, §11.1, §12.6 clause bullet, A.4/A.5/A.7)
- Function block bodies: the block's value is the result, converted to `R` as by
  `return` (check/func.gm `body_block` + `finish_block_body`; `-> ()` bodies stay
  statement-checked so a stray value is still "unused"). Ending without a value gives
  `()`: success for `E!()`, now also present for `?()` (same rule as bare `return`, §8.7).
  A mismatch is reported at the tail expression (`coerce_tail`); a body ending in
  control flow/declarations reports "can reach the end … without returning a value".
- Literal inference (check/fnlit.gm `literal_body`): returns first, then the block value.
- `{…}` in expression position: parse/expr.gm `parse_primary` → `ExprKind.Block`;
  heads need parens (existing `deny_in_head`). A trailing statement block is the tail
  (check/func.gm `block_expected`).
- `when` in bodies: `StmtKind.When` removed, `ExprKind.When(^WhenExpr)` (like `if`;
  statement `when` parses through `parse_expr_or_assign`). Value only with `else`; only the
  taken branch is checked, so its type may differ per target. AST dump node `when`.
- Removed: "a block body's last expression is not its value" diagnostic.

## Why no reason against held
- Handler clause bodies already worked this way and "behave like a function body" (§12.6):
  the old function rule contradicted that.
- Types catch accidental values: a `-> ()` body still rejects a discarded value; `if`
  without `else` is `()` (if_expr already drops value mode), so it cannot become a value.
- Safety analyses saw the body as one expression already (`=>` bodies): dangling
  address/slice through a tail are caught (tested by hand: same messages as `return`).
- Implementation small (~150 lines compiler); old programs keep their meaning.

## Not done (deliberate)
- No `needless-return` lint/migration: 2882 trailing `return e` in compiler/+lib/ stay
  valid; churn without evidence of harm. Revisit only if mixed style causes confusion.
- `while` stays valueless (loops get values only via `break v`; `for`/`with` unchanged).
- compiler/ and lib/ (both built by the seed's compiler) must not use the new forms
  until the seed is refreshed (tools/refresh-seed.sh); not refreshed here (unused).

## Tree-sitter
- `when_expression` (+ `else_when_clause`, `when_else_clause`, like `if_expression`) and
  `block` are primary expressions; redundant `choice($.block, $._expression)` removed.
  Conflicts needed: `[when_expression]`, `[when_declaration, when_expression]`,
  `[block, declaration_block]`, `[_item, _statement]`, `[_item, _primary_expression]`
  (a declaration's left side is `_expression`, so a top-level `when` is ambiguous until
  `:=`/`::`). parse-corpus 1055/1055.
