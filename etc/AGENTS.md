# etc: contributor rules

`etc/` is one Gamma package, `etc`, holding general-purpose libraries that are not part
of Gamma's standard library. Each library is a module directory imported as `etc/<name>`.
It lives in the Gamma repository and is released with it (`etc/gamma.toml` has Gamma's
version). Before writing Gamma, read the language primer: `gamma primer` (or
`docs/primer.md`). Gamma uses its 0.7.0 syntax. These rules add to the repository's
`AGENTS.md`; paths and commands below are relative to `etc/`.

## Commands
- **Test everything:** `tools/test.sh` (module tests plus doc examples).
- **Test some modules:** `tools/test.sh sqlite tls`.
- **Format:** `gamma fmt <dirs>`; CI (the `etc` job of `.github/workflows/ci.yml`) runs
  `gamma fmt --check $(tools/modules.sh) examples`.
- **Lint:** `gamma lint <module>` (reports for the whole package).
- **Conventions:** `tools/check-conventions.sh` checks the layout rules below (headers,
  tests, README and CHANGELOG entries, portable native code, examples); `tools/test.sh`
  and CI run it.

## Conventions
- One directory per library, `<name>/<name>.gm`, tests in `<name>/<name>_test.gm`.
  Related small libraries live under a gathering module (`crypto/sha1`, `collections/lru`)
  whose own `.gm` documents the family and whose test file covers them all.
- Every module starts with a `//!` header: what it does, which C library it needs (if any),
  and a short example. Examples in ```` ```gamma test ```` blocks run as tests; plain
  ```` ```gamma ```` blocks are type-checked.
- A C library is declared with a `foreign "lib" { ... }` block in the module that uses it, so
  programs link only what they import. `native/etc_posix.c` is compiled for every user: keep
  it to portable libc.
- Wrap C APIs safely: own every C allocation in a Gamma value with a `deinit`, return
  `Result` with a module `Error`, and never hand raw pointers to callers.
- Tests must be self-contained: no network access, no files outside temporary directories.
- Add the library to the tables in `README.md` and to `CHANGELOG.md`.
- Programs that show the libraries off live in `examples/<name>/`, each its own package
  depending on `etc = { path = "../..", foreign = true }`, with tests CI runs.
