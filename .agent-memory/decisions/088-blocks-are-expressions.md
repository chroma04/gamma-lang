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

## Return semantics and the migration (user: "rewrite the compiler and lib instances")
- A body's tail is lowered to `Return` (check/func.gm `returning_tail` → `sink_return`,
  which returns from each branch of a value `if`/`match`/block). Needed because (1)
  `errdefer` runs only on a `return` of an error (§8.8; a tail `!e` skipped it before),
  (2) cgen builds results in place only for direct `return`s: `P := v else …` lowers the
  rest of a block into an `if`, so without sinking `return x` → `x` built the result in a
  join local (seen as ~1100 differing C lines for the compiler).
- Measured: compiler C for pre- vs post-migration sources (same binary, positions and
  hash names normalized) differs only by better code where sources had `return if/match`
  (direct returns instead of join locals) and dead code after returns removed;
  `build --emit-c compiler` median of 5: 1.70 s after vs 1.77 s before.
- Lint `needless-return` (lint/syntax.gm `trailing_return`, manifest LINT_RULES[30]):
  default warn; keeps `return .X` (§2.8 rule 2 would join the line; ~246 sites, open
  pain point). Fix: drop `return ` / delete a bare `return` line (`whole_lines`; no fix if
  a comment follows). Applied to compiler/, lib/std, examples/, tests/harness,
  tools/difftest (all must lint clean); lib/core by script (top-level fn last statement,
  it cannot be linted alone); guide/spec/README code fences by the same script.
- Seed refreshed in the migration commit, started from a compiler bootstrapped at the
  parent commit (old seed → parent compiler → refresh-seed.sh); `bootstrap/verify.sh`
  needs `gamma0` from `bootstrap/build.sh` of the NEW seed (a stale gamma0 fails).

## Not done (deliberate)
- `while` stays valueless (loops get values only via `break v`; `for`/`with` unchanged).
- Trailing `return`s inside the last `if`/`match` branches are not rewritten (only a
  body's last statement).

## Tree-sitter
- `when_expression` (+ `else_when_clause`, `when_else_clause`, like `if_expression`) and
  `block` are primary expressions; redundant `choice($.block, $._expression)` removed.
  Conflicts needed: `[when_expression]`, `[when_declaration, when_expression]`,
  `[block, declaration_block]`, `[_item, _statement]`, `[_item, _primary_expression]`
  (a declaration's left side is `_expression`, so a top-level `when` is ambiguous until
  `:=`/`::`). parse-corpus 1055/1055.
