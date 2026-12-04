# 084 Compile-time memory safety: plan (s98, 2026-12-04) — PROPOSED, awaiting the user

User brief (s98): beef up compile-time memory safety; permissive (reject only if provably
unsafe), annotation-minimal (sacrifice power before demanding annotations); Safe = Fil-C
stays the safety mode; Debug/Checked get static checks only (no run-time cost); breaking
changes OK. Full plan, literature, alternatives: docs/design/compile-time-memory-safety.md.

## Chosen shape (pending the user's answers to the doc's §9)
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
heuristics) · 4 evidence-gated: `#keeps(x in p)`, wrong-allocator free, constant index.
