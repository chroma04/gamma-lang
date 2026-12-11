# 090 Syntax follow-ups after the switch (s112, CURRENT)

User request: "continue with these items, including the cleanups" (roadmap §S of s111).

## Decided
- **One bare-name pattern kind.** `PatternKind.Whole` merged into `Bind` (ast/ast.gm):
  a bare name binds the value as it is (§9.3); the checker no longer unwraps a bare
  `Bind` (check/pattern.gm `pattern()` returns `bind_pattern` early).
- **`present-only-binding` lint removed** (compiler/lint/present.gm, its rule_def, docs,
  conformance test). Reason: no bare name matches only a present value any more, so the
  rule had nothing to report. The match-exhaustiveness note for `x?` stays
  (check/matching.gm report_match).
- **`#c_union` is not user syntax.** It stays the tree's internal mark for `union {…}`
  (parse/seq.gm parse_untagged_union); written by hand it is a parse error naming
  `union { … }` (parse/types.gm parse_attrs). Messages and `gamma doc` say "enum" for the
  tagged union (doc/collect.gm Kind.Enum, section "Enums") and "untagged `union`".
- **fmt continuation lines** (fmt/layout.gm): a line continues the previous one when
  that ends in an operator (`continues_line`), or when it starts with `and`/`or`/`else`,
  `.name` or an infix operator (`starts_with_operator`) and the previous element has not
  ended (`item_ended`: last token `,` `;` `{` `}`). Lexer `line_binds` deleted.
- **Stray operator after a block-like element** (§2.8, A.7 rule 8): parse/seq.gm
  `continues_only` + `stray_operator`, checked in `end_member`, `parse_seq_until` and
  `parse_seq_expr`. `-` `&` `~` `!` `..` `.` `(` `[` can begin an element, so they are
  not reported there.
- **Diagnostics added**: pattern `x.B` with `x` a local notes a missing `,` between arms
  (check/pattern.gm path_pattern; `.A => x` + newline `.B => y` is ONE arm with stacked
  patterns `.A`, `x.B`); `bool and opt` / `bool or opt` is one error (check/expr.gm).
- **`gamma decls`** prints `enum u8 Name` and variants `V(T)` (sema/dump.gm).
- Spec §4.5: the irrefutable-let-else error is the binding-condition one ("condition
  always succeeds"); no separate quoted text.
- LSP completion after `x.` + line break already worked (parser reads past the break);
  only a test was added (tests/harness/lsp/navigation.gm "the labels while typing").

## Not done
- Checking the numbered guide chapters' code blocks (roadmap/next.md §S).
