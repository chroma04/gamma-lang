# Changelog

## Unreleased

- `tools/check-conventions.sh`, run by `tools/test.sh` and CI, checks that every module
  has its `//!` header, its tests, and its entries in `README.md` and this file, that
  native code includes only portable headers, and that every example has tests (CI now
  runs the tests of every example). `ffi` gets the tests it lacked.
- `sdl`: windows that show a framebuffer, keyboard and mouse input, and sound output,
  over SDL 2.
- `examples/gloomreach`: a first-person shooter built on `sdl`.

- First set of libraries: `sqlite`, `tls`, `https`, `xz`, `bzip2`, `yaml`, `pcre`, `posix`,
  `lineedit`, `ffi`, `crypto` (md5, sha1, sha512, blake2b, hmac, kdf, chacha20poly1305),
  `encoding` (base32, base58, varint), `msgpack`, `xml`, `template`, `ini`, `dotenv`,
  `semver`, `strings`, `collections` (lru, slot_map, trie, interner, union_find, bloom) and
  `graph`.
