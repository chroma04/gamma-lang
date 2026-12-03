# 080 Standard library admission by domain (s90, user-requested; spec §22 rewritten)

User: relax std admission so newcomers get "goodies" across many domains, but keep it
finite. Decided design (all in gamma-spec.md §22):
- **Closed list of 9 domains** (§22.2 table): Text, Data formats, Numbers, Collections &
  memory, System, Command-line tools, Network & web, Concurrency, Images. Each has scope +
  areas, 3–4 **starter programs**, and a **ceiling**. Changing the list/starters/ceilings is
  a spec change. ≤ 10 areas (top-level `std/<area>`) per domain.
- **Two routes** (§22.4): foundation (old 4 reasons, any time) and **starter** (needed by a
  starter program of an *incomplete* domain, within its ceiling; without it the reference
  impl would need > a page of its own or a "hard to get right" piece). Requirements kept;
  "settled design" relaxed to: external standard, else dominant convention, one named
  dialect; policy (e.g. when to color) belongs to the caller, module may offer one default.
- **Completeness** (§22.3): each starter program gets a reference implementation in
  `examples/` (tested). Domain complete = all rows done → starter route closes for it.
  A starter-route module no reference uses (and no foundation reason) gets deprecated.
  The tracking table is `examples/README.md` "Starter programs" (keep it true).
- Now in scope (were excluded): HTTP/1.1 (no TLS), DEFLATE/zlib/gzip, CSV (RFC 4180),
  TOML 1.0, PNG + Netpbm, terminal styles. Still out (§22.6): TLS/crypto, databases,
  GUIs, audio/video, other protocols/formats, frameworks.
- Why this shape: a per-request judgment erodes; a finite, checkable list (domains ×
  starter programs × reference examples) gives an end state. Rejected: a numeric cap on
  total surface (arbitrary, gamed by bigger modules); per-module voting (creep).

## Batch 1 (s90): csv, stats, url, http, term + examples csv_to_json, colstats, todo_api
- csv: `Reader.next` fields valid until next call (reused buffers); `header()` keeps a copy
  until deinit (found by writing csv_to_json: kept slices got overwritten). Blank lines
  skipped; one empty field written as `""`.
- stats: f64 only (like std/math). Welford + Chan merge; Neumaier sum; quantile = R type 7
  on *sorted* input (no `@debug_assert` intrinsic in the checker yet, so unchecked);
  normal_quantile = Acklam + one Halley step on erfc (full precision); CI = normal approx.
- url: RFC 3986, not WHATWG; components stay encoded; `resolve` needs Alloc (temp list).
  All RFC 5.4 normal+abnormal examples pass (tests/conformance/run/std_url.gm).
- http: one request per connection, `Connection: close` both ways, sequential `serve`;
  handler `fn(req: Request, res: ^Response) -> AllocError!()` (error → 500).
  `add_header` traps on CR/LF or server-owned fields (header injection). No `Date` header
  (needs Clock; could add). Client: `get`/`request`; `send_request` + `read_reply` for
  own connections — that split is what makes single-thread loopback tests possible
  (tests/conformance/test/std_http.gm; examples/todo_api.gm tests). Checked with curl.
- term: `Painter{enabled}`; per-stream `painter()`/`error_painter()` over `Out/Err.terminal()`
  (decisions/081).

## Batch 2 (s91): compress (+ hash/adler32), example logscan
- compress: one module, List-appending pairs deflate/inflate, zlib_*, gzip_*; `limit`
  param (NO_LIMIT default) → `TooLarge`; errors carry byte offsets. In memory only (no
  streaming; documented). Inflate: 10-bit fast table + puff-style slow walk; incomplete
  codes allowed only as puff/zlib do (count[0]+count[1] == n). Deflate: hash chains
  (15-bit multiplicative hash, head/prev of usize = pos+1), zlib's effort table, lazy
  from level 4, 16384 symbols/block, cheapest of stored/fixed/dynamic per block, miniz's
  length limiting. Sizes ≈ gzip's at every level (3.4 MB text: L6 864,008 vs 863,992);
  ~0.3 s/3.4 MB at L6 in a Debug build, inflate 85 ms. Fuzzed 40k corrupt inputs: no traps.
  Bug found while testing: fixed-Huffman codes must be computed over all 288 lengths.

