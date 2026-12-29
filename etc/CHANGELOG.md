# Changelog

## Unreleased

- The libraries moved into the Gamma repository, as its `etc/` directory, and are released
  with Gamma: depend on them with
  `etc = { git = "https://github.com/chroma04/gamma-lang", subdir = "etc", foreign = true }`. The
  package's version is now Gamma's.
- A program that uses the package needs `foreign = true` in its entry, since it has C code.
- **Breaking:** `posix.sleep_ms` and `sdl.sleep` are gone. Write `Clock.sleep(ms(20))`
  (`std/time`), which also sleeps on when a signal arrives; `sleep_ms` returned early.
- `xml` follows XML 1.0 where it did not: `\r\n` and `\r` in the text are `\n`, whitespace
  in an attribute is spaces, comments may not contain `--` (and `<!-->` does not end one),
  and it rejects characters that XML forbids, ill-formed UTF-8, `]]>` in text and malformed
  XML and document type declarations. **Breaking:** text cut by comments or CDATA sections is
  one node, so `text()` gives all of it. The writer escapes what would not be read back.
- Every library releases what it allocated when memory runs out: `xml`, `yaml` and
  `msgpack` when parsing or writing, and now also `ffi`, `dotenv`, `ini`, `template`,
  `graph`, `lineedit`, `tls` (ALPN and failed connections) and `collections`. `lru`,
  `interner` and `slot_map` stay as they were when an insertion runs out of memory (`lru`
  had evicted an entry first, the others counted an entry they had not stored).

- `tools/check-conventions.sh`, run by `tools/test.sh` and CI, checks that every module
  has its `//!` header, its tests, and its entries in `README.md` and this file, that
  native code includes only portable headers, and that every example has tests (CI now
  runs the tests of every example). `ffi` gets the tests it lacked.
- `tools/test-asan.sh` tests `sqlite` and `yaml` in Safe builds with the C libraries built
  with AddressSanitizer, which checks the C code too. CI runs it.
- `sdl`: windows that show a framebuffer, keyboard and mouse input, and sound output,
  over SDL 2.
- `examples/gloomreach`: a first-person shooter built on `sdl`.

- First set of libraries: `sqlite`, `tls`, `https`, `xz`, `bzip2`, `yaml`, `pcre`, `posix`,
  `lineedit`, `ffi`, `crypto` (md5, sha1, sha512, blake2b, hmac, kdf, chacha20poly1305),
  `encoding` (base32, base58, varint), `msgpack`, `xml`, `template`, `ini`, `dotenv`,
  `semver`, `strings`, `collections` (lru, slot_map, trie, interner, union_find, bloom) and
  `graph`.
