# Code map: agent-facing pointers
The full, maintained map is docs/architecture.md (a test requires it to name every
`compiler/` module). This file adds only what an agent needs on top of it.

- `compiler/` = `gamma` (package gammac, built Checked via compiler/gamma.toml). main.gm
  dispatches; driver/ (options.gm, flags.gm CLI table, native.gm, link.gm, toolchain.gm,
  rtcache.gm, pkg_cache.gm, run_cache.gm). Pipeline: syntax/ → parse/ → ast/ →
  load/ (modules; core.gm loads multi-file lib/core; roots.gm finds std/core/runtime) →
  sema/ (declarations, layouts, program.gm backend view) → check/ (bodies → TIR; see
  checker.md) → tir/ → eval/ (comptime, structured values, decisions/046) → interp/ or
  cgen/ (pure leaf backend; interp/repl/testing do not import cgen).
- interp/: every body TIR → LIR (compiler/lir/{lower,lower_ctrl,lower_pat}.gm) →
  vm_lir{,_inst,_ctrl,_place}.gm → Ins (decisions/075); vm_gen.gm generic byte-level Ins,
  bc.gm 16-byte Bc forms, vm.gm dispatch loop (keep `vm_run` untouched for `GM_LONG_FN`
  budget), vm_call.gm, vm_slow.gm, node.gm, memory.gm, frames.gm, fiber.gm.
- cgen/: names.gm stable C names (`gm_f_<name>_<hash>`), units.gm split by owning file,
  shared inline small fns, bodies from LIR in lirc{,_ctrl,_split}.gm (long lists:
  lc_segments C blocks + outline.gm helpers; decisions/048, 065, 068, 069, 075).
- Tools: pkg/ testing/ fmt/ doc/ lint/ (command.gm folded from linting/) fix/ repl/ ide/ lsp/.
  - `gamma lsp` = lsp/supervisor.gm, which spawns `gamma lsp --worker` (the real server,
    lsp.command) and restarts it after a trap; test hook GAMMA_LSP_DEBUG_TRAP +
    request `gamma/debugTrap`. ide/ reuses `load.Loader.parsed` (no double-parse).
  - `test/bench --backend=interp`: testing/run.gm re-runs gamma with the hidden flag
    `--run-test=j` per test (driver.run_interp_entry); flags with `hidden: true` stay out
    of the usage text.
- `lib/core`: multi-file prelude (`prelude.gm`, `system_io.gm`, `iter.gm`, `alloc.gm`,
  `test_runner.gm`, `test_fs.gm`, `test_net.gm`) + `list.gm`, `map.gm`, `slice.gm`; may use
  core-only intrinsics (@heap_*, @alloc_tag/@alloc_check, @copy_elems), prelude privates,
  `is`/@hash on params.
- `bootstrap/seed/` = the build's C units (decisions/066), adopted by gamma0; `build.sh`,
  `verify.sh`; `tools/refresh-seed.sh`.
- `runtime/gm_rt.{h,c}`: `gm_rt.c` amalgamates 12 `rt_*.c` modules (expanded by
  `driver/native.gm:read_runtime_c` for single-TU / `--emit-c` builds); Debug extras
  (poison, 0xAA, backtraces) = spec §18.3.
- `tests/harness/`: the test harness (package harness, depends on gammac).
- Back ends: interpreter (`--backend=interp`) and C (gcc/clang, MinGW, Fil-C Safe,
  wasm32-wasi, freestanding); `run` defaults to C. Modes `--mode=debug|checked|safe|fast`.
- History: the Rust reference implementation was retired (tag `rust-reference-final`,
  decisions/052); Cranelift went with it. Decisions before 043 name Rust files (src/*.rs);
  gammac's modules mirror them one to one.
