# 084 Compile-time memory safety (s98, 2026-12-04) — ACCEPTED; phases 1-2 + 3 (stale lint) done (s98)

User brief (s98): beef up compile-time memory safety; permissive (reject only if provably
unsafe), annotation-minimal (sacrifice power before demanding annotations); Safe = Fil-C
stays the safety mode; Debug/Checked get static checks only (no run-time cost); breaking
changes OK. Full plan, literature, alternatives: docs/design/compile-time-memory-safety.md.

## User's answers (s98): all four as recommended
1 read-based dead values, `len`/`addr()` exempt · 2 growth fns (`push` etc.) get
`#invalidates` · 3 attributes `#tied(p)`/`#invalidates(p)` · 4 Safe stays a run-time mode.

## Phase 1 as built (spec §15.6 is normative)
- compiler/check/dead.gm (`check_dead_values`, run in check/program.gm after
  check_dangling_addresses). Anchors encoded u64: Local `l<<2`, Token(expr addr)`|1`,
  Param `|2`, Own `|3`. Loop fixpoint; delivered values checked per leaf against the kill
  log of the exit. errdefer on `return` of non-`!e` with unknown err → forget assigned.
- Overlap with escape.gm/dangling.gm avoided, NOT merged (merge = phase 3): Return leaves
  that `d_held` sees as direct addresses are skipped; `p = &x` with x in a deeper scope than
  p drops Local(x) (`dv_without_outlived`), since §15.1 already reports the store.
- Exempt reads: `s.len` (SliceLen of bare local), `addr()` of a local or of its `.ptr`.
- Corpus gate: self-build + full tools/test.sh produced zero hits on correct code (the one
  hits: conformance run/double_free, safe/double_free, safe/use_after_free do it on
  purpose; frees moved into helper fns so the run-time traps are still tested).
- Speed (callgrind Ir, `gamma check compiler`, `gamma build compiler -o` both ways, call
  commented out in a scratch copy): without pass 2,053M. First version: >2 min (upvar
  scan was O(defs × program); now one pass, `dv_upvar_writes`) → 2,395M (+17%). Kept:
  skip bodies with no free and no stored local address (`dv_scan` → `kills`), kill only
  `addressed` locals at scope end, an address passed straight to a non-free call (method
  receivers) does not count as stored, lazy copy in `dv_join`/`dv_inter`, sized arrays →
  2,119M (+3.2%; ~2/3 of it is the prescan walk of all 5,024 bodies). Wall ~+5% (noisy).
  Next idea if needed: fuse the prescan into check_dangling_addresses' walk.
- Not done in phase 1: kills at `with … on` completion (moved to phase 4); a `break v`
  conformance case (only `with`/`for`-with-value can deliver one; covered by code only).
- Bug fixed alongside: literal-typed `&a` into `?^T`/`E!^T` (check/coerce.gm wrap path).

## Phase 2 as built (s98; spec §15.7 is normative)
- sema: `FnSig.tied: ?u32`, `FnSig.invalidates: u64` (param-index bits), set by
  `apply_contract` (sema.gm) from attrs collected in compute_decl; `holds_pointer`
  (generics.gm). Hover: ide/info.gm `fn_contracts`. doc prints attrs from source; fmt keeps.
- dead.gm anchors, 3 low bits: Local 0, Token 1, Param 2, Own 3, Owned(id) 4 (id into
  `w.owned: List(DvOwnedKey{root, path: []u32})`, interned per body), whole-marker 5
  (`dv_exact(a)`: value points at the WHOLE object a). `dv_locate` → DvLoc{anchors, root,
  path}: Local → root itself; Field extends path; Deref(x) root = x's single whole anchor;
  Index/other → no root. invalidate kills `dv_owned_under(root, path)` (prefix). Assign and
  mutable `^T` args to contract-less params FORGET (not kill) owned-below. Tied result =
  Owned(argplace) ∪ (arg anchors minus whole, only if param is ptr/slice to pointer-free
  data: `dv_points_into`). Regions: new/make/make_fill/make_aligned/dupe directly in
  `with E` (E: prelude Allocator) get E's owned anchors.
- Prescan: contract calls set `kills` only if a non-param tracked local (or mutable param)
  exists or the body has a defer (DvScan.contract/defers).
- Annotated (48 std + core list/map/arena): see CHANGELOG Unreleased. NOT annotated on
  purpose: bytes.Reader take/rest, str.Builder (no kills; tied adds nothing), csv `next`
  #invalidates (would kill the header's fields too: owned granularity is per field path).
- Corpus gate: full tools/test.sh clean except tests that did it on purpose
  (safe/arena_after_deinit moved its allocation into a helper; lint stale_element_pointer
  lost 4 cases that are now errors → check/contracts.gm).
- Mutation run (scratch script: defer X → X): free 27/29 compile (2 in test blocks, not
  analysed by check); deinit 157 equivalent (container reuse is legal). Lint 0, Debug 0.
- Cost (callgrind, `check compiler`): pass 177M Ir = 7.9% (phase 1: 82M, 3.1%); walks
  1,057/5,050 bodies (phase 1: 317). Dropped nothing else; idea if needed: fuse prescan
  into check_dangling_addresses' walk (prescan alone ~60M).
