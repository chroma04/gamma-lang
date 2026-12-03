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
- term: `Painter{enabled}`; `color_enabled()` = FORCE_COLOR/CLICOLOR_FORCE > NO_COLOR >
  TERM. Cannot detect a pipe: needs a core op (roadmap/next.md §4).