## Batch 3 (s91): image + fractal, plot, imgconvert (domain 9 complete)
- One module in four files (image.gm buffer/draw/convert/format_of/write/read, png.gm,
  netpbm.gm). `Image{width,height,pixels: []Color, alloc}`; `new` → `Error!Image`
  (TooLarge on w*h overflow). Drawing takes i64 coords, clips, source-over blends when
  a < 255; `set` traps outside. `scale` = exact area averaging (alpha-weighted) in integer
  units; `grayscale`/`luma` = BT.601. PNG write: RGB if all opaque else RGBA, per-row
  min-sum-abs filter, IDAT ≤ 1 MiB. PNG read: all types/depths, PLTE, tRNS, Adam7;
  16-bit → high byte; ancillary chunks skipped, unknown critical → Unsupported.
- Decoders allocate pixels only after the data proves the size (PNG: inflate with
  limit = exact expected size first; Netpbm: byte count check). Found by fuzzing: a
  mutated header made `new` touch GBs (OOM-kill). Fuzz recipe: mutate + recompute chunk
  CRCs (scratch fuzz.gm), run under `ulimit -v 4000000`.
- Verified against PIL/ImageMagick both ways (all color types, 1/2/4/8/16-bit, Adam7,
  tRNS; hand-written 16-bit files), PNGs viewed.
- Examples write by extension; `-` = plain PPM on stdout so .run goldens are text.
  plot.gm has no run golden (≥ 42×42 plain PPM ≈ 20 KB): unit tests + an error case.

## Batch 4 (s91): regex + example search
- One file. Parser → Node AST → Inst program (Char, Class ranges, Any(nl), Split, Jmp,
  Save, Assert, Match) → Pike VM: two sparse-set queues with per-thread capture slots, an
  explicit Step stack (no recursion), all allocated in `compile`, so matching is
  allocation-free and takes `^Regex`. Leftmost-first (Perl priority); `first: ?u8`
  skips to a required first byte. Limits: 50,000 insts (`TooBig`), repeat ≤ 1000.
