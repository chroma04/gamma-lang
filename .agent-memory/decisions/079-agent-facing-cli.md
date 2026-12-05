# 079 Agent-facing CLI: `gamma primer`, `gamma spec`, `AGENTS.md` (s89, CURRENT)

User asked (s89) to make the CLI "more conducive to agentic development", suggesting a
compressed spec. Built:

- `gamma primer` prints `docs/primer.md` (424 lines, 15 KB ≈ 3.9k tokens; the spec is
  341 KB ≈ 90k tokens). Contents: lookup commands, tool list, "rules that differ" (each a
  compile error), types (text block), basics, optionals/errors, memory, functions/generics,
  effects/iteration (+ fiber/thread/C pointers), modules/tests/library. Every `gamma` block is in `CHECKED_DOCS` (tests/harness/doc_examples), so the
  primer cannot drift from the compiler. It is a briefing, the guide is the tutorial;
  see the trials below for why each section exists.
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
Re-run the trial after big primer edits.

## Trial 2 (s89, user asked): fibers, generics, C interop
Same setup (scratchpad agent-trial2). Tasks: generic ring buffer `Ring(T, N)` + `max_by`,
producer/two consumers over std/fiber/channel, strlen/qsort/#export. All passed every
check; 36 calls, 2 failed checks in 230 lines, ~3 min, 113k tokens. Errors: `---` on
`[N]T` with generic T (needs Plain(T)); `fiber.spawn(Consumer, …)` copied from the
std/fiber doc example, which was wrong (fixed there, std/thread, guide 12). The agent's
cost was finding things, not errors. Primer gained: generic type with value param
(`N: usize` in a type, `N :: usize` in a fn; applied construction; type params first),
`---` needs plain data / `[N]T(fill: x)`, inferable type params by name only, "Fibers
and channels" and "Calling C" sections (tested; C one is a `gamma test` block since the
interpreter has no FFI). Spec §14 intro note names std/fiber. Primer is now 635 lines
(~23 KB, ~6k tokens), then compressed (below).

## Compression (s89, user: "primarily agent-facing… concise… omit things an agent can
search for… doesn't have to be pretty")
635 → 424 lines. Dropped: the 4 `gamma error` blocks (the rules list states them;
conformance tests cover them), the fiber and C examples (now 6 bullet lines pointing to
`gamma doc std/fiber`, whose examples are checked, and §19), "Where to read more" (moved
to the top as lookup commands), tables → `text` blocks, control-flow example merged into
"Basics", Stack example merged into functions. Kept every trial-1/2 lesson as a bullet.
Trial 3 (s89, same tasks as trial 2, compressed primer): all passed, 38 calls (most were
re-checks), 1 compile error in 172 lines (`i64(usize)`, message sufficed), 77 s, 92k
tokens (trial 2: 2 errors, 113k, ~3 min). Fibers via `gamma doc std/fiber/channel`
(its example ~ the task), C via `gamma spec 19`: both found in 1–2 calls, so the cuts
hold. Acted on: §20.3 rows for `@size_of`/`@offset_of` got words (`--search "size of a
type"` found nothing); primer: C calls need the C back end (tests may call C), bare
`fiber.Sched` = no other effects. Declined (user: rare things may need a search): FFI
snippet in the primer, `^fn` from a top-level fn note, lint success output.

## Doc-comment examples checked (s89, user asked)
doc_examples (tests/harness/doc_examples) also reads every lib/**/*.gm: `doc_comments`
turns `///`/`//!` lines into a document (other lines blank, so line numbers match).
Indented or untagged code blocks are errors (`documents_are_well_formed`), so nothing
escapes. All 41 old indented std examples rewritten: mostly `gamma test` (expect_eq of
the result), `gamma` + `output` for fibers/io/thread/process, `gamma` with an empty
`main` to type-check net functions, `text` for API listings. Gotchas met: `collect` lists
must be deinit'd (leak check), `random.range(u8(1), 7)` not `(u8, 1, 7)`, a scheduler's
tasks need exactly its `Sched(E)`.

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

## Follow-ups done (s101)
- JSON diagnostics carry `"spec":[...]`, the sections cited (`§N.M`) in message, labels and
  notes, deduplicated in order of appearance; always present (empty array), last field
  (keys stay sorted). Parser = diag.gm `citation`, the same rule as the harness's
  section_citations test (appendix letters A–Z, trailing `.` dropped). LSP unchanged.
- `gamma doc --brief` (doc/brief.gm): `//! name: summary`, then per declaration
  `/// first sentence` + signature, in section order, no blank lines; member docs dropped;
  `// when …` condition lines go before the doc line. `--all` works without `-o` (modules
  separated by a blank line); `-o FILE` only (a directory is an error); `--format=html` is
  an error. Sizes: std/str 5.0 KB vs 10.2 KB page; all of lib/std 111 KB vs 259 KB.
  Golden: tests/doc/golden/shapes.brief. Primer, AGENTS.md scaffold, guide mention it.

## Not done
- Nothing queued. Re-run the cold-agent trial after big primer edits.
