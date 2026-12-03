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

## Not done (candidates, in order of expected value)
1. Validate the primer empirically: a fresh agent with only `gamma primer` writes small
   programs (wordfreq, a parser, an effect handler); count compile errors per task and
   fold recurring mistakes into "Rules that differ". Needs a subagent; user did not ask
   for one in s89.
2. `--diag-format=json`: add the cited sections as a field (`"spec": ["7.6"]`) so tools
   need not parse the message.
3. `gamma doc --brief` (signatures only) for token economy; the page of std/str is ~10 KB.
4. `gamma spec --search` with several words (all on one line) instead of one phrase.
