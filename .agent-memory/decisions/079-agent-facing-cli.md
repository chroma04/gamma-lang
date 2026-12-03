# 079 Agent-facing CLI: `gamma primer`, `gamma spec`, `AGENTS.md` (s89, CURRENT)

User asked (s89) to make the CLI "more conducive to agentic development", suggesting a
compressed spec. Built:

- `gamma primer` prints `docs/primer.md` (~480 lines, 17 KB ≈ 4.5k tokens; the spec is
  341 KB ≈ 90k tokens, so ~20x). Contents: the tool table, one first program, "rules that
  differ" (each a compile error), types table, control flow, optionals/errors, memory,
  functions/generics/closures, effects/iteration, modules/tests/library, where to read
  more. Every `gamma` block is in `CHECKED_DOCS` (tests/harness/doc_examples), so the
  primer cannot drift from the compiler. Keep it under ~500 lines: it is a briefing, the
  guide is the tutorial.
- `gamma spec [SECTION...] | --toc SECTION | --search TEXT` (compiler/manual/manual.gm):
  contents (levels 2–3, 237 lines), a section by number (`12.3`, `§12.3`, `c.5`,
  `Appendix C`, chapter = up to the next `##`, trailing `---` dropped), search = lines
  containing a phrase (any case) grouped under the innermost section, long lines cut to
  60 bytes before / 140 after the match. Unknown section → 1; no match → 1; usage → 2.
  Why: diagnostics cite §N.M (spec §23.3), so a citation becomes one command.
- Files found like the runtime (`manual.doc_path`): installed `lib/gamma/doc/{gamma-spec,
  primer}.md` (tools/package-release.sh copies them; install.sh/ps1 copy every
  lib/gamma/* dir), else repo `<std>/../../gamma-spec.md` and `docs/primer.md`.
  File lookup, not embedding: Gamma has no `#embed`, and std must be found anyway.
- `gamma doc std/str`, `std`, `core` resolve library modules by import path when no such
  local path exists (before: only file paths worked, which an installed user/agent
  cannot guess). Local path wins.
- `gamma new`/`init` write `AGENTS.md` (pkg/scaffold.gm `agents_text`): read
  `gamma primer`, look up citations with `gamma spec`, check/test/fmt/run/doc commands.
- Harness `cli/section_citations_name_sections`: every `§N.M` in compiler/, lib/, docs/,
  spec, README, CHANGELOG must be a spec section (2,086 citations, all valid at s89).
  Renumbering a spec section now fails this test until citations are updated.

## Trial (s89, after CI was green; the user asked for it)
Fresh general-purpose subagent, empty dir, only `gamma` on PATH through a logging wrapper
(scratchpad agent-trial/bin/gamma: args, exit, stderr per call), told to learn only via
`gamma primer`/`spec`/`doc`. Tasks: wordfreq (stdin, hash map, top 5), calc (i64
expression parser, own error union, tests), pipeline (own effect, Yield iterator, two
handlers). Result: all three passed check/fmt/test/run/lint; 40 gamma calls, 1 compile
error in 293 lines (`i64.min`), 1 wrong run (`Env.args()[0]` is the program). ~2 min,
93k tokens. Folded into the primer: `@min_value`/`@max_value`, no `/?` (division traps),
unused results vs unused bindings, pointer receivers, `sort_by`, string ordering,
`Env.args()[1]`, how to phrase `--search`. Spec §21.7 now states argv[0].
Re-run the trial after big primer edits; harder tasks (fibers, generics, C interop) untried.

## Concept search (s89, user asked)
`--search` (compiler/manual/search.gm): a query of letters/digits/`_`/`-`/spaces is words;
anything else is a literal phrase (all matching lines, text order). Words: stopwords
dropped (unless all are), final plural `s` dropped, each matches word starts in a line, or
any word of its `SYNONYMS` group (a hand-kept table of reader vocabulary, not foreign
syntax). Lines with every word are ranked: score = Σ 3·lines/(df+1), synonym hits ×2/3,
headings ×3; ties: shorter line, text order. Top 20 shown, with a count of the rest. No
complete line → "No line contains all of: …" + the 20 closest (most words, then score).
Checked queries: "minimum value" → §20.3 row; "interface" → §16.3/§16.9; "exception" →
§18.5; "string concatenation" → §C.5. Grow SYNONYMS from trial evidence only.

## Integer limits (s89, user decision)
§5.2: limits are `@min_value/@max_value`, types have no members; §23.4 lists `T.MAX`/`T.MIN`
(any case) as a recognized foreign notation. check/construct.gm `integer_limit` (called
from expr.gm `field` for `U.V` on an integer type): error + fix `@max_value(T)` (source
text of the type). Conformance check/integer_limits_are_intrinsics.gm; fix suite BROKEN.

## Not done (candidates, in order of expected value)
1. `--diag-format=json`: add the cited sections as a field (`"spec": ["7.6"]`) so tools
   need not parse the message.
2. `gamma doc --brief` (signatures only) for token economy; the page of std/str is ~10 KB.
