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

## S. Syntax migration follow-ups (decisions/088, 089)
The switch is DONE (s111): one syntax, marker/translator/old grammar deleted. Left:
1. Guide PROSE still names earlier forms (~170 hits; code blocks are done): grep
   docs/guide for `else` fallbacks, `?.`, `union` meaning a tagged union, `x!` on
   optionals, newline rules (§2.8 now: newlines are whitespace). Also the primer's prose.
2. Messages that say `union` for a tagged union (sweep `check/`, `sema/`).
3. Optional cleanup: AST `PatternKind.Bind` vs `Whole` (089 "LEFT"); fmt's continuation
   indentation (`fmt/layout.gm continues_line`, `continues_with_name`, lexer `line_binds`)
   still follows the old newline rules: check what the revised layout needs.
4. LSP completion after `x.` followed by a line break (the parser now reads past it).
5. Conformance tests derived from the revised spec text where coverage is thin.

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
