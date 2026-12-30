# Changelog

## 0.8.0 - 2026-12-29

The first release of these libraries, as part of Gamma. They used to have a repository of their
own; what follows is new for those who used them from there.

Depend on them with
`etc = { git = "https://github.com/chroma04/gamma-lang", subdir = "etc", foreign = true }`. They
have Gamma's version. `foreign = true` is needed since they have C code.

- The libraries: `sqlite`, `tls`, `https`, `xz`, `bzip2`, `yaml`, `pcre`, `posix`, `lineedit`,
  `ffi`, `crypto` (md5, sha1, sha512, blake2b, hmac, kdf, chacha20poly1305), `encoding`
  (base32, base58, varint), `msgpack`, `xml`, `template`, `ini`, `dotenv`, `semver`,
  `strings`, `collections` (lru, slot_map, trie, interner, union_find, bloom), `graph` and
  `sdl`.

### Breaking

- `posix.sleep_ms` and `sdl.sleep` are gone. Write `Clock.sleep(ms(20))` (`std/time`), which
  also sleeps on when a signal arrives; `sleep_ms` returned early.
- `xml`: text cut by comments or CDATA sections is one node, so `text()` gives all of it.

### Added

- `sdl`: windows that show a framebuffer, keyboard and mouse input, and sound output, over
  SDL 2. `examples/gloomreach` is a first-person shooter built on it.
- `tls.flush` sends what `write_all` left queued because the socket would block, and
  `TlsNet.serve_socket` starts TLS on a socket accepted elsewhere.
- `tools/check-conventions.sh`, run by `tools/test.sh` and CI, checks that every module has its
  `//!` header, its tests, and its entries in `README.md` and this file, that native code
  includes only portable headers, and that every example has tests.
- `tools/test-asan.sh` tests `sqlite` and `yaml` in Safe builds with the C libraries built with
  AddressSanitizer, which checks the C code too. CI runs it.

### Fixed

- `xml` follows XML 1.0 where it did not: `\r\n` and `\r` in the text are `\n`, whitespace in an
  attribute is spaces, comments may not contain `--` (and `<!-->` does not end one), and it
  rejects characters that XML forbids, ill-formed UTF-8, `]]>` in text and malformed XML and
  document type declarations. The writer escapes what would not be read back.
- `tls` loses no bytes when a socket would block. `write_all` either takes all of the bytes or,
  failing with `WouldBlock`, none of them.
- `https.serve` returns when accepting a connection fails, as `std/http`'s `serve` does. It
  tried again at once, forever.
- `yaml`: `inf`, `nan` and `infinity` without a dot are strings, not floats.
- `varint.get_i64` reports `Overflow` for a tenth byte with bits beyond the 64th.
- `trie.has_prefix` is false for a prefix whose keys were all removed.
- `lineedit`: Ctrl-T swaps characters. It swapped bytes, which broke those outside ASCII.
- Every library releases what it allocated when memory runs out. `lru`, `interner` and
  `slot_map` stay as they were when an insertion runs out of memory (`lru` had evicted an entry
  first, the others counted an entry they had not stored).