- Build: lib/core attrs need the two-stage build (stage A = new compiler/ + main's lib,
  built by the old seed compiler; stage B by A) and `tools/refresh-seed.sh stageB`.

## Phase 2d + 3 as built (s98)
- compiler/check/dead_lint.gm `possible_dead_values(s) -> DvLintResult{findings, sums}`:
  dv_walk_body(may: true) — DvState.may ⇒ dv_join ∪ anchors / dead-if-any; dv_kill in
  may-mode applies only kills with `why.call` (but records all kills in the summary);
  dv_read pushes DvFinding; dv_check_leaves in may-mode only records the tied summary.
- DvSummary{inval: [](arg, path ≤4), tied, tied_many}, by fn (templates). Recorded at
  the call (`dv_note_place` in dv_call: a kill only reaches owned ids already interned,
  so recording via kills alone missed `grow(l) { l.push() }`) and via free kills. Applied
  at calls with no contract: kill owned under argplace.path ++ x.path.
- Worklist seeded with a post-order of the call graph (callees first): 15,333 walks →
  far fewer; `gamma lint compiler` 1.9 s → 1.1 s (old lint 0.86 s). Next idea if needed:
  cache dv_scan per body across re-walks.
- lint/stale.gm deleted; Finding.StaleElementPointer now (span, name, call, param, at,
  inferred). New rules allow-by-default in load/manifest.gm (LINT_RULES [29]); findings
  and suggestions pushed in lint/checked.gm run_checks; fix inserts the attribute at
  item.span.lo (after the doc comment). Corpus: 185 missing-invalidates, 25 missing-tied
  on compiler/examples/harness (plausible; not applied).
- Before/after (scratch script over compiler, harness, tools, examples, conformance run
  + lint test): old = 8 test cases + 1 FP (run/contracts_allowed.gm:35, slice kept across
  `l = list()`); new = 7 test cases (the `s.len` one is allowed by §15.6), FP gone.
- NOT done (reason in the design doc §8): `dangling-address` stays on check/dangling.gm
  (a store rule the engine lacks); escape.gm/dangling.gm not merged into dead.gm.

## Chosen shape
- Compile errors = *manifest* errors (incorrectness-logic sense): a spec-defined MUST
  analysis (∩ joins, JLS-ch.16 style, modelled on check/cont_check.gm) over locals only.
- New rule "dead values": after an object's lifetime ends, pointers into it are dead; any
  use but overwrite / `len` / `addr()` is an error where certain, UB otherwise.
- Anchors: Local(x), Token(t) (fresh per evaluation), Owned(root.path). Kills: scope end,
  free/free_aligned/destroy, defers on exit paths BEFORE the exit's value is delivered,
  `with … on` end, `#invalidates(p)` calls. Resets: assignment; a call given `&b`
  mutably resets b's tracked components; address-escaped/captured locals untracked.
- Contracts (attributes, never inferred for legality, std-only in practice, ~60 fns):
  `#tied(p)` result points into p's memory; `#invalidates(p)` call may free/move what p
  owns (push/put/reserve/deinit/into_slice/arena deinit+reset; NOT clear). Lint
  `missing-tied`/`missing-invalidates` suggests them with fix-its.
- Lexical regions: core allocations directly inside `with E` get E's Owned anchors
  (arena block after `a.deinit()` → error). No region types.
- Lint (may-mode, same engine, cross-function summaries, effect-derived no-escape: no
  Sys ⇒ no #global stores) covers latent cases. Safe builds unchanged.
- Rejected: borrow checking/lifetime types (C.8), Cyclone region types, whole-program
  inference as errors (P5, §23.2), mode-dependent errors (§23.2), second-class `^T`
  params by default (too big a break). Lesson from D DIP1000: never infer contracts.

## Evidence (s98 probes, programs in the doc's §2 table)
9 certain bugs: compile errors 0 (only direct `return &x` / `buf[..]` / store-to-outer
are caught, syntactically: check/escape.gm, check/dangling.gm `d_held` sees only a
literal `&x`, not a copy); lint 2 (stale-element-pointer); Debug run 1 trap (double
free), others print poison/garbage. Constant index past a fixed array (`a[5]` on [4]i32)
is NOT rejected today (small independent candidate). Corpus for the zero-false-positive
gate: ~197k lines of .gm in the repo; uses: 1209 `.deinit()`, 142 `defer free`, 899
`defer …deinit`, 254 `with …allocator()`.

## Phases (each one PR; details in the doc §8)
0 agree · 1 dead values + built-in kills, new compiler/check/dead.gm replacing the certain
parts of check/escape.gm + check/dangling.gm, spec §1.3/§15.1/§15.6 · 2 contracts +
regions + std annotations + suggesting lints · 3 lint on the engine (retire lint/stale.gm
heuristics) · 4 evidence-gated: `#keeps(x in p)`, wrong-allocator free (constant index:
done s100, 085). Oracle-found spec fixes (free vs arena anchors, forget on live only): 085.
