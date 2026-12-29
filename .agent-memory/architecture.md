# Compiler & Runtime Internals

Supplements `docs/architecture.md` (which must name every `compiler/` module). Records only
non-obvious mechanics needed to modify the compiler safely.

## Pipeline & module boundaries
- `compiler/` builds `gamma` (package `gammac`). `main.gm` dispatches; `driver/` handles CLI
  flags, native builds, toolchain detection, runtime/unit/run caches.
- Front end: `syntax/` -> `parse/{parser,expr,stmt,lits,items,types,pattern}.gm` -> `ast/` ->
  `load/` (`core.gm` loads multi-file `lib/core`, `roots.gm` locates std/core/runtime) ->
  `sema/` (decls, layouts, `program.gm` backend view) -> `check/` -> `tir/` -> `eval/`.
- Back ends are decoupled leaves: `interp/`, `repl/`, and `testing/` do not import `cgen/`.
  All back ends lower function bodies from LIR (`compiler/lir/{lower,lower_ctrl,lower_pat}.gm`, then `checks.gm`, and `versions.gm` if `Ctx.versions`);
  inspect lowering with `gamma lir FILE`.
- `lir/lower.gm` `escape` (`Tir` escapes) is NOT dead: generic checking can leave expressions
  that interp rejects at runtime and cgen reports as unsupported without breaking compilation.

## Checker (`compiler/check/`, `compiler/sema/`)
- `FnCx` (`check/func.gm`) represents one outermost function body, embedding `using cur: Frame`
  as its first field. Nested lambdas/clauses swap `cur` via `enter_fn`/`exit_fn`. Scopes are
  shared; `scope_depths` tracks frame ownership and cross-frame reads become `Upvar(levels)`.
- Literal inference queues coercion obligations checked in `finalize.gm`; `FnCx.settle`
  resolves literal variables early at spec §6.1 sites (`@type_of`, atomics, `print`, `with &x`,
  `expect_eq`, literal-only generic args).
- Generic layout intrinsics (`@size_of`, `@align_of`, `@offset_of`) MUST defer via TIR
  `.SizeOf` / `.OffsetOf` when `tys.has_param(t)` and resolve during monomorphization in
  `check/program.gm` (monomorphization clones generic bodies; depth limit 256).
- Generic handler declarations live in `check/handler_decls.gm` (`HandlerTemplate`, cached in
  `Sema.handler_instances`; concrete declarations win over generic templates).
- Spreads (`spread.gm`, `ArgBinder`): once any spread appears, all args bind to temps in
  written order; `finish_call` hoists indirect callees / receivers.
- Post-check body analyses (`check/program.gm` order): `check_escapes`,
  `check_dangling_addresses`, `check_dead_values` (`dead.gm`, `dead_domain.gm`,
  `dead_contract.gm` — `dv_`/`Dv` prefix, type-safe `DvAnchor`, §15.6–§15.7),
  `check_continuations`.

## Interpreter (`compiler/interp/`)
- Translates LIR -> `Ins` (`vm_lir{,_inst,_ctrl,_place}.gm`) -> 16-byte `Bc` (`bc.gm`) ->
  register VM dispatch (`vm.gm`, `vm_call.gm`, `vm_slow.gm`, `memory.gm`, `frames.gm`,
  `fiber.gm`). Keep `vm_run` below `LONG_FN_NAMES` (4,000; it is ~2,500): Clang ≥19 builds a
  `GM_LONG_FN` at `-O0` and the loop runs ~20x slower (the selfhost fixed-point test fails
  on ANY compiler function marked `GM_LONG_FN`/`GM_HUGE_FN`). `vm_run` is over
  `outline.gm` `LONG_BODY`, so one run is outlined and all its locals live in the frame.

## C back end (`compiler/cgen/`)
- `names.gm`: content-stable C symbols (`gm_f_<name>_<hash>`).
- `units.gm`: splits large builds by owning file into cached object units + `DATA_GROUPS`
  data units; shares small/inline functions. Every declaration in `parts.data` MUST be a
  single line starting with `static `, `extern `, `#`, or `static inline `.
- `lirc{,_ctrl,_split}.gm`: translates LIR to C, segmenting long instruction lists into
  blocks and outlining huge functions (`outline.gm`).
- `consts.gm`: emits immutable `static const` arrays/structs (in topological order, with
  `typedef`s in `consts.types` for mixed byte+pointer constants) so C optimizers constant-fold
  and devirtualize vtables; falls back to `gm_init_consts` for `GM_PTR_TAG` relocs, unaligned
  relocs, cycles, and mutable `gm_g*` globals.
- `lir/spec.gm` (shared) + `cgen/spec.gm` + `lirc.gm` + `calls.gm`: specializes direct calls inside single-handler `with`
  bodies (both handler literals and `handler E for T` declarations) in non-Debug builds, and
  elides `gm_unw` checks via `may_unwind_spec` when no handler clause can exit.
- `calls.gm`: `call_indirect` applies `GM_PTR_UNTAG` ONLY on the tagged branch of `hidden`
  calls; plain indirect calls invoke `p` directly so constant function pointers devirtualize.
- `types.gm`: `field_cty` returns `null` for `#simd` arrays so mirror structs preserve vector
  alignment instead of falling back to unaligned plain C arrays.

