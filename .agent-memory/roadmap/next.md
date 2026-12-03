# Open work, in priority order (delete items when done; finished work goes to git log)
Outside the repo and the user's to do: package registry, hosted website/playground,
Homebrew, macOS signing, VS Code Marketplace/Open VSX and Zed extension publishing,
Linguist/nvim-treesitter submissions. (Private vulnerability reporting: enabled.)

## Always
- Keep `CHANGELOG.md` `## Unreleased` current (0.4.0 is the last release section).
- Keep `docs/primer.md` true and short when the language changes (its examples are tested;
  its prose is not). Std doc comments: fenced, language-tagged blocks only (checked). New spec sections renumbered? `cli/section_citations_name_sections`.
- New diagnostics follow spec ch. 23 (kinds, what is an error, limits in §23.5).
- Regenerate `docs/std` after std changes: `gamma doc lib/std --all -o docs/std`.

## 1. Tooling gaps
- Safe on Windows/macOS: Peregrine Fil-C evaluated s88 (decisions/078): blocked on its
  missing ucontext (fibers); re-test when a new Fil-C release lands, then the 078 gap list.
- Windows: Safe (Fil-C is Linux-only; see above), `gamma debug`, gdb printers are Linux-only. ARM64
  Windows: builds, CI job added s84 (gotchas/platforms.md). (Quoting is
  done: runtime gm_win_cmdline + rt_test.c; cache root made 0700 on POSIX only, Windows
  relies on %LOCALAPPDATA%'s ACL.) Windows-only code paths (spawn, install.ps1,
  gm_fs_open_dir) are exercised only by Windows CI.

- Agent-facing CLI follow-ups (decisions/079 "Not done"): cited sections in JSON
  diagnostics, `gamma doc --brief`. Re-run the cold-agent trial after big primer edits (trial 3
  validated the compressed one).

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

## 4. Standard library: finish the domains (spec §22, decisions/080)
Track in examples/README.md "Starter programs" (each row: a tested example using std only).
Next modules, roughly by value (starter route; keep the ceilings):
- `std/image` (domain 9, 3 rows): RGBA8 buffer, lines/rects/circles, Netpbm + PNG
  write/read. PNG needs `std/compress` (zlib/DEFLATE; std/hash/crc32 exists; Adler-32 too).
- `std/compress` (DEFLATE inflate+deflate, zlib, gzip; RFC 1950–1952): gzip-log starter.
- `std/regex` (RE2-like Pike VM, linear time, no backrefs): search-and-highlight starter.
- `std/toml` (TOML 1.0): compiler/load/toml.gm is a partial reader (pub(package), traps on
  alloc); a std version could replace it (then the compiler imports std/toml).
- `std/big` (arbitrary-precision Int; compiler/bigint is arena/trap style, needs std
  conventions): factorial-of-1000 starter. `std/glob` (fnmatch + walk via fs.entries).
- term: pipe detection needs a core op (e.g. `Out`/`Err` is-a-terminal, or an `Env` op);
  adding an op to an ambient effect breaks user handlers of it: design first (§12.9).
- Examples still to write with existing modules: Monte Carlo + CI (stats+random),
  Dijkstra/scheduler/range index (collections), run a command (process), timestamped log
  (log+time), subcommands CLI (cli), interactive prompt (io), HTTP fetch + JSON client
  (http — needs a test server: use send_request/read_reply over loopback in its tests),
  TCP chat (net + fibers or threads).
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
- lir: `Tir` escapes (lower.gm `escape`) are only an internal-error path in both back ends
  now; could become a lowering error with the `Tir` instruction deleted.
