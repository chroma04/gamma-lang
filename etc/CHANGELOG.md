# Changelog

## Unreleased

- The libraries moved into the Gamma repository, as its `etc/` directory, and are released
  with Gamma: depend on them with
  `etc = { git = "https://github.com/chroma04/gamma-lang", subdir = "etc", foreign = true }`. The
  package's version is now Gamma's.
- A program that uses the package needs `foreign = true` in its entry, since it has C code.
- `xml`, `yaml` and `msgpack` release what they allocated when parsing or writing runs out of
  memory.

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
