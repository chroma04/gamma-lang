# 083 Dogfooding `#simd` and `[E]T` (s96, 2026-12-04): DONE
User: "utilize SIMD and enum-indexed arrays somewhere natural, to dogfood and justify
them; no shoehorning". Answers 082's drop candidates: both stay, both now have real uses.
Timings: best of 5-7 runs, scratch programs (not checked in); x86_64 gcc 13.

## `#simd` uses (kept)
- lib/std/str `find` (so contains/count/split/replace…): `B16` loads at `i` and
  `i + needle.len - 1`, `lanes_eq` against the needle's first/last byte filled, `&`,
  `.any()`, then `matches_at` per set lane; scalar tail. 9 MB haystack ×20: Fast
  120→41 ms, Debug 206→29 ms (after the cgen fix below; 178→112 before it).
  Test: conformance/run/std_str_find_long.gm (every start/end around chunk edges).
- lib/std/json `read_string` + `write_quoted`: skip 16 bytes while all are verbatim
  (`lanes_ge(SPACE) & lanes_ne(QUOTE) & lanes_ne(BACKSLASH)`, reader also
  `lanes_lt(NON_ASCII)`: non-ASCII needs the UTF-8 check). Spec lines as strings
  (370 KB): Fast parse 0.8→0.39 ms, write 1.1→0.9 (utf8_valid dominates); Debug parse
  2.4→1.7, write 2.1→1.85. Two things were needed:
  1. after a failed chunk go scalar for 16 bytes (`scalar_end`), else every byte before
     a quote retries a failing vector test (was 4-10× slower in Debug);
  2. masks inline, not in helper fns: a Debug call = frame + backtrace + 0xDD poison
     memset; helpers made Debug parse 3.1 ms vs 1.7 inline.
  Test: conformance/test/std_json.gm "long strings, with a special byte anywhere".
- Dropped: std/compress `longest` (deflate match length) 16-byte `is` before the scalar
  loop: no gain on prose (spec.md) or generated C (seed file); level 9 slightly slower.
  Most candidates mismatch within a few bytes. Don't retry without a mismatch-position op.
- Not tried: image `scale` RGBA accumulator is `#vec` territory (colors), not `#simd`.

## cgen fixes found by it (compiler/cgen)
- `V(fill: x)` was a per-lane `GM_ST` loop; in Debug (-Og + Ubuntu `_FORTIFY_SOURCE`)
  each GM_ST through a computed address is a `__memcpy_chk` libc call (46% of Ir in the
  JSON test). Now lirc.gm `.Fill` on `.Simd` → vector.gm `vec_fill` = `(vt){0} + x`.
  Plain arrays `[N]T(fill: x)` still use the loop (same libc-call cost in Debug; not
  measured as hot anywhere yet).
- `all/any/count` were a byte-sum loop; now vector.gm `vec_mask_test` reads ≤8 words
  (GM_LD of uintW_t), `&`/`|` against 0x0101… or `__builtin_popcountll` sum.
  Endian-neutral. Test: conformance/run/vector_masks.gm (2..64 lanes, every lane).
- Interp runs vectors lane by lane: str.find under --backend=interp is ~2.5× slower
  than the scalar loop was. Accepted (interp is not the perf path).

## `[E]T` uses (kept)
- syntax/lexer.gm: `open_counts: [Shape]usize` (Shape = Paren/Bracket/Brace, MatchBrace
  maps to Brace) replaced `[3]usize` + `slot`/`closer_slot` returning 0/1/2;
  `OPENER`/`CLOSER :: [Shape]Punct` tables replace two matches.
- interp/interp.gm `Filter`: `hiding: [HostStream]bool`, `pending: [HostStream]List(u8)`
  replaced `[2]` indexed by `if fd is 2 {1} else {0}`; `host_write(m, to: HostStream, …)`.
- doc/collect.gm: `NAMES :: [Kind](section, noun)` replaced two parallel matches;
  `KINDS` array replaced by `@variants(Kind)`.
- Looked at and left: tests/harness outcome tallies (failed keeps names), name matches
  in token.gm/tir.gm (a match is as good for a plain name function).
