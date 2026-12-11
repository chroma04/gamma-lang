# Open work, in priority order (delete items when done; finished work goes to git log)
Outside the repo and the user's to do: package registry, hosted website/playground,
Homebrew, macOS signing, VS Code Marketplace/Open VSX and Zed extension publishing,
Linguist/nvim-treesitter submissions. (Private vulnerability reporting: enabled.)

## Always
- Keep `CHANGELOG.md` current: 0.5.0 is the last release section; the first change after
  it starts a new `## Unreleased` above it.
- Keep `docs/primer.md` true and short when the language changes (its examples are tested;
  its prose is not). Std doc comments: fenced, language-tagged blocks only (checked). New spec sections renumbered? `cli/section_citations_name_sections`.
- New diagnostics follow spec ch. 23 (kinds, what is an error, limits in §23.5).
- Regenerate `docs/std` after std changes: `gamma doc lib/std --all -o docs/std`.

## S. Syntax migration (user-designed, decisions/088) — TOP PRIORITY
Spec merged (PR #165): main's spec runs ahead of the compiler. Approach: per-file dual
front end (decisions/089), so the move is gradual and `main` always builds.
1. DONE s105: revised lexer/parser behind `// syntax: revised`, mapped onto the old AST;
   checker rules for shape patterns, `x?`/`x!`, `or`/`and`, block-body values; fmt
   spacing for `;`; tests in tests/conformance/revised/. Gaps: 089 "Not done yet" 2-3.
2. DONE s106: translator `gamma migrate PATH` (compiler/migrate/; 089 "Translator").
   Left for later: `?.` (by hand, 30), `fill:` → `..x`, named tuples → anonymous structs,
   `Mode(u)` → `Mode(..u)`, `@min/max_value` → `T.min/max`, `enumerate` names: the
   revised front end still reads the old forms, so they can wait for 089 gap 2.
3. MOSTLY DONE s107-s108: everything is `// syntax: revised` except (a) text data
   (tests/doc/fixture, examples/data), editors/* samples, code blocks in docs/guide and
   README, primer; (b) tests of the old grammar, kept until the flip:
   tests/conformance/lex/* (newline-token rules; at the flip delete newlines_* and
   re-bless the rest), check/{arm_assignment,arrow_block_body,block_body_value,
   optional_chain_errors} (old-only rules: delete at the flip), and 20 parse tests
   (array_value_syntax, dump_{bang,conditions,else_forms,precedence}, err_*, layout_newlines,
   let_else_errors, nesting_limit, postfix_question): old error recovery/precedence; at
   the flip delete them or rewrite each for the revised parser's recovery (revised.gm).
   Check/parse tests were moved with `gamma migrate --allow-errors FILE`; dumps re-blessed
   only where the diff was bind→bind-whole/paren (review before `BLESS=1`).
   Editors: DONE s109 (tree-sitter grammar, queries, Emacs, Zed, vscode read the revised
   syntax; parse-corpus skips unmarked files; CI migrates difftest programs first).
4. DONE s110: 089 gap 2 (type functions, `and` lifting, mixing check in captures,
   `else`→`or` wording, `enumerate` yields `(usize, T)` per §21.1). NEXT: the flip.
   Done s109: integer members, fills and bits spreads (and their translations).
   Done s110: anonymous structs (types, coercion, literal construction, `(a: T)` type
   error + fix + migrate; 089).
5. Flip: revised by default, delete the old front end, the marker and the translator;
   delete/rewrite the old-only tests in step 3; difftest emits the revised syntax (then
   drop the `gamma migrate` line in ci.yml's "Tree-sitter grammar on generated programs"
   and the earlier-syntax skip in editors/tree-sitter-gamma/scripts/parse-corpus.sh);
   refresh the seed; CHANGELOG Breaking entry.
6. Code blocks of guide/README/primer/std.md/contributing/design docs and lib doc
   comments: DONE s111 (scratchpad converter: each block through `gamma migrate`, then
   `gamma check` on the marked block; doc_examples appends the marker until the flip).
   LEFT: guide PROSE still names earlier forms (~170 hits: `else` fallbacks, `?.`,
   `union` for tagged unions, `x!` on optionals, newline rules): grep docs/guide for
   `else`, `?.`, `union`, `newline`; editors' version-independent samples; LSP;
   conformance tests from the new spec text.

## 0. Compile-time memory safety (user-approved, decisions/084)
- Phases 1-2 and phase 3 for `stale-element-pointer` done s98 (§15.6, §15.7,
  check/dead.gm, check/dead_lint.gm). Optional, only with evidence: `dangling-address` on
  the engine (needs a store rule: phase 4 `#keeps`), merging escape.gm/dangling.gm,
  applying the 185/25 suggested contracts to compiler/ (no user benefit: not a library).
- Phase 4 only with evidence (`#keeps`, wrong-allocator free, `with … on` kills).
  Constant bounds done s100 (§7.9, decisions/085).
- Oracle (tools/difftest/memory, 085): extend the generated sublanguage when the rules
  change or grow (struct field paths, `#tied` results, returns, `try`/`else`, params);
  a new rule without oracle coverage is a gap.

## 1. Tooling gaps
- Safe on Windows/macOS: Peregrine Fil-C evaluated s88 (decisions/078): blocked on its
  missing ucontext (fibers); re-test when a new Fil-C release lands, then the 078 gap list.
- Windows: Safe (Fil-C is Linux-only; see above), `gamma debug`, gdb printers are Linux-only. ARM64
  Windows: builds, CI job added s84 (gotchas/platforms.md). (Quoting is
  done: runtime gm_win_cmdline + rt_test.c; cache root made 0700 on POSIX only, Windows
  relies on %LOCALAPPDATA%'s ACL.) Windows-only code paths (spawn, install.ps1,
  gm_fs_open_dir) are exercised only by Windows CI.

- Agent-facing CLI: follow-ups done s101 (decisions/079). Re-run the cold-agent trial
  after big primer edits (trial 3 validated the compressed one).

## 2. Performance (measure first; callgrind recipe in docs/contributing.md)
Empty: s85 (decisions/077) did or dropped every follow-up. Leftovers noted there (payload
copy for `return Some(local)`, aggregate straight into a wrapping optional) are small; do
them only with a profile that shows them.

## 3. Testing and robustness
- Fuzzing: more differential coverage (tools/difftest: new constructs in its generator).
  (Targets: parse, fmt, check = front end, lower = + prepare_codegen + cgen (s75; the 961
  examples/conformance programs pass through it), manifest, archive.) Tree-sitter as a
  second parser: done s84 (CI editors job parses 300 difftest programs per run; 2,200 seeds
  checked locally, all clean).
- ASan lane (weekly schedule): first annotate fiber switches in runtime/gm_rt.c
  (`__sanitizer_start_switch_fiber`/`__sanitizer_finish_switch_fiber` under
  `__has_feature(address_sanitizer)`/`__SANITIZE_ADDRESS__`), else heap blocks used as fiber
  stacks give false reports (s86: example2_heap_fibers). Stack-overflow and huge-alloc tests
  need `//! ubsan: skip`-like skips or allocator_may_return_null=1. UBSan lane: done s86.
- Editors (need a desktop, the user's): Zed extension untried in real Zed; Emacs mode
  tested in batch only (CI).

## 4. Standard library (spec §22, decisions/080)
Every starter row of examples/README.md has a tested reference example (s91): the nine
domains are complete. New modules only with evidence (keep the ceilings). Follow-ups:
- std/big follow-ups if a program needs them: subquadratic `to_string` (D&C by 10^(9·2^k);
  now O(n²): 77k digits 107 ms, 456k digits ~4 s in Fast), bitwise ops on negatives.
- http follow-ups if evidence: `Date` header, keep-alive, concurrent serve on threads.

## 5. Language (only with evidence)
- Platforms: FreeBSD (no FreeBSD machine or CI here). Embedded (32-bit MCU) profile:
  BLOCKED on 32-bit targets: `gamma build --target=thumbv7em-none-eabi` /
  `riscv32-unknown-none-elf` with clang 18 stops at the driver's `__int128` check
  (native.gm). Needs a software i128/u128 in cgen (arith, bits, helpers, consts, expr: ~50
  uses) and gm_rt (~37 uses), e.g. a two-word struct with helper functions when the C
  compiler lacks `__int128`; then a freestanding harness test on thumbv7em/riscv32 (qemu
  not installed). x86_64/aarch64 freestanding already works (tests/harness/freestanding).

## Small cleanups (only when touching the code)
- check: generic_call_packed's per-argument loop; write_expr's big match.
- lir: `Tir` escapes (lower.gm `escape`) are NOT dead (checked s92): interp turns one into a
  runtime "left over from generic checking" failure, cgen into an unsupported message, so
  code generic checking leaves behind still compiles. Removing it is a behaviour change.
- Duplication left on purpose (s92 refactor sweep): compiler/bigint (value API, used by
  const eval in 15 modules) vs std/big (in-place API): porting is perf-sensitive, needs a
  measured plan; pkg/support.gm's one-line aliases of load (40 callers) are a facade;
  the two dump `target_text`s differ in output (dumps are tested).