## Native back end (`compiler/native/`)
- One namespace over all files; pass order is in `lower_main.gm` (`optimize_fn`, `compile_fn`).
- Invariants: a register integer is always extended to 64 bits by its Gamma type (`Store` drops
  a needless `Ext` in `isel.gm` only); >64-bit ints are 16-byte memory pairs; `f16` is its bits
  as `U16`; no `.Copy` may reach the emitter (`drop_copies`); phi args may be `NONE`; with any
  vector op in a function every home is 16 bytes (`Emitter.wide`).
- `FINAL` (`ty2` of `Store`/`MemCopy`, `spec.gm`) marks frame memory written once; `Param.ty2` is the
  integer type of a Gamma parameter (`range_of` trusts it), never of an exported function's.
- `&f.ins[v]` and `terminator(..)` dangle after `new_ins` (`invent`, `emit`): copy with `^`. The Safe self-build
  (`selfhost`) finds it.
- `vectorize` needs loops tested at the head: it runs before `invert_loops`. `round.gm` flattens the
  body to `z.xs` (read instructions with `z.view`, which replaces inner phis; `invent` makes ones
  that are in no block). All is computed before any store, so a bad lane can go back to the old loop.
  On WASM an index is `Ext.U32(..)`: `straight` (with a bound) or `cut` (addresses only) lets `affine`
  see through it.
  `Block.rest` marks loops left over, not to be vectorized again.
- F32/F64 values may feed vector ops: only their first lane is defined.
- Slots aligned > 16 are over-allocated and aligned in `isel.gm`, only if they survive SROA.
- `rt_native.c` `_Static_assert`s mirror the offsets in `lower_fn.gm`/`lower_type.gm`.
- Safe: `Body.sides` (what an address's memory is), `Body.spots` (own variable / part of a pointee),
  `Body.views`. A value in flight has its capabilities `round_up(size, 8)` past it (32-bit words: low
  halves there, high halves as far again, `with_caps`); that area must always be initialized. `with_side` changes an id without a side in place, else makes a new one:
  never drop a side by hand, use `bare`/`pointer`/`as_pointer`. Slow paths must not use the address
  of a slot that `sroa.gm` should split: they go through a slot of their own.
- Debug builds do not inline (backtraces show frames).
- WASI: `prepare_wasm`/`emit_wasm.gm`/`wasm.gm` replace `isel`..`emit`. Registers' ints stay 64-bit,
  pointers are `.U32` in memory (`g.ptr_mt()`); a call says each argument's type by `ARG_FLAGS`; a
  function's address is its table index, bit 31 marks a plain one (`gm_nt_marks`).
- `object.gm` lays out sections; `elf.gm`/`macho.gm`/`coff.gm` write them. Win64: every struct of size other than
  1/2/4/8 goes by address, runtime ones too: call those with `call_two_rt`/`push_two`, never as two
  words. Outgoing shadow space doubles as scratch (`aside`), as there is no red zone.
- Memory: `lower_main.gm` empties a scratch arena after each function (`work`/`lowered`/`simple`);
  whatever outlives a function goes to `heap_arena()`. A crash after a table change is usually a
  value left in the scratch arena; a Safe-mode-built compiler finds it at once.
- `@asm` = a C function per statement (`lower_asm.gm`), compiled as a second cached `cc` object.
- Handlers: `Body.known` lists the handlers known at the front of `cx`; clones per `lir/spec.gm`,
  limited by `performs_soon`. `isel.gm`: `pair_results`, `carries` (`AddC`/`SubB` + `Res2`).
- `-g`: `.Line` instrs become rows; `Slot.pinned` keeps Debug locals in the frame; producer string
  says "clang compatible" so gdb skips prologues by the line table.

- Two processors: `cpu.gm` (registers), `isel.gm` (`f.arch`), `emit_{x64,a64}.gm`, `asm_{x64,a64}.gm`;
  float registers are numbers 32+ on both. A64: scratch x16/x17, v30/v31; x9 = indirect callee;
  atomics are LL/SC loops over x9-x11; frame record only if the function calls; `far` re-emits a
  function whose conditional jumps do not reach. `lower_fn.gm:place_c` is AAPCS64 (HFAs, x8).

## Core, runtime, tools, bootstrap
- `lib/core/`: multi-file prelude + `list.gm`, `map.gm`, `slice.gm`. Allowed to use
  core-only intrinsics (`@heap_*`, `@alloc_tag`/`@alloc_check`, `@copy_elems`).
- `runtime/gm_rt.{h,c}`: `gm_rt.c` amalgamates the `rt_*.c` files (expanded by
  `driver/native.gm:read_runtime_c` for single-TU / `--emit-c` builds).
- `gamma lsp`: `lsp/supervisor.gm` supervises `gamma lsp --worker` and restarts on trap.
  `ide/` reuses `load.Loader.parsed` (no double parse).
- `gamma test/bench --backend=interp`: re-executes `gamma` with hidden `--run-test=j`.
- `bootstrap/seed/`: hash-named C units of the compiler itself, adopted via
  `GAMMA_UNIT_OBJECTS` during `bootstrap/build.sh`.