- Flags i/m/s, ASCII folding and classes (as RE2's \w); no \p{..}; lookaround and
  backrefs rejected with a Syntax error. `matches` follows RE2's empty-match rule.
- Differential vs Python `re` (ASCII), 3000 random cases × several seeds: only 2–8
  mismatches, all empty-iteration repetitions (`(a|)+`): RE2 never takes an empty
  iteration, Python does once. Documented in the module doc. Scratch: re/diff.py, drv.gm.
- Debug build: pathological patterns on 30,000 'a's 10–130 ms; ~6 MB/s general,
  ~60 MB/s with a literal first byte. A DFA/literal prefilter is possible later if needed.

## Batch 5 (s91): toml + example tidy
- Parse into arena-owned build nodes (`Table{id, kind, entries: List(Slot)}`, `Array{items,
  of_tables}`), then `freeze` into public `Value` slices. One `HashMap((u32, string), u32)`
  indexes keys per table id (no O(n²) on huge tables). Table `Kind`: Implicit (header
  parent; a header may define it once), Header, Dotted (dotted keys may extend; headers
  may add sub-tables, as TOML's fruit example), Inline (sealed recursively at `}`).
- Datetime = `{date: ?time.Date, clock: ?Time, offset: ?i16}` (field `clock`, not `time`,
  to avoid the module name). Leap second rejected like std/time; >9 fraction digits
  truncated; multi-line CRLF → LF. `utc(d)` for offset date-times.
- Accessors: `get`/`entry` take a dotted path in TOML key syntax (quoted keys without
  escapes; malformed path traps) + `get_int`… → `?T` — the answer to "no `?.`" (pain-points).
  `as_float` accepts integers within ±2^53.
- Writer: plain entries, then `[a.b]` sub-tables and `[[a]]` for non-empty all-table arrays;
  floats get `.0` when `{}` prints neither `.` nor `e`; nan/inf/-inf.
- Verified: toml-test (git clone toml-lang/toml-test; files-toml-1.0.0): 208 valid + 509
  invalid, 0 failures, also through write+reparse. Mutation fuzz vs Python tomllib (3.13):
  12k cases, 0 accept/reject mismatches, values equal on 426 accepted. Scratch driver:
  scratchpad tt/{drv.gm,run.py,fuzz.py,fuzzv.py}. ~5 MB/s parse+JSON emit (Debug);
  nesting bombs → TooDeep in ms.

## Batch 6 (s91): big + example factorial
- In-place API (Go's big style, but `z.op(b)` means z op= b): `Int{negative, limbs:
  List(u32), alloc}`, operands by value (`b: Int` shares the buffer; alias cases handled:
  add/sub detect `b.ptr is z.limbs.items.ptr`; mul/div build a new list then `replace`).
  Every op returns AllocError!() and leaves z unchanged on failure. Lists carry their own
  allocator, so swapping limbs between Ints (gcd, sqrt) is safe.
- No generic `from(T)`: the type is named `Int`, which would collide with the `Int(T)`
  constraint, so from_i64/u64/i128/u128 + to_* returning `?T`. `to_f64` correctly rounded
  (top 64 bits + sticky, then math.ldexp).
- Karatsuba at ≥ 40 limbs (measured Fast: 20k bits 147 vs 306 µs, 200k 3.4 vs 30 ms, 1M
  43 vs 686 ms; thresholds 24–64 equal, 96 worse). Division Knuth D (from compiler/bigint).
- Verified: differential vs Python ints, 17k random ops (sizes 0–6000 bits, edge widths
  31/32/33/63/64/127/128, all ops incl. alias, bases 2–36) and 16 Karatsuba stress cases
  up to 300k bits: 0 mismatches. Scratch: scratchpad bg/{drv.gm,diff.py,bench.gm}.

## Batch 7 (s91): glob + example sizes
- No pattern errors: unclosed `[`/`{` and a trailing `\` are literal (as fnmatch/shells).
  Component matcher: greedy single-backtrack star (O(p·s), no exponential blowup); braces
  by splitting s into prefix/alt/rest (no string building). `**` only as a whole
  component; `a**b` is `*`. Hidden rule as shells: needs a literal leading `.`; `**`
  skips hidden dirs; `hidden: true` turns it off. Empty path never matches.
- `glob` walks only what the pattern reaches: literal components via lstat, wildcard
  components by listing; each directory's names collected and sorted (deterministic
  output); `**` = the dir's own matches, then sorted subdirs; `**` doesn't follow
  symlinked dirs (no cycles), other components do (stat). NotFound → nothing; other
  errors yielded, search goes on; alloc failure → `.NoSpace`, stops. Recursion passes an
  effectful closure `body: fn(name, kind) needs Yield(..) + Fs + Alloc` to `for_each`.
- Verified: component matcher vs Python fnmatch.fnmatchcase, 24k random cases, 0 diff;
  glob vs `find` on the repo (lib/**/*.gm, compiler/*/*.gm, **/*.md): identical.

## Batch 8 (s91): examples montecarlo, routes, scheduler, readings
- Starter rows Numbers/Monte Carlo and the three Collections rows done with std only.
  Each prints from a checked-in data file (examples/data/{roads,jobs}.txt, readings.csv)
  so goldens are stable; montecarlo's golden uses `--seed 7 --points 100000`.
- Adding data/readings.csv changed sizes.run's `data/*.csv` golden (re-blessed): new
  files in examples/data/ can break other goldens; run the whole examples/ suite.

## Batch 9 (s91): examples checks, tally, csvtool, loan (+ cli.Command)
- checks (process.output_within): goldens need real `sh`/`sleep`, so the examples harness
  gained `os: unix` in .run files (skips elsewhere, like conformance `//! os:`).
- tally: own `Log` handler (wall time to ms + elapsed since start); its test runs on the
  test runner's fake clock (stands still unless `Clock.sleep`), Err captured by
  io.ListOut. Golden covers only stdout (data/tally-tree, a fixed tree).
- loan: echoes answers when `In.terminal()` is null, so piped transcripts read naturally;
  `ask(T, …, parse: fn(string) -> string!T)` with the explanation as the error.
- Renamed examples/data/tidy-notes.md → tidy-readme.md (repo hygiene word rule).

## Batch 10 (s91): examples whereis, chat — every starter row done
- whereis: real plain-HTTP JSON service (ip-api.com, `--api URL` to override); main uses
  `http.get`; tests split send_request / handle_connection (canned handler capturing a
  struct) / read_reply on the in-memory network, then the same `report` as main. .run
  cases are tests + usage errors only (no live network in CI).
- chat: thread per client (`thread.defaults` body may call Sys ops like `lock`), Room
  guarded by a Mutex, sends under the lock (documented trade-off). Checked end to end with
  real sockets (python clients, 3 users). .run: tests + bad port.
