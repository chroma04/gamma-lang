# etc

Batteries for [Gamma](../README.md) programs that the standard
library leaves out: databases, TLS and HTTPS, compression, regular expressions, data formats,
cryptography, terminal handling, and general-purpose data structures and algorithms. Some
libraries are pure Gamma; others are thin, safe layers over well-known C libraries.

Every library is a module of one package, `etc`, so a program imports only what it uses
(`import "etc/sqlite"`), and a C library is linked only when a module that needs it is
imported. The package lives in the `etc/` directory of the Gamma repository and is released
with Gamma: its version is Gamma's.

## Using it

Add the package to your `gamma.toml`:

```toml
[dependencies]
etc = { git = "https://github.com/chroma04/gamma-lang", subdir = "etc", version = "0.7", foreign = true }
```

`version` picks the newest Gamma release that matches (here 0.7.x); leave it out to follow
the development branch. Only the `etc/` directory is checksummed into your `gamma.lock`, so
the size of the rest of the repository does not slow down your builds.

`foreign = true` lets the package use C code, which it needs on every build: `etc/posix`
wraps libc in a C file of its own. (Gamma 0.7.0 does not know the key; leave it out there.)

and import the modules you need:

```gamma
import "etc/sqlite"
import "etc/https"
```

Each module's reference is in its doc comments: `gamma doc --brief sqlite` in the `etc/` directory of a checkout (or read the
`//!` header at the top of the module's `.gm` file).

## Libraries

### Over C libraries

| Module | What it does | Needs |
|---|---|---|
| `etc/sqlite` | SQLite databases: statements, typed binding and columns, row iteration, transactions | libsqlite3 |
| `etc/tls` | TLS client and server connections over the `Net` effect; `TlsNet` handler makes any `Net` code speak TLS | OpenSSL (libssl, libcrypto) |
| `etc/https` | HTTPS `get`/`post`/`request` and `serve`, built on `std/http` and `etc/tls` | OpenSSL |
| `etc/xz` | xz/LZMA compression and decompression | liblzma |
| `etc/bzip2` | bzip2 compression and decompression | libbz2 |
| `etc/yaml` | YAML parsing into a node tree, with anchors and aliases | libyaml |
| `etc/pcre` | Perl-compatible regular expressions: find, groups, named groups, replace, split | libpcre2-8 |
| `etc/posix` | Terminal size, raw mode, echo, signals, process ids, `uname` | libc |
| `etc/lineedit` | Interactive line editor with history and tab completion | libc |
| `etc/sdl` | Windows showing a framebuffer, keyboard and mouse input, sound output | libSDL2 |
| `etc/ffi` | Helpers for writing C bindings: owned C strings, views over C strings | — |

### Pure Gamma

| Module | What it does |
|---|---|
| `etc/crypto` | MD5, SHA-1, SHA-512/384, BLAKE2b, HMAC, PBKDF2, HKDF, ChaCha20-Poly1305 (as `etc/crypto/<name>`) |
| `etc/encoding` | Base32, Base58, LEB128 varints (as `etc/encoding/<name>`) |
| `etc/msgpack` | MessagePack writer and parser |
| `etc/xml` | XML parser into an element tree, plus a streaming writer |
| `etc/template` | Mustache templates over `std/json` values |
| `etc/ini` | INI files: sections, typed getters, writing |
| `etc/dotenv` | `.env` files, and an `Env` handler that serves their variables |
| `etc/semver` | Semantic versions and version requirements (`^1.2`, `>=1.0, <2`) |
| `etc/strings` | Case conversion, display width, wrapping, padding, edit distance, fuzzy matching, human-readable numbers |
| `etc/collections` | LRU cache, slot map, trie, string interner, union-find, Bloom filter (as `etc/collections/<name>`) |
| `etc/graph` | Directed graphs: BFS/DFS, Dijkstra, topological order, strongly connected components, minimum spanning tree |

### System packages

Install the development packages for the C libraries you use. On Debian or Ubuntu:

```sh
sudo apt install libsqlite3-dev libssl-dev libyaml-dev libpcre2-dev liblzma-dev libbz2-dev libsdl2-dev
```

On macOS with Homebrew: `brew install sqlite openssl@3 libyaml pcre2 xz bzip2 sdl2`.

## Examples

[`examples/gloomreach`](examples/gloomreach) is a first-person shooter in the
early-nineties style, built on `etc/sdl`: rooms of many heights, doors, open sky,
creatures that hunt you, three levels, and every texture, sprite and sound made by code.

![Gloomreach](examples/gloomreach/screenshot.png)

## Developing

`tools/test.sh [MODULE...]` (from `etc/`) runs each module's tests and checks every example
in the doc comments. CI runs it, the examples' tests and the conventions check on every
change to the repository, so a change to the compiler or the standard library that breaks a
library here is caught in the same pull request.
`tools/test-asan.sh` tests `sqlite` and `yaml` with C libraries built with AddressSanitizer. See [AGENTS.md](AGENTS.md) for conventions.

## License

See [LICENSE](LICENSE).
