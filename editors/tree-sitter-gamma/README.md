# tree-sitter-gamma

A [tree-sitter](https://tree-sitter.github.io/) grammar for Gamma. It follows Appendix A of the language specification (`gamma-spec.md`).

The generated parser (`src/parser.c`) is committed, so using the grammar does not need Node.js or the tree-sitter CLI. Only changing it does.

## Layout

| Path | Contents |
| --- | --- |
| `grammar.js` | The grammar. |
| `src/scanner.c` | The external scanner (nested block comments, raw strings, two-word operators such as `is not` and `not in`, `test` and `bench` at the start of a declaration). |
| `src/parser.c`, `src/grammar.json`, `src/node-types.json`, `src/tree_sitter/` | Generated. Do not edit. |
| `queries/` | `highlights.scm`, `locals.scm`, `indents.scm`, `folds.scm`, `injections.scm`. |
| `test/corpus/` | Parse tree tests, one file per topic. |
| `test/highlight/` | Highlight tests. |
| `scripts/parse-corpus.sh` | Parses every `.gm` file in the repository. |

## Working on the grammar

```sh
npm install                  # installs the tree-sitter CLI (0.25.x)
npx tree-sitter generate     # regenerate src/ after editing grammar.js
npm test                     # corpus and highlight tests
npm run parse-corpus         # needs the gamma executable (bootstrap/build.sh)
```

`npx tree-sitter test -u` rewrites the expected trees of the corpus. Read the diff before committing it.

`scripts/parse-corpus.sh` asks the compiler (`gamma parse`) which files in `lib/`, `tests/conformance/` and `examples/` (or the directories it is given) are valid. It parses those with tree-sitter and lists the files that produce `ERROR` or `MISSING` nodes. The conformance suite also holds programs that are invalid on purpose. The grammar is not meant to reject those, so the script skips the files the compiler rejects. The grammar reads the revised syntax (spec Appendix A.7), so the script also skips the files that are not marked `// syntax: revised`. The script exits with status 1 if a file under `lib/` fails.

The programs that `tools/difftest` generates are valid Gamma too, which makes the grammar a second parser to compare the compiler's with on code nobody wrote by hand. The generator writes the earlier syntax, which `gamma migrate` translates. CI parses a few hundred of them on each run:

```sh
gamma build tools/difftest -o /tmp/difftest
mkdir /tmp/progs && for s in $(seq 0 299); do /tmp/difftest --save $s /tmp/progs/seed$s.gm && gamma migrate /tmp/progs/seed$s.gm; done
STRICT=1 scripts/parse-corpus.sh /tmp/progs
```

## Separators

Line breaks are white space (spec Appendix A.7), so the grammar needs no help from the scanner to end an element.

- `;` ends an element of a block or a parenthesized sequence, and `,` an item of a list. The last element or item may omit it.
- A block-like form (`if`, `match`, `while`, `for`, `with`, `when`, `defer {…}` and a plain block) needs no `;` or `,` after it, and takes no operator after it: `if c { a } -b` is two elements.
- Top-level declarations take no separator.
- An operand of `and` and `or` is never itself an `and` or `or` without parentheses, so a chain such as `a or b or c` nests to the left, and in a condition `a and x := f()` the `and` joins the parts of a `condition_chain`.

## Differences from the compiler

The grammar is permissive. It accepts some programs the compiler rejects and it shapes some trees differently.

- Mixing `and` with `or`, chaining comparisons and similar rules are not checked.
- `s[a..x or y]` is a `slice_expression` whose end is an `or_expression`. The compiler reads it as an index by the range `a..x`, `or y` (and then rejects its types).
- Patterns are parsed as expressions, as they look in the source. `x is .Circle(r)` and `match` arms contain ordinary `call_expression` and `variant_expression` nodes.
- `a, b: T` in a parameter list gives two `parameter` nodes. Only the second has a type.
- In `break x`, the grammar takes `x` as the value. Whether it is a label or a value depends on the enclosing loops, which a grammar cannot see. With two operands, as in `break outer x`, the first one is the label.
- `E!T` in an expression position is an `error_union_expression`. A `!` followed by something that cannot be a type is an unwrap. Where both fit, such as `x!(a, b)`, the unwrap wins.
- `==` and `!=` are not tokens. They produce `ERROR` nodes, as they are errors in the compiler.
