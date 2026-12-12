# Project history (compact; details in git log, decisions/ and the CHANGELOG)
Sessions are numbered sNN; PR numbers are chroma04/gamma-lang pull requests.

## Rust reference era (s1–s37, Oct 8–23 2026)
- s1–s8: spec critical pass; Rust implementation M0–M12 (front end, sema, TIR, interpreter,
  C back end, effects, generics, comptime, fibers, modules/tests, FFI, std); Safe mode via
  Fil-C (017); stdlib policy §22 (018).
- s9–s16: perf rounds, bytecode VM, tooling (packages, LSP, editors, release: 023),
  design review → thesis + principles in spec §1 (025), `needs` effect syntax (026).
- s17–s30: v0.1.0 prep and dogfood examples, fix-its (028), lint (033), wasm32-wasi (034),
  coherence review (030), Cranelift back end (later removed).
- s31–s37: website + playground (036), errors policy ch. 23 (037), HashMap to std (038),
  complex + `#vec` (039), `#soa` (040, 042), stdlib batch (041).

## Self-hosting (s38–s50, Oct 24–27)
- s38–s42: gammac in compiler/ (043): lexer, parser, loader, declarations, checker to
  800/800 parity with the reference; comptime evaluator (046); `?x` pattern (047).
- s43–s46: C back end (048) and bootstrap; port of every `gamma` command; coverage (050);
  interpreter (051).
- s47–s50: Rust retired, C seed bootstrap (052; tag rust-reference-final); test harness in
  Gamma (053); pain-point sweep (054).

## Self-hosted era (s51–s87, Oct 28 – Nov 22)
- Perf rounds: compiler (055, 057, 058, 062, 063, 068 = check −41%, 069 copy elision,
  072, 073 shared template bodies = compiler C −13%, 077), interpreter VM (056, 064, 067),
  playground root stack (059), incremental C units (065), fast bootstrap (066).
- Refactor rounds s64–s66; stale-element-pointer lint (060); tuple spreads (061). The
  idioms handbook was removed in s63 (user: directionless): learned patterns go into the
  guide chapter they belong to.
- Releases: 0.2.0 (2026-10-30), 0.3.0 (s76: changelog regrouped Breaking first, versions
  bumped everywhere), 0.4.0 (s87: Language, Tooling, Speed folded per area, Documentation,
  Fixed; `scripts/` moved to `tools/`).
- s75: struct-error lifting rejected (071); guide for Zig programmers; `lower` fuzz target.
- s79–s83: LIR (075): compiler/lir, both back ends translate every body from LIR;
  tree evaluator, code.gm, vm_compile and TIR body code deleted; analyses stay on TIR.
- s84 (076) roadmap sweep, s85 (077) perf follow-ups (roadmap §2 empty since), s86 bug
  sweep (compile-time recursion crash, closed_const, LSP hover; difftest, ASan+UBSan,
  libFuzzer and fmt round trips clean).

## Agent CLI, std domains, memory safety (s88–s103, to Dec 6)
- s88: Peregrine Fil-C for Safe on Windows/macOS (078): blocked on missing ucontext.
- s89, s101: agent-facing CLI (079): `gamma primer` (docs/primer.md, tested examples),
  `gamma spec`, `gamma doc std/X` (+ `--brief`), AGENTS.md from `gamma new`/`init`,
  citation check, `--diag-format=json` `spec` field.
- s90–s91: std admission by closed domains (080), default results of `fn` operations
  (081); every domain done: csv, stats, url, http, term, compress, image, regex, toml,
  big, glob, cli `Command`, with a starter example each.
- s92 evidence-driven refactor (load/toml.gm → std/toml). s93 whole-language review (082),
  s94–s95 its follow-ups (OOM as `Alloc.exhausted`, lints). s96 `#simd`/`[E]T` dogfooding
  (083). s97: 0.5.0 release prep (2026-12-04).
- s98: compile-time memory safety (084, user-approved): §15.6 dead values
  (check/dead.gm), §15.7 `#tied`/`#invalidates` contracts, stale-element-pointer on the
  engine in may-mode (check/dead_lint.gm). s100 (085): difftest dead-value oracle,
  constant bounds §7.9. s99 bug round (generic-body re-reports, checkout std root).
- s102 (086): bench/game, all 10 within 2× of C (lazy-DFA regex, 64-bit big limbs,
  allocator `remap`, `v.swizzle`). s103 (087): every open pain point redesigned or
  rejected; `const N: usize` parameters, field-path contracts, mask `first()`.

## Syntax redesign (s104–s113, to Dec 12)
- s104: user-designed redesign reviewed with the user; whole spec revised (088, PR #165).
- s105–s110 (089): dual front end (per-file marker), translator `gamma migrate`, repo
  migrated (seed refreshed so it reads the revised syntax), tree-sitter/Emacs/Zed/vscode
  moved, the missing features (integer members, `..x` fills and bits, anonymous structs,
  type functions, `and` lifting, `enumerate` → `(usize, T)`).
- s111 (PR #171): documentation code blocks translated; then THE SWITCH: one syntax;
  marker, earlier grammar, newline tokens, `?.`, `gamma migrate` deleted; recovery
  resumes at separators (`parse/seq.gm`).
- s112 (090, PR #172): one bare-name pattern kind, `present-only-binding` lint removed,
  enum wording, fmt continuation rules, guide prose, stray-operator error; tree-sitter
  parser halved (23 → 11 MB) and its condition-chain bug fixed.
- s113: 0.6.0 release prep (2026-12-12): Unreleased regrouped into `## 0.6.0` with an
  intro (Breaking, Language, Standard library, Tooling, Speed, Documentation, Fixed);
  versions bumped (INDEX.md list, plus tree-sitter src/parser.c `minor_version`); seed not
  refreshed (version string only). CLAUDE.md → AGENTS.md (CLAUDE.md = `@AGENTS.md`), with
  a read-the-primer instruction; memory cleaned (history compressed, fixed bug deleted).
- s114: full codebase architectural & tech-debt refactor: fixed `lir/checks.gm` `with`-block
  bounds-check elision soundness bug, `vm_builtin` leak on traps, `#global` transitive codegen,
  float min/max signed zero, `http` chunk overflow; decoupled module graph (`sema/program.gm`,
  `load/roots.gm`, `driver/link.gm`, `linting/` → `lint/`, `ide` reuses `Loader.parsed`,
  `cgen` pure leaf); dissolved `parse/seq.gm`, embedded `Frame` in `FnCx`, type-safe
  `DvAnchor`; split monoliths across `compiler/`, `runtime/` (12 amalgamated `rt_*.c`),
  `lib/core/` (7 prelude files), and `lib/std/` (10 modules + `ascii.hex_value`); replaced
  harness subprocesses and O(N²) timing scans; refreshed bootstrap seed.
