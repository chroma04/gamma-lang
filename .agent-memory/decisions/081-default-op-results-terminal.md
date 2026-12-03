# 081 Default operation results; `terminal` on Out/Err/In (s90, user-requested)

User asked (after "terminal colors and pipes/files, disregarding compatibility"): add a
terminal query to the standard streams AND a general rule so effects can grow optional ops.

## Language: default results (§12.1, §12.4)
- `op: fn(params) -> T = e`, `e` a constant expression of `T` (same machinery as parameter
  defaults: `check/consts.gm` default_value/default_const, evaluated in the effect's module).
  Only `fn` ops (`esc`/`ctl` → error in sema/fnsig.gm). A handler may omit the clause.
- Chosen over a body (`=> expr`, my first suggestion to the user): a constant needs no scope
  rules for the effect's names inside someone else's handler, and generalizes §11.2.
- Implementation: literals — check/handlers.gm `default_clause_fn` synthesizes a nested
  clause fn whose TIR body is the constant; declarations — check/handler_decls.gm
  PendingClause `{clause: null, default: (value, module)}`. Eager check of every
  non-generic effect's defaults in consts.gm `check_declared_defaults`; generic effects'
  defaults are checked per instance that uses them (spec says so).
- Tests: tests/conformance/run/effect_default_result.gm, check/effect_default_result.gm;
  tree-sitter `operation` gets `optional(seq('=', field('default', $._expression)))`.

## Core: `terminal: fn() -> ?TermSize = null` on Out, Err, In (§12.9, §21.7)
- `TermSize{columns, rows: u32}` (universe type; 0,0 = terminal of unknown size).
- Intrinsic `@term_size(fd: i32) -> i64` (SysOp.TermSize): -1 not a terminal, else
  cols<<32|rows. Runtime gm_term_size: POSIX isatty+TIOCGWINSZ (sys/ioctl.h added to
  gm_rt.h), WASI isatty→0, Windows GetConsoleMode + enables
  ENABLE_VIRTUAL_TERMINAL_PROCESSING on output consoles.
- Native (runtime-installed) Out/Err handlers: op 1 handled in cgen/calls.gm
  `native_terminal` and interp/calls.gm `native_terminal` (host's own Out/Err.terminal()).
  Interp SysOp.TermSize also asks the host's streams. Test runs: captured → null.
- REPL uses In/Out.terminal() instead of foreign isatty.
- Bootstrapping: stage1 = old gamma builds compiler with the intrinsic but OLD prelude;
  stage2 builds with the new prelude; then seed refreshed in the same PR.

## std/term
- `color_enabled(terminal: bool)`: FORCE_COLOR/CLICOLOR_FORCE (non-empty, not "0") > NO_COLOR
  (non-empty) > not a terminal → false > TERM=dumb → false > true (TERM unset is fine:
  Windows). `painter()` (Out) and `error_painter()` (Err).
