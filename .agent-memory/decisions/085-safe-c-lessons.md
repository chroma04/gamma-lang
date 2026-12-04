# 085 Lessons from Safe C (s100, 2026-12-04): oracle, constant bounds, no std pool

User asked what Gamma can borrow from safe-c-project/safe-c (C99 + annotations on a Clang
fork; sound-by-rejection ownership/borrows, `_Owned`, leaks as errors, no lifetimes,
pointer-free unions, `_Guarded_by` threads; ~53% of correct fuzzed programs rejected by
its own numbers). Its core (borrows end when what the root owns changes, decided from
signatures) = our §15.7 Owned(root, path) + `#invalidates`. User approved 3 items:

## 1 Dead-value oracle in difftest (done)
- tools/difftest/memory/memory.gm: per seed one fn over s0..s2 ([]i64), e0/e1 (^i64), l0,
  a0; statements Make/CopyS/SliceS/ElemS/ElemL/CopyE/Free/Read/Write/Len/Push/Deinit/
  Touch(contract-less call with &l0) under If/For(0..n)/With(flat body)/Defer.
- Model of §15.6/§15.7 from the spec text (anchor bits: token per statement id, OWN_LIST,
  OWN_ARENA; ∩ joins, loop fixpoint, defers at block end). Simulation over c0,c1 × n∈0..3
  (12 runs); list element pointer "ended" after any push (contract semantics).
- Oracle: reported lines == model lines; every reported line that runs is dead in every
  run. Run variant = drop statements dead in some run, bad frees (non-whole, wrong
  allocator) AND model errors (unreachable code!), iterate to fixpoint; called first in
  main. Own rng stream (seed ~ const) so other programs are unchanged. `--oracle-only`
  (10k seeds 35 s on 4 cores), `--print-oracle SEED`.
- Found 2, both fixed: (a) `free` killed the arena's Owned(a0,[]) anchor → other arena
  blocks rejected (false rejection): dead.gm `dv_freed` drops owned anchors with empty
  path; §15.6 kills bullet. (b) forget (contract-less mutable arg) skipped dead locals in
  dead.gm but spec said all; kept checker (sound), spec says "live" (§15.7).
- After: 10,000 oracle seeds clean; 400 full seeds clean.
- Not covered yet (ideas if wanted): struct fields (owned paths ≥ 2), `#tied`
  (hash map get_ptr), returns/delivered values, `try`/`else`, nested `with` bodies,
  function params; the trap oracle (check off + Safe build) was not built: the model +
  simulation give both directions without Fil-C.

## 2 Constant bounds (done, §7.9)
- compiler/check/index.gm `const_bound` (Int, Coerce, typed Const via const_value,
  plain + - * / %), `check_const_index`, `check_const_slice`; called from finalize.gm
  fin_expr on `.Index(_, _, true)` / `.Slice` when no error was reported in the subtree.
  Arrays and ^array only (not enum arrays, not ParamArray); reversed lo > hi on any base.
- Corpus: zero hits in tests/examples/lib (nothing indexed past an array on purpose).

## 3 Generational handle pool in std: NOT added (evidence)
- §22: domain 4 is complete (s91) → only the foundation route; reason 1 needs the same
  helper written independently in ≥ 2 programs of different domains. Repo (~200k lines):
  none. Graphs here (compiler ids, routes.gm Dijkstra) use dense u32 indices into Lists
  with no removal; the only generation counters are lsp/supervisor.gm (child restarts)
  and interp/memory.gm tombstones (an allocator), neither a pool.
- Mainstream stds (C++, Rust, Go, Zig, Odin) ship no graph type or slot map; Python only
  graphlib.TopologicalSorter. The shape varies per program (payload in slot or not,
  free-list policy, handle width).
- Instead: guide 09-memory.md "Structures that refer to each other" (indices; a tested
  45-line generational Pool example). Revisit if two independent programs write one.
