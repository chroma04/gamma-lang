# Compiler architecture

This document describes how `gamma`, the Gamma compiler, is organized. It is written in
Gamma (`compiler/`, package `gammac`; the executable is `gamma`) and builds itself from a
checked-in C seed ([`self-hosting.md`](self-hosting.md)). The document covers the stages a
program passes through, where each stage lives, and the invariants that connect them.

## Pipeline

```
source text
  │  syntax/                 tokens (spec §2)
  ▼
tokens
  │  parse/                  abstract syntax tree (spec Appendix A; ast/)
  ▼
AST
  │  load/                   modules, packages and their top-level names
  │  sema/                   declarations: types, signatures, constants
  │  check/                  function bodies: names, types, effects, literal inference,
  │                          exhaustiveness
  ▼
TIR                          typed intermediate representation (tir/)
  ├─▶ eval/                  compile-time evaluation (spec §17)
  ▼
LIR                          lowered function bodies, which the back ends translate (lir/)
  ├─▶ interp/                interpreter: --backend=interp (run, test, bench), gamma repl
  ├─▶ native/                x86-64 and AArch64 machine code (Debug builds, --backend=native) → linker → executable
  └─▶ cgen/                  C code generation → system C compiler → executable
```

`main.gm` parses the command line and dispatches; `driver/` holds what the commands share
beyond the stages (the options, the C toolchain and the target, the cache of compiled
runtimes, the library paths, native builds).

### Why an interpreter *and* a code generator

Gamma requires compile-time evaluation of ordinary functions (spec §17): array lengths,
top-level constants and arguments for compile-time parameters are computed by running Gamma
code inside the compiler, with every checked operation checked and undefined behavior
detected. That needs an evaluator that does not depend on a C compiler. It works on the
same typed IR as the code generator (`eval/` for compile-time values, `interp/` for whole
programs), which gives programs a development loop with no C compiler and a reference
semantics that the native back end is tested against: every `run` conformance test runs on
both and the results must agree.

### Why C as the default native target

Generating C keeps the implementation portable and lets the system C compiler do register
allocation and optimization. The features that C cannot express directly are provided by a
small runtime library (`runtime/gm_rt.c`, `runtime/gm_rt.h`): stack switching for fibers
(spec §14), value formatting, and trap reporting. The effect system compiles to *evidence
passing* and *exit flags* (spec Appendix D), which are plain C. C is also what makes the
bootstrap seed possible: the compiler's own generated C, compiled by any C compiler, is the
compiler.

Emitting LLVM IR directly was measured against this and not adopted. With Clang, the C
already becomes the IR a direct emitter would write: checked arithmetic becomes
`llvm.*.with.overflow` and a branch to a cold trap, loops over `0..a.len` lose their bounds
checks, values held as byte structs are split into registers, and Fast builds vectorize.
Checked loops do not vectorize, since traps are precise (§18.5): LLVM has no way back to the start
of a round once a lane has overflowed. (The native back end makes one, `vectorize.gm` below, but
from its own form of the program.) What direct IR would save is Clang's front end: about a third of the time
of compiling the compiler's largest units at `-O2` at most, and 18–45% at `-O0`. For most of
the facts the back end knows and could pass to the optimizer (pointers are never null, a
result destination does not overlap what the callee reads, pure functions), GNU C has
attributes too. One fact IR could carry and C cannot, `dereferenceable`, would be unsound,
since a `^T` may dangle as long as it is not accessed (§18.4). Optimizing all of a program
as one module, as a direct emitter would, gave 8% fewer instructions on the compiler (measured
with ThinLTO over its C units). Against these gains stands a second native code generator,
since the C back end stays for the seed, gcc, MinGW and the other targets.

A prototype of such an emitter, kept unmerged on the `llvm` branch for reference, confirmed
this: lowering LIR to LLVM IR and optimizing the program with the runtime as one module
made the Benchmarks Game programs about 2% faster than Clang on the generated C, but only
after IR annotations that the language's rules do not support (`!invariant.load` on handler
fields that change, which miscompiled effect handlers once optimized). Its one large gain
did not need LLVM: a vector mask read as bits with one byte movemask (`first()` on a
32-lane comparison, the core of byte search) was three times faster than the C back end
reading the mask's bytes as words, and the C back end now does the same
(`cgen/vector.gm`).

What a back end of Gamma's own gains is build time, which the C compiler takes nearly all of,
and that is what the native back end is for ([below](#the-native-back-end)): it makes
machine code from the same LIR and builds most programs in a fraction of a second, so Debug
builds for x86-64 use it where they can. Its code is on average no faster than Clang's, so C stays the default for the other
modes.

### Demand-driven semantic analysis

Type checking and compile-time evaluation depend on each other: checking `buf: [BLOCK * 2]u8`
needs the value of `BLOCK`, which may be computed by a function that must itself be checked
first. Semantic analysis is therefore demand-driven: each top-level declaration is resolved
when it is first needed (`resolve_decl` in `compiler/sema/sema.gm`), and a declaration that
is requested while it is being resolved is a dependency cycle, reported with every
declaration in it (spec §3.4). Function bodies are checked after the declarations, and the
bodies that compile-time evaluation reaches are checked on demand first.

## Source layout

Every directory of `compiler/` is a module (spec §3.1); `compiler/gamma.toml` is the
package manifest and `compiler/main.gm` the root module.

| Path | Contents |
| --- | --- |
| `compiler/main.gm` | the `gamma` command line: options and dispatch |
| `compiler/source/` | source files, byte spans, line and column lookup |
| `compiler/diag/` | diagnostics, their fixes, and their `human`, `short` and `json` renderings |
| `compiler/syntax/` | tokens, the lexer, the exact values of literals, the token dump of `gamma lex` |
| `compiler/ast/` | the syntax tree and its stable text dump (`gamma parse --dump`) |
| `compiler/parse/` | the parser: `parser.gm` (state, separators, recovery and helpers), `expr.gm` (expressions, `or`/`and`, jumps, type functions), `stmt.gm` (sequences, elements, blocks, `when`, loops, `if`, `while`, `match`), `items.gm` (declarations), `types.gm`, `pattern.gm`, `lits.gm` (`struct`, `enum`, `union`, `effect`, `handler` and `foreign` literals) |
| `compiler/bigint/`, `compiler/ratio/` | arbitrary-precision integers and exact rationals, for the values of literals and of integer and float constants; `bigint` gives `std/big`'s arithmetic a value interface (each result a new value in the current allocator's memory) |
| `compiler/types/` | semantic types (hash-consed `Ty`), their display in messages, vector types |
| `compiler/load/` | loading the root module and every module its imports name; packages from `gamma.toml` (`manifest.gm`, `toml.gm`, `semver.gm`); top-level `when` (`when.gm`); the core library (`core.gm`); the compilation target (`target.gm`); library and runtime roots (`roots.gm`); the path of the running executable (`exe.gm`); file paths (`paths.gm`); which packages may run C code (`native.gm`) |
| `compiler/sema/` | semantic analysis of declarations: names and scopes, structs and unions, type expressions, function signatures and effect sets, constraints, untyped constants, constants, layouts and frame costs, `foreign` blocks, `#soa` types, the backend program view (`program.gm`); the `gamma decls` dump |
| `compiler/check/` | checking function bodies and lowering them to TIR: expressions, calls, methods, patterns, `match`, exhaustiveness, literal inference, effects, handlers, iterators, generics, escape and dangling-pointer checks, continuations, `@stack_size`, format templates, vectors; the `gamma tir` dump |
| `compiler/tir/` | the typed intermediate representation, compile-time values, deep copies for generic instances |
| `compiler/eval/` | compile-time evaluation (spec §17) over TIR |
| `compiler/lir/` | LIR, function bodies lowered from TIR for the back ends (the interpreter compiles from it in `interp/vm_lir*.gm`): its instructions (`lir.gm`), the lowering (`lower.gm`, `lower_ctrl.gm`, `lower_pat.gm`), the removal of proven bounds and slicing checks (`checks.gm`), loops with a second version without checks (`versions.gm`), which functions are specialized for a handler (`spec.gm`), what the back ends share for Safe builds (`safe.gm`: which locals are objects, where they begin and end, which loops poll, which code frees nothing), the verifier (`verify.gm`), the `gamma lir` dump (`dump.gm`) and the census of checks that `--notes` reports (`notes.gm`) |
| `compiler/interp/` | the interpreter |
| `compiler/cgen/` | the C back end |
| `compiler/native/` | the native back end: x86-64 and AArch64 machine code for Linux, macOS and Windows, and WebAssembly for WASI |
| `compiler/driver/` | the C toolchain and target selection, native builds (`native.gm`, `link.gm`; `machine.gm` for the native back end), the cache of runtimes, packages and programs (`rtcache.gm`, `pkg_cache.gm`, `run_cache.gm`), the interpreter entry, the options and the table of command-line options (`flags.gm`), from which the usage text is generated, and the `--notes` report (`notes.gm`) |
| `compiler/pkg/` | the package manager: git and archive dependencies, resolution (`resolve.gm`, `select.gm`, `checkout.gm`), `gamma.lock`, build settings, the cache, `gamma new` |
| `compiler/testing/` | `gamma test` and `gamma bench`: running, reporting, coverage |
| `compiler/fmt/` | the source formatter behind `gamma fmt` |
| `compiler/doc/` | the API documentation generator behind `gamma doc` |
| `compiler/manual/` | `gamma primer` and `gamma spec`: the primer, and the specification's sections by number and its contents (`manual.gm`); the search, by words with synonyms and ranking or by exact phrase (`search.gm`) |
| `compiler/lint/` | the lint rules (`lint.gm`, `syntax.gm`, `naming.gm`, `if_rules.gm`, `style.gm`, `checked.gm`, `copy.gm`), their levels, and the `gamma lint` command line (`command.gm`) with its `--fix` rounds |
| `compiler/fix/` | choosing and applying the fixes that diagnostics carry (`gamma fix`) |
| `compiler/repl/` | the REPL behind `gamma repl` |
| `compiler/ide/` | the editor index: references, hover text, scopes and outlines of one module |
| `compiler/lsp/` | the language server behind `gamma lsp` |

Outside `compiler/`:

| Path | Contents |
| --- | --- |
| `runtime/` | the C runtime of compiled programs (`gm_rt.h` and `gm_rt.c`, amalgamating `rt_*.c`), with the gdb and lldb scripts of `-g` builds and its own C tests (`rt_test.c`) |
| `lib/core/` | the core library: the prelude, `List`, hash maps and slices, written in Gamma |
| `lib/std/` | the rest of the standard library (see [`std.md`](std.md); its reference, [`std/`](std/index.md), is generated by `gamma doc`) |
| `bootstrap/` | the C seed and the scripts that build and verify `gamma` with only a C compiler (see [`self-hosting.md`](self-hosting.md)) |
| `tests/harness/` | the test harness, written in Gamma, one module per suite (see [`contributing.md`](contributing.md)) |
| `tests/conformance/`, `tests/examples/` | the conformance tests, grouped by area, and the cases that run `examples/` |
| `fuzz/` | the libFuzzer targets of the compiler |
| `bench/` | the benchmarks that `gamma bench` runs and CI compares on pull requests (see [`bench/README.md`](../bench/README.md)) |
| `tools/` | `test.sh`, the differential tester (`difftest/`), the release packaging, smoke-test and install scripts, the seed refresh, CI helpers (`bench-compare.sh`, `version.sh`, the ARM64 Windows compiler wrapper), and generators for checked-in files (the Unicode tables of `std/text`, the float printing table, the time zone fixtures) |
| `editors/` | editor support: TextMate and tree-sitter grammars, extensions for VS Code, Zed and Emacs (see [`editors.md`](editors.md)) |
| `web/` | the website generator and the playground |

## Front end

### Lexer

The lexer (`compiler/syntax/lexer.gm`) turns UTF-8 source into tokens. Newlines are
whitespace (spec §2.8): `;` and `,` separate, so the lexer only records where each line
ends (`joined_lines`), which the parser's few layout-sensitive diagnostics use. It keeps a stack of open brackets to report unmatched and unclosed ones.

The lexer also forms the two-word operators `is not` and `not in`, records `///`
documentation comments, and computes the exact values of literals (`literal.gm`): integers
as unbounded naturals and floats as exact rationals, since literals are typed and rounded
later (spec §6.1).

### Parser

The parser is a hand-written recursive-descent parser with precedence climbing for
expressions. Gamma treats types as compile-time values, so the syntax tree has a single
expression type that also covers type syntax (`?T`, `[]T`, `fn(…) -> R`, `struct { … }`, …).

A few constructs cannot be classified by syntax alone; the parser builds one node and leaves
the decision to name resolution (spec §A.7):

- `E!T` (error-union type) versus `x!` (unwrap) followed by more postfix operators: the
  parser attempts to parse a type after `!` and, if that succeeds, produces a `Bang` node.
- `?T(x)` and `[3]u8(1, 2, 3)`: a prefix type operator applies to the following postfix
  expression, including a call; whether that call is a generic type application
  (`?List(u8)`) or a construction is known only after resolution.
- The right operand of `is` is parsed as an expression and turned into a pattern when it
  contains `_` or a variant without its payload.

Other ambiguities are resolved syntactically: the first `{` after the head of an `if`,
`while`, `for`, `match`, `with` or `when` always begins its body, and a label in `break L`
is recognized because the parser tracks the labels of the enclosing loops.

Every node carries a `NodeId`, unique within a compilation, so later stages can attach types
and other facts in side tables instead of mutating the tree.

### How the syntax maps onto the tree

The tree is shaped by what later stages need, not by the surface syntax, so some forms
are lowered as they are parsed (spec Appendix A.7 gives the grammar):

- The elements of a sequence are the statements of a block, and a branch `=> e` is a
  block holding `e`. A condition sequence `if (s; c)` is a block around the `if`, and
  `while (s; c) body` is `while true { s; if c body else break }`.
- `enum` is the tagged union, and an untagged `union` carries the attribute `#c_union`.
- The captures and case blocks after `or` and `and` are `Else` nodes (`chain` for `and`),
  and a bare name in a pattern is the `Whole` binding.

## Diagnostics

All stages report problems to a shared `Diagnostics` collector (`compiler/diag/`). Messages
are lowercase and specific. The `--diag-format=short` flag prints one
`path:line:col: severity: message` line per diagnostic, followed by a `note` line for each
secondary location and each attached explanation; the conformance tests match against it.
`--diag-format=json` prints one JSON object per diagnostic, with byte offsets, lines and
columns, labels, notes, fixes and the spec sections the text cites (`"spec":["7.6"]`).

A diagnostic may carry *fixes*: source edits that resolve it, each a replacement of a span's
text. Human-oriented output does not show them, since the message says what to write; the
language server sends a diagnostic's fixes along with it in the `data` field and returns them
as quick fixes when the client asks for code actions on that diagnostic; and `gamma fix`
(`compiler/fix/`) checks the program, applies every fix that is the only one of its
diagnostic to the files of the input's package (never the standard library or other
packages), skipping fixes that overlap, and checks again until nothing is left to apply,
since a fix can let checking get further (a syntax error stops analysis). Fixes are attached
where the right edit is unambiguous: the lexer (uppercase radix prefixes), the parser
(`&&`/`||`, `else` as a pattern, a trailing comma after a match arm, `try x else d` with both
readings) and semantic analysis (an unused value, `s.len()` on a slice, a payload variant
pattern without `(_)`, `x := v` at top level). To tell a comma at the end of a line from one
in the middle, the lexer records the line breaks it drops after a token that continues the
line.

Cascades are kept down in three ways. `Diagnostics` drops a diagnostic that repeats an
earlier one with the same severity, location and message, and an error whose message
mentions the error type `{error}`, which only restates an earlier error. The parser reports a
keyword used as a name once and reads later uses of the word as that name. Semantic analysis
gives an expression that is already wrong the error type, which every later check accepts
silently; a statement whose expression reported an error does not also get the "value is
unused" error.

An "unreachable code" error carries a note at the construct that ends the control flow.

Problems in the input are diagnostics and never traps; only a failure of the environment (an
unreadable file) is an error value. A trap inside the compiler ends the process, since traps
cannot be caught.

## Modules and packages

`compiler/load/` loads the root module (a file or a directory) and, transitively, every
module its imports name, and collects each module's top-level names, including those of the
taken branches of top-level `when`s (`when.gm` evaluates the conditions, which decide what a
module declares and therefore what it imports). Package roots come from `gamma.toml`
(`manifest.gm`, which reads it with `std/toml`; `toml.gm` turns byte offsets into lines); version requirements are in `semver.gm`.
Where a module leaves the language (a `foreign` block, `Sys` in an effect set, a system
handler provider), semantic analysis tells the loader, which reports it once checking is
done if no chain of `foreign = true` entries leads to the package (`native.gm`);
`compiler/pkg/build.gm` applies the same rule to the C code of `[build]` tables.
`gamma modules` prints the module graph. The loader accepts *overlays* (the text of open
editor buffers stands in for files on disk) and can `keep_going` past syntax errors; the
language server uses both.

The core library (`lib/core/`) is loaded before the program (`core.gm`); the prelude's public
names are in every module's scope.

`compiler/pkg/` is everything about dependencies. It does not depend on semantic analysis.

| File | Contents |
| --- | --- |
| `git.gm` | the `git` command-line tool, the on-disk store (`<cache>/git/db`, `<cache>/git/checkouts`, `<cache>/git/url`), the SHA-256 checksum of a tree (symbolic links included), making checkouts read-only and removing them, the `.used` stamps |
| `archive.gm` | `url = …` dependencies: download with `curl`, unpack `.tar.gz` safely, strip a single top-level directory |
| `resolve.gm` | the resolver: the walk over the dependency graph, lock reuse, cycle and path-escape checks, checksum verification |
| `select.gm` | the choice of a version or ref among the requirements on a git package |
| `checkout.gm` | mirroring, checking out and unpacking git and archive dependencies |
| `lock.gm` | `gamma.lock`: deterministic rendering and parsing (git entries and archive entries) |
| `build.gm` | build settings: the root package's settings for a profile, and the collection of C sources, include and library directories from the whole dependency graph |
| `cache.gm` | `gamma cache clean`: garbage collection by last use |
| `edit.gm` | format-preserving manifest edits for `gamma add` and `gamma remove` (it edits the lines of the text, which keeps comments and layout) |
| `scaffold.gm` | the files of `gamma new` and `gamma init` |
| `cli.gm` | argument handling of the package commands, which `main.gm` dispatches before it parses compiler options |
| `sync.gm` | resolve, fetch and write the lock; what the compiler calls before it loads a program |
| `support.gm` | shared helpers, the cache directory |

The manifest parser and version requirements are in `compiler/load/`, because the loader
reads manifests too.

Before `check`, `build`, `run`, `test`, `bench`, `lint` and `fix` analyze a program, `main.gm`
finds the root package (the nearest `gamma.toml`), walks the dependency graph (path
dependencies too, since they may have git or archive dependencies), and hands the loader a
map from package directory to dependency name to dependency directory.

The resolver identifies a git package by its normalized URL and `subdir`, collects every
requirement on it, and chooses one revision: the locked one if it still satisfies all
requirements, else the highest matching tag, the branch head, or the commit. A choice that a
later requirement contradicts restarts the walk with the larger requirement set; requirements
only grow, so it terminates. Manifests are read from checkouts, which are made (into a
temporary directory, then renamed) as soon as a revision is chosen. Checkouts are named by
revision, so choosing again is free.

Design points for contributors:

- The lockfile fixes the commit; the checksum is a second line of defense, taken on every
  run (`resolve.gm` `verify`, after the walk). It covers only the directories the program
  uses: a package's own directory and those of its path dependencies in the same checkout
  (`scopes`), so a package in a `subdir` of a large repository costs a read of itself, not
  of the repository. With no `subdir` the scope is the whole tree and the checksum is the
  one older locks hold; for a `subdir`, an old whole-tree checksum is accepted once and
  replaced. Verifying after the walk means manifests of an unverified checkout are read
  first; nothing is built from one that then fails, and a checkout made by the run that
  fails is deleted.
- A request for the default branch yields to any other requirement on the same repository.
- Symbolic links are part of the checksum, with a record that no regular file can produce
  (its length field is `u64::MAX`); trees without links hash as before, so old lockfiles stay
  valid. A link that is absolute, climbs out of the tree, or leads into or through a
  directory outside the checksummed scope is an error when the checksum is computed, i.e.
  before the program is loaded (a bad checkout made by the run is deleted).
- Checkouts and unpacked archives are made read-only as soon as they are made; everything that
  deletes one restores permissions first. Last use is the mtime of a `<dir>.used` file beside
  the checkout, since the checkout cannot hold a stamp.
- Archives are keyed by the SHA-256 of the file, so a URL whose content changes gets a new
  directory. The lock stores both that hash and the tree checksum; `sha256` in the manifest
  wins over the lock when they differ (the author changed it on purpose). `update` does
  nothing to an archive whose URL is unchanged.
- The `pkg` suite of the test harness builds local repositories and archives (`file://` URLs,
  through `curl`) and runs the real executable with a private `GAMMA_CACHE_DIR`; it needs
  `git` and `curl` but no network.

### Build settings and C sources

`main.gm` reads the root package's build settings (`build.gm`) right after parsing the
command line, applies `mode` and `debug-info` under any explicit option, and puts the
manifest's `cflags` and `ldflags` in front of the environment's in the toolchain. After the
dependencies are resolved, the graph is walked once more for the C files with their include
directories, the libraries and the library directories. A native build compiles each C file
with the include directories of its own package and keeps the object in the cache
([below](#the-c-back-end)); a program with such sources is not kept in the cache of built
programs. The
interpreter cannot load foreign code, so a program with C sources or `foreign` functions runs
through the C back end.

## Semantic analysis

Semantic analysis resolves names, checks types and effects, and lowers each function body to
TIR. It has two parts. `compiler/sema/` resolves declarations without looking at function
bodies; `compiler/check/` checks bodies, each inside the context of its function, and
produces the typed program. `gamma decls` and `gamma tir` print the result of each part in a
stable text form, which tests of the compiler use.

| Area | Where |
| --- | --- |
| the `Sema` context, resolving declarations on demand with cycle detection | `sema/sema.gm` |
| scopes and names: a module's declarations, the universe scope, members of other modules | `sema/names.gm` |
| structs and unions, generic instances | `sema/adt.gm` |
| type expressions | `sema/ty_expr.gm` |
| function signatures, effect declarations and effect sets | `sema/fnsig.gm` |
| constraints on type parameters | `sema/generics.gm` |
| exact arithmetic for untyped constants | `sema/untyped.gm` |
| `foreign` blocks, `#global`s, C compatibility | `sema/foreign.gm` |
| `#soa` types | `sema/soa.gm` |
| layouts: sizes, alignments and field offsets, for the checker and the back ends; `#bits` field layouts | `sema/layout.gm`, `sema/adt.gm` |
| the stack bytes a call is charged (`frame_cost`), shared by the C back end, the interpreter and `@stack_size` | `sema/frame.gm` |
| the per-function context, scopes, statements, loops | `check/func.gm` |
| bindings and destructuring, local types; assignments | `check/bindings.gm`, `check/assign.gm` |
| `return`, `break`, `continue` and their targets | `check/jumps.gm` |
| constructing variants, tuples and structs, field defaults | `check/construct.gm` |
| the effects a function performs against those it declares | `check/effect_check.gm` |
| expressions, operators, field access, optionals and results | `check/expr.gm`, `check/ops.gm`, `check/field.gm`, `check/optionals.gm` |
| coercions | `check/coerce.gm` |
| calls and builtin functions, intrinsics, methods, rest parameters and spreads | `check/call.gm`, `check/intrinsics.gm`, `check/sys_intrinsics.gm`, `check/methods.gm`, `check/spread.gm` |
| patterns, `match`, exhaustiveness | `check/pattern.gm`, `check/matching.gm`, `check/exhaust.gm` |
| `in` and `for` over ranges, arrays and slices; indexing and slicing; array construction | `check/seq.gm`, `check/index.gm`, `check/array_ctor.gm` |
| literal inference | `check/infer.gm`, `check/finalize.gm` |
| function literals, captures and second-class rules | `check/fnlit.gm` |
| `with`, handler literals and declarations, `resume`, `k.cancel()`; effect operations | `check/handlers.gm`, `check/handler_decls.gm`, `check/perform.gm` |
| iterators (a `for` over the core `enumerate` becomes the index loop over the slice, without a handler) | `check/iterators.gm` |
| generic function calls and instances; instances that share one body whatever their `@write` templates | `check/generic.gm`, `check/share.gm` |
| compile-time evaluation requests (`@static_assert`, constants, array lengths) | `check/consts.gm`, `check/eval_prepare.gm` |
| continuations used exactly once (§14.2) | `check/cont_check.gm` |
| pointers to stack memory, and second-class values (§11.6), that outlive it | `check/escape.gm`, `check/dangling.gm` |
| uses of dead values: pointers and slices certainly freed, past their local's scope, or into memory a call declared `#invalidates` may move (§15.6, §15.7), a must-analysis of each body over the anchors its pointer locals hold; the pointer stored at a field path of a root, the memory owned there and the region of an allocator there have anchors of their own, interned per body; `proofs/GammaCore/DeadValues.lean` has a transcription, and a proof that what it reports is dead on every run | `check/dead.gm`, `check/dead_domain.gm`, `check/dead_contract.gm` |
| the same walk in may-mode for `gamma lint` (joins keep what holds on some path; only calls kill): each function's effect on the memory its pointer parameters own, and the parameter its result points into, inferred from its body as a summary, found callee first (bodies in post-order of the call graph, a caller followed again when a callee's summary grows) and applied at calls without a contract | `check/dead_lint.gm` |
| `@stack_size` | `check/stack_size.gm` |
| format templates | `check/template.gm` |
| vectors, math vectors, `#soa` in bodies | `check/vector.gm`, `check/mathvec.gm`, `check/soa.gm` |
| tests and benchmarks as functions | `check/tests.gm` |
| preparing a program for code generation | `check/codegen.gm`, `check/program.gm` |

Generic functions are checked once with their type parameters opaque; calls of them infer the
type arguments, check constraints and name the instance. Each instance is then produced: its
body is rewritten for the type arguments, so that what it calls is instantiated in turn (with
the nesting limit of §16.7), what depends on the type arguments (literals, layout queries,
`.bits`, format specs, templates that are compile-time parameters, computed array lengths,
static assertions, type tests, `#soa` operations, the handler declarations a `with` chooses)
is checked for it, and the function literals and handler clauses written in a generic function
are copied for each instance (`tir/clone.gm`).

Before generating code, the compiler checks every function body the program can reach,
including the core library's, and produces the instances of generic functions that those
bodies call (`check/codegen.gm`). `gamma tir` leaves the core library out.

To report what the lint rules need, the checker records which declarations and locals are
used (`Sema.decl_uses`, `outside_uses`, `local_uses`, `local_use_counts`, `nested_owner`);
`gamma tir` and `gamma decls` do not look at them.

### The core prelude and the entry point

The core library is ordinary Gamma source in `lib/core/`. The prelude (`prelude.gm`, together
with `system_io.gm`, `iter.gm`, `alloc.gm`, `test_runner.gm`, `test_fs.gm` and `test_net.gm`)
is visible in every module: it declares the ambient effects (`Out`, `Err`, `Env`, `Alloc`,
`In`, `Clock`, `Rand`, `Fs`, `Net`, `Proc`, and `Sys`), the standard iterators and allocation
(`Allocator`, `new`, `make`, `free`, …). The list lives in its own core module, `list.gm`, and
the builtin methods of arrays and slices that are written in Gamma (the sorts, …) in
`slice.gm`; only `List` and `list` are re-exported to the universe scope, and the other
functions are reached as methods, which resolve in the receiver type's module (§21.5).
`map.gm` is the hash map, whose lookups compare the control bytes of 16 slots at once with
`#simd` (in the interpreter too, whose comparison of byte vectors is written for it): the prelude binds it as the
hidden module name `map` (the test runner's allocation tracker uses it), and
`std/collections/hash_map` re-exports its declarations as `core.map.HashMap` and so on, the
way `std/fs` re-exports `core.File`.

Core modules see the prelude's private declarations and may use a few host-facing intrinsics:
`@heap_alloc`, `@heap_free` and `@heap_remap` (`realloc`, for the heap allocator's
`remap`), and the system services behind the default handlers (`@sys_read`,
`@clock_now`, `@clock_wall`, `@clock_sleep`, `@rand_fill`, the file system and network
calls). Services that can fail return a count or a negative error code that the
prelude turns into an `IoError`, so all back ends report errors identically. They may also
use `is` and `@hash` on unconstrained type parameters: the map's public constructors require
`Eq` exactly when the default hashing is used. The whole core library is checked on every
compilation, so mistakes in it surface immediately.

Behind `@heap_alloc`, `runtime/rt_heap.c` serves blocks of up to 256 bytes itself in Checked and
Fast builds: from spans of 64 KiB, each of one size class and owned by one thread, which takes and
returns blocks without a lock. `free` is given a block's size, so no block has a header, and the
block's address gives its span. A block that another thread frees goes into the owner's mailbox,
and the spans of a thread that has ended go to the next one that needs a heap. Larger blocks, and
all blocks of Debug builds (which record them) and of those with AddressSanitizer, come from
`malloc`; Safe builds have a heap of their own (`rt_safe.c`).

`@crc32_blocks` and `@sha256_blocks`, which `std/hash` calls, run the processor's instructions for
these hashes (`runtime/rt_hash.c`) if it has them, which the runtime asks once, and otherwise
return a negative number, upon which the Gamma code does the work, as it always does in the
interpreter and in constants.

The program's entry is a synthesized function that calls `main` inside the prelude's default
handlers for the ambient effects it performs: `with trapping(heap_allocator()), SystemIo: system_io() { main() }`
(only the providers for the effects `main` performs), where `system_io()` handles `In`,
`Clock`, `Rand`, `Fs`, `Net` and `Proc` through the intrinsics above. The ambient effects with
host-provided handlers (`Out`, `Err`, `Env`) are installed by the runtime itself. Tests run
under the prelude's test handlers instead (`run_test`): a leak-checking allocator, empty
input, a fake clock that `sleep` advances, and a random generator with a fixed seed.

### Types

`Ty` values are interned (`compiler/types/`): structurally equal types have equal handles, so
type identity is `is`. Nominal types (`struct`, `union`, `effect` literals) get a fresh id
each time a literal is evaluated. A declaration naming a struct is marked resolved *before*
its fields are, so a type can refer to itself through a pointer; containing itself by value
is reported as an infinitely sized type.

### Literal inference

Untyped literals get type variables, which unify with each other and with concrete types
wherever the specification requires equal types (the operands of most binary operators,
assignment, comparison). Variables carry a kind (integer or float literal), an "unsigned
only" flag for indices and shift amounts, and a fallback (`i32`, `u32`, `usize` or `f64`).

To keep the result independent of statement order (§6.1), a coercion whose source is still an
unresolved variable is not decided immediately. The checker records it and emits a
placeholder. After the whole body has been checked, `finalize.gm`:

1. resolves each pending coercion: an unresolved variable takes the target type, or the type
   the target wraps for `?T` and `E!T`;
2. applies fallbacks to the remaining variables;
3. checks deferred obligations that need final types (lossless conversions, numeric and
   ordering requirements, unused values);
4. rewrites the body with final types, checks every literal against its type and rounds float
   literals exactly, and replaces each placeholder with the real coercion.

### Patterns and exhaustiveness

Patterns are checked against the scrutinee type and lowered to TIR patterns, with the
implicit unwrapping of optionals and results (§9.3) made explicit as `Some`, `Ok` and `Err`
patterns. Exhaustiveness and unreachable arms are decided by the usefulness algorithm over
constructor-deconstructed patterns (`exhaust.gm`). Integer patterns are handled by splitting
the type's range at the boundaries of the ranges in a column, so `0..=127, 128..=255` is
exhaustive for `u8`. When a match is not exhaustive, the algorithm produces a witness, which
is shown in the error message.

### Compile-time evaluation

Compile-time evaluation (§17) of typed constants, defaults of fields and parameters, array
lengths, compile-time arguments, `@static_assert`, `@compile_error`, `when` conditions in
bodies and immutable locals with constant initializers is done by a tree-walking evaluator
over the typed representation (`compiler/eval/`). It runs the core library functions and the
handler declarations a computation uses, checking their bodies on demand, with the step
budget, `#fuel`, the trap messages and the compile-time call stack. Its values
(`tir/value.gm`) keep their structure, with pointers as places in cells; the C back end turns
them into static storage and the interpreter lays them out in its memory.

## The lowered form (LIR)

`compiler/lir/` lowers a checked, monomorphic function body from TIR to one form that a back
end can run or translate directly, and on which analyses such as the removal of checks a
loop's range proves can be done once. The back ends translate every body from it: the
interpreter compiles it for its register machine (`interp/vm_lir.gm`, below) and the C back
end translates it to C (`cgen/lirc.gm`), with expression helpers that take C values
(operators, builtins, coercions, calls, formatted output). Each temporary becomes a C
temporary; a large value loaded from a place, or a union variant, is computed only where it is
needed, so `x is .V(p)` compares the tag and payload in place and a copy is a `memmove`; a
call whose large result is returned or stored in a local writes it there. `defer` and the
loops of a function with nested functions use the ladder of exits (below): a block with a
`defer` is a block scope whose deferred bodies are LIR lists, and a branch out of it to a
block's end is an exit to a rung for that block. A `with` installs its handler nodes and has
a `with` scope, and exits between frames, `resume` and `k.cancel()` go through the ladder. The
body of a `with … on` is a C function of its own that reaches the frame through a pointer;
a branch out of it is an exit to a rung of the block it leaves. A large argument read from a
place is passed in place, and one built from literals comes from static storage
(`constarg.gm`). The whole-program analyses of the C back end (parameters read in place,
purity, which calls may exit, call depth) still read TIR: LIR is lowered one function at a
time, as it is translated, and lowering is about 5% of a build's time.
`gamma lir` prints it, and the `lir` suite checks that every conformance program and
example lowers to well-formed LIR with nothing left to TIR.

- **Structure** (`lir.gm`). A body is a list of instructions, structured as in
  WebAssembly: `Block`, `Loop` and `If` hold lists of their own, and control leaves a
  block only by falling off its end or by `Br`/`BrIf` to its label (a loop runs again when
  its body falls off the end). Structure is kept, rather than a graph of basic blocks,
  because the C back end splits long functions by runs of instructions and needs to see them,
  and because the interpreter's compiler already turns structure into jumps. A `Defer`
  belongs to the block it is in and runs whenever that block is left.
- **Values.** The locals are TIR's (same indices), then those lowering adds for the value
  of a block, `if`, `match` or `and`/`or` and for an operand it must address; locals are
  written by `Store` to a place, any number of times. Every other value is a temporary,
  written by exactly one instruction and read only after it, in the same list or a list
  nested in a later instruction. So the order of evaluation (§4.7, §7) is explicit, and a
  back end never needs to know which operands may change which.
- **Places** are a base (a local, a local of an enclosing function, a global, a constant,
  what a temporary points to) and projections: a field at its offset, an element of an
  array (`Elem`), a step through the sequence a pointer starts (`Step`, for slices and
  many-pointers), a dereference, the payload of an optional, result or union value.
- **Implicit operations are instructions**: bounds and slice range checks (`Check`), the
  unwrap check, the tests and bindings of patterns (a `match` is a block per arm, left
  when the arm's pattern fails), and integer arithmetic, which traps as its TIR operator
  does. Assertions are in a `DebugOnly` list that Fast builds leave out; `get`,
  `get_ptr`, `first` and `last` are a bounds test and a branch; a field of a `#bits` struct
  is read with `BitsGet` and written back into its struct with `BitsSet`.
- **Effects and jumps between frames.** A `With` holds the `Install`s of its handlers
  (each after the computation of its value) and its body, which runs on a fiber when the
  `with` has `on`; leaving it uninstalls them. A `break`, `continue` or `return` to
  another frame (out of a function literal or a clause, `try` in one) is an `Exit`, and
  `resume` and `k.cancel()` are instructions of their own.
- **Escapes.** A construct lowering does not handle is kept as a `Tir` instruction holding
  the TIR expression (`Func.escapes` counts them). Only what generic checking leaves in
  generic bodies is one, and those are lowered only in their instances, so the bodies of
  a program have none; the interpreter traps on one as an internal error.
- **Loops in two versions** (`versions.gm`). In Checked builds through C, `version_loops`
  gives an innermost loop that counts up to a limit (`counter < limit` leaves it, and every
  store to the counter adds to it) a second version without its bounds checks and overflow
  checks, and before it a test of whether they would all pass: an index made of the counter
  and of what does not change in the loop, by checked `+`, `-` and `*` on unsigned integers,
  is monotonic, so what holds for the counter's first and last values holds between them.
  `for j in 0..n { c[i * n + j] += … }` tests `i * n + (n - 1)` once. If the test fails, the
  loop as written runs, so a program traps where it always did. C compilers cannot do this
  themselves, as a trap in the middle of a loop is something they must preserve; without the
  checks they make vector instructions of the loop. An index that grows with one part and
  shrinks with another, a check under a condition (which may never run), and a loop with a
  loop, a closure or a `defer` in it are left alone. The native back end has its own way
  (`native/vectorize.gm`), Debug builds follow the source, and Safe builds check each
  access anyway. `gamma lir --mode=checked` shows both versions.
- **Proven checks** (`checks.gm`). After lowering, `elide_checks` removes each bounds check
  whose index an unsigned comparison before it proves below the length (`i < len`, or
  `i < n` with `n <= len`, or constants), as spec D.7 asks: `for i in 0..xs.len { xs[i] }`
  and `while i < a.len { a[i] … }` keep no check. Likewise a slicing's range check goes
  when `lo <= hi` and `hi <= len` (`hi < len` if inclusive) are proven: `xs[i..]` after
  `if i > xs.len { return }`, `xs[..n]` after `if n <= xs.len`, `xs[..]`, constants within
  an array. It walks the body once, naming values
  by the *generation* of the local they were loaded from; a store starts a new generation,
  a loop starts new ones for what it stores, and what a block, loop or `if` stores gets
  new ones after it. Facts come from `BrIf` and `If` (and from an `if` one of whose
  branches always leaves) and last to the end of their list. Locals whose address is taken
  or that nested functions reach are not followed. Functions without a bounds or range
  check skip the pass. With `GAMMA_KEEP_CHECKS` set (`Sema.keep_checks`) the pass does not
  run, which gives difftest a reference: the interpreter with every check kept must agree
  with the interpreter and the C back end running the elided LIR. `Func.checks` counts the
  checks lowering made; `check_notes` (`notes.gm`) sums those and the ones removed over a
  package and lists the checks left inside loops, which `--notes` reports as notes and the
  `lir` suite holds to floors (`tests/lir/floors.txt`).
- **Verification** (`verify.gm`). The verifier checks the rules above (temporaries
  written once and read where their write is visible, branches to enclosing blocks only and
  never out of a `defer`'s body, a `Defer` directly in a block) and the types of loads and
  stores against the type of their place (`place_type`). `gamma lir` prints its findings
  after each function, on lines starting with `!`.

## The interpreter

`--backend=interp` (`gamma run`, `test`, `bench`) and `gamma repl` run the program in the interpreter
(`compiler/interp/`) instead of compiling it, and so need no C compiler. It implements the
language exactly as the target would: target integer sizes, layouts and float semantics, with
every checked operation checked.

- **Code.** A function's body is lowered to LIR when the function is first called and
  compiled from it for the register machine (`vm_lir.gm`): nothing is looked up by type at
  run time. Values that fit in a machine word (integers of 8 to 64 bits, `f32` and `f64`,
  booleans, pointers) are computed as 64-bit words (`word.gm`; its overflow, saturation and
  shift rules are the ones of the byte arithmetic of `intarith.gm`, which it calls when an
  operation leaves the common case).
- **The register machine** (`vm.gm`) runs the body: a flat list of instructions on word
  registers that one loop executes.
  - *Registers.* The frame's storage, seen as 64-bit words, is the register file. A local
    that is a word (at most 8 bytes) and whose address is never taken, in the function or
    by a function nested in it, gets 8 bytes of its own and is a register; so is every
    8-byte part of a local at a multiple of 8 (the pointer and length of a slice local),
    when host and target are both little-endian. After the locals come byte slots for
    values that are not words, the registers of the constants the body uses (filled when
    it starts), and the temporaries. A local whose address is taken is reached through
    it, as memory is.
  - *Temporaries.* Each LIR temporary that is a word takes a register when it is written
    and gives it back after its last read, or after the loop it is read in when it was
    written before that loop; a temporary loaded from a local in a register shares that
    register while nothing stores to the local (and no function captures it), a value
    stored straight into such a local is computed there, a comparison read only by the
    branch after it becomes a compare-and-jump, and a bounds check followed by the access
    it guards becomes `SliceLd`/`SliceSt` (an unchecked element access, `StepLd`/`StepSt`).
    A larger temporary gets a slot, given out
    before compiling in order of position and reused once the temporary is dead; an
    instruction that needs bytes for a moment (a 128-bit constant, the value an unwrap
    reports) has a scratch slot of its own.
  - *Generic instructions.* An operation on values that are not words (128-bit
    integers, vectors, strings, aggregates compared with `is`, formatted writes,
    coercions) is one instruction (`Gen`, `vm_gen.gm`) that reads its operands as bytes
    of the frame's storage (a word's register is 8 such bytes) and applies the byte-level
    operation of the interpreter. Building structs, tuples, optionals and results in
    slots, slicing, pointer casts and string literals (whose storage is made when the body
    is compiled) have instructions on words and slots instead, and so do the builtins
    common in loops: conversions between integers (`IntConv`) and of an integer of 8 to 64
    bits to `f64` (`IntToF`). Other builtins are a call of the general operation
    (`vm_builtin`).
  - *Two forms of an instruction.* `vm_lir.gm` produces instructions that say everything
    (`Ins`: the types of the operands, the node to blame for a trap). For each,
    `vm_assemble` (`bc.gm`) picks a 16-byte form (`Bc`) that the loop dispatches on: its
    operation is specialized on what `Ins` holds as data (the width and signedness of an
    integer, the size of a load, the kind of comparison), its operands are at most three
    registers or small constants, and it does only the common case. When that case does
    not apply (an overflow, an access outside an allocation, an index out of bounds), or
    for an instruction without such a form, the loop runs the instruction from its `Ins`
    (`vm_free`, or `vm_framed` for the ones that need the frame), which does every case
    and raises the traps. The two lists have the same indices, so jump targets are shared.
  - *Sub-codes.* The body of a `defer` and of a `with … on` is compiled into code of its
    own (`Code.sub`) that runs in the same frame with the same registers: the deferred
    body when its block is left, the `with`'s body on a fiber. Its registers are those
    free where it is written, which no temporary live where it runs can hold.
  - *Size.* The loop's C must stay below the size at which the C back end has Clang
    compile a function without optimization (`GM_LONG_FN`; the self-host test fails if any
    function of the compiler is marked): its arms are a few
    operations each, and the loop keeps only the registers, the code and a pointer to the
    next instruction in variables of its own (an index is computed only for the general
    path and calls), so that the C compiler holds them
    in machine registers. Everything else about the body that is running is in its
    record (`CallRec`).
  - *Jumps.* A jump out of blocks runs the `defer`s of those it leaves and uninstalls the
    handlers of the `with`s it leaves. A `break` or `continue` that a call raises (from a
    function literal or a clause) to a loop or `with` of the body jumps to it
    (`Code.loops`, which records where the loop's deferred statements and handler context
    start); other flows leave the body.
  - *Calls* stay in the loop: a call does not run the loop again on the host stack. The
    callee's storage and its record are taken from scratch memory, the arguments go from
    registers and slots straight to that storage, and a return steps back to the caller's
    record. This holds for direct calls, for function values, and for the clauses of
    handler literals and handler declarations that an operation runs (so a `for` over an
    iterator runs its body in the loop too). A body in which no instruction needs a
    frame (no deferred statement, no handler installed, no closure made) runs without a
    frame object: a local whose address is taken
    keeps the address of its memory in a register of its own, and the frame a nested
    function captures is reached through another. A call of such a body uses a *site*
    worked out when the call first runs (where each argument goes, the size of the
    storage, where the result goes). For a direct call the site never changes. For an
    operation it is worked out again when the handler context changes (each context has a
    generation number, so a reused context index is not mistaken for the old context),
    and most often only the captured frame, the clause's context and the handler value
    are new, the clause being the same. For a function value it is worked out per called
    function, and a second one is kept for sites that alternate between two functions. A
    body that needs a frame gets one from the
    pool when it is called, and its deferred statements, handlers and temporaries end
    when it returns or a flow leaves it (`vm_ret`, `vm_raise`), exactly as for a call
    made the general way (`enter`). On a fiber a call in the loop takes its frame cost
    from the fiber's stack budget and gives it back when it returns, and with several
    threads it counts toward the running thread's turn, as a loop's back edge does
    (`vm_enter_fast`, `vm_tick_fast`); a call that would overflow the fiber's stack or end
    the turn is made the general way, which reports the overflow or lets the other threads
    run.
  - *Handler contexts.* The machine keeps the current handler context: a `with` records
    it, installs its handlers on top, and goes back to it when left, by its end, by a
    `break` out of it (from its body or from a clause), by a jump out of a loop around it,
    or by a flow that leaves the body. A deferred statement records the context it was
    pushed in and runs there. A `break` with a value from a clause finds the local of the
    `with`'s value through the compiled body.
- **Values** are bytes in the target's layout, or words in registers. Buffers for
  intermediate values come from scratch memory used as a stack, which each instruction and
  call releases, so running allocates nothing. A local whose address is never taken lives
  in its frame's part of that memory; the others get an allocation of their own.
- **Memory** (`memory.gm`) is a flat address space in which every allocation gets fresh
  addresses and freed ones are remembered, so out-of-bounds, use-after-free, null, misaligned
  and read-only accesses trap with a message that says which. The space is handed out in
  pages of 4096 addresses, each divided into slots of one power-of-two size holding one
  allocation (a large allocation has pages of its own), so the allocation of an address
  is found by its page and a shift, in constant time whatever the number of allocations.
- **Control flow** leaves expressions as a `Flow` error; a `break` or `return` first writes
  its value where the loop, `with` or call it leaves puts its result. Blocks run their
  `defer` and `errdefer` statements on the way.
- **Effects.** The handler context is a persistent list of installed handlers, captured by
  closures and handler literals.
- **Second-class values** are bytes too: a function value holds its code address and handles
  to the frame and handler context it captures.
- **Fibers and threads** (`fiber.gm`, `threads.gm`) run as fibers of the compiler itself,
  under a scheduler that is a handler of a `ctl` effect: a fiber of the program, or a thread,
  hands control to another (its driver, the fiber it resumes, the next thread). Threads take
  turns, every 2000 calls and loop iterations and whenever one blocks; a blocking file read
  runs on a host thread meanwhile. With `--seed=N` (`Machine.choices`, a SplitMix64 state)
  the seed chooses each turn's length, which thread runs next and whether a futex wait
  returns early, and `sys.gm` cuts reads and writes short (`cut`), as spec §21.7 allows: the
  same seed makes the same choices, so a failure it finds reproduces. The program runs on a large host stack, which `calloc`
  provides so that it costs only what is used.
- **Foreign code**: a program that calls foreign functions, reads foreign variables or uses
  `@asm` runs only through the C back end (`gamma run` switches to it by itself), and
  `native:` conformance tests mark such tests.

The interpreter is slower than compiled code by a factor that depends on the program, and
traps where the C back end does, with the same messages. Being a Gamma program itself, it
gains from what makes generated C faster: a `match` on a union switches on its tag, tests
patterns where the value is rather than on a copy, and `#inline` helpers are inlined into
every translation unit of a split build.

## The C back end

`gamma build` and `gamma run` translate the checked program to C (`compiler/cgen/`) and
compile it, with the runtime (`runtime/gm_rt.h`, `runtime/gm_rt.c`), using the system C
compiler (`$CC`, plus `$CFLAGS` and `$LDFLAGS`; `driver/toolchain.gm`) in GNU
C11 mode, with `-fwrapv` and `-fno-strict-aliasing` (Gamma memory is untyped bytes), and
with `-fno-stack-protector`: where the system's compiler adds a stack canary to every
function with an array by default, nearly every generated function would get one, since
every value that is not a scalar is an array of bytes in C. `$CFLAGS` come after these
options and can turn the protector on again; C sources of a package are compiled with the
compiler's defaults. Without `$CC` the compiler is `cc`, except that Checked and Fast
builds use `clang` when it is on `PATH` (not on Windows; `OPTIMIZING_CC`): at `-O2` it
compiled the compiler's C in 32 s instead of gcc's 46 s, and that compiler checked
programs 15% faster, wrote C 4% faster and was 19% smaller. On small programs the two were within 15% of each
other either way. Debug builds keep `cc`, because Clang's `-Og` is close to `-O1` and
compiled small programs 13–50% slower than gcc's. (`bootstrap/build.sh` compiles the seed
with `cc`; the compiler it builds then makes this choice for its own builds.) On targets
other than x86-64, Clang compiles a checked multiplication of `i128`s to a call of
`__muloti4`, which only its own support library has, and Linux links libgcc: the runtime
defines a weak `__muloti4` there (`gm_muloti4`), which gives way to compiler-rt's.
An unsigned checked, optional or saturating subtraction is written as the wrapped
difference and a comparison (`r = a - b`, overflow when `r > a`), not with
`__builtin_sub_overflow`: gcc 15 and 16 at `-O1` turn
`if (__builtin_sub_overflow(x, 1u, &r)) r = x;` with `x` in memory into a conditional move
that keeps `x - 1`, so `x -? 1 or x` gave 4294967295 for 0 (its RTL if-conversion; gcc 13
and 14 and Clang are right). Both compilers turn the comparison into the same `sub` and
carry test as the builtin.
With gcc 15 and later every build passes `-fno-optimize-crc` (`gcc_flags`): the pass it turns off
replaces loops that compute a CRC bit by bit, and in gcc 15.2 at `-O2` makes some of them endless
and others give 0, also in plain C (`tests/conformance/run/hash_blocks.gm` has such a loop).
The
compilation target is decided before semantic analysis, because layouts and `@target`
depend on it: the default compiler (`cc`, or the `clang` chosen this way) means the host, and any other toolchain is asked
for its predefined macros (`$CC $CFLAGS -dM -E`). `--target=<triple>` chooses the compiler for
a triple (`<triple>-gcc`, else `clang --target=<triple>`, or `$CC` with the option added if it
is clang or `zig cc`) and then checks the probed target against the triple (architecture,
byte order, operating system), so a mismatched compiler is an error. `GAMMA_RUNNER` prefixes
the command that runs a built executable (`gamma run`, `gamma test`), for cross builds run
under an emulator. The target is a run-time value (`load.Target`, `load/target.gm`) that the
loader, the checker, the evaluator and the back end all read: pointer size, byte order, the
operating system, the architecture and whether `f16` exists.

| File | Responsibility |
| --- | --- |
| `gen.gm` | `Gen`: the whole program, prototypes, constants, entry points (the backend program view lives in `sema/program.gm`) |
| `types.gm`, `layout.gm` | C representations of types (typed structs, blobs, Safe shadow-bearing blobs, mirrors), type descriptors for `@write`; target and pointer-layout queries (layouts come from `sema/layout.gm`) |
| `safe.gm` | native GIMSO InvisiCaps code generation for Safe builds (`--mode=safe`): capability tracking, checked loads/stores, FFI boundary marshalling and C callback wrappers |
| `safe_views.gm` | in Safe builds, the bounds that repeated accesses through one pointer keep in local variables, and where they are forgotten |
| `safe_scopes.gm` | in Safe builds, the code that begins and ends the addressed locals of a function, where `lir/safe.gm` says |
| `func.gm`, `fngen.gm` | functions: frames, scopes, the exit ladders; the state of generating one function |
| `lirc.gm`, `lirc_ctrl.gm`, `lirc_split.gm` | function bodies, translated from their LIR; control flow and handlers; long lists of instructions in C blocks and helpers |
| `expr.gm`, `calls.gm` | values, coercions, `in`, `return`/`break` targets; calls, effects, equality |
| `bits.gm` | `#bits` packed fields |
| `consts.gm` | compile-time values in static storage |
| `spec.gm` | performs and calls in functions specialized for a handler (`lir/spec.gm` has the rules) |
| `outline.gm` | long runs of instructions moved into helper functions that share the frame |
| `arith.gm`, `builtins.gm` | checked scalar operators; the builtins, system operations, atomics and conversions |
| `vector.gm` | vector operations as GCC/Clang vector extensions, lane loops where a check applies (§5.6.2) |
| `helpers.gm` | per-type equality, ordering and hashing |
| `fiber.gm` | `with … on`, `ctl` performs, `resume`, `k.cancel()`, `@fiber` |
| `borrow.gm`, `constarg.gm` | parameters read in place; static storage for constant arguments |
| `units.gm`, `names.gm` | splitting a Debug build, or a very large optimized one, into translation units by source file; stable C names, so that an edit changes only the units it concerns |
| `freestanding.gm`, `wasi.gm` | freestanding targets; WebAssembly for WASI |
| `debug.gm`, `views.gm` (and `runtime/gdb_printers.py`, `runtime/lldb_formatters.py`) | debug information for `-g` |

`gamma build [--mode=debug|checked|safe|fast] [-g] [-o EXE] [--emit-c] ROOT` writes the C next to
the executable (`EXE.c`) and compiles it; `--emit-c` stops after writing it. `gamma run`
builds the program the same way into a new temporary directory, runs it with the arguments
after the file and ends with its exit status (128 plus the signal number if a signal ended
it, 134 for a trap). The runtime's sources are read from `$GAMMA_RUNTIME`, or else from the
`runtime` directory next to the standard library's (an installation) or two levels above it
(the repository). The program's `main` is called inside the core library's default handlers
for the ambient effects it performs.

The generated code follows the interpreter exactly, and the conformance suite checks this:
every `run` test also runs natively and must print the same output and exit with the same
status.

Operands are evaluated into C temporaries in order, so expressions are never nested in
the C text. A function with tens of thousands of operations is still expensive to
compile: Clang tracks the lifetime of every variable of a scope at each branch out of
it, and gcc's points-to analysis and jump threading are superlinear in the size of one
function. A list of more than 256 LIR instructions (counting nested ones) is therefore
emitted in segments of about 64, each a C block of its own (`lc_segments` in `lirc.gm`):
a temporary read past its segment is copied to a variable declared before the block, so
the live temporaries of any scope stay bounded, as in a chain of tens of thousands of
operations, and order, traps and early exits are unchanged. In a long function
(`outline.gm`), a run of instructions that no temporary crosses into or out of moves to a
helper function instead. In a shorter list, each run of instructions that writes large
temporaries (blobs) and shares no temporary with the rest is a C block of its own
(`lc_runs`): gcc and Clang give a variable whose address is taken a stack slot for the
whole of its block, so disjoint blocks let them reuse the slots (the compiler's frames are
6.6% smaller at `-Og`, 3.3% at `-O2`). A generated function of more than 20,000 temporaries
is marked `GM_HUGE_FN`, which turns off those two gcc passes for it, and `-w` is
accompanied by `-Wno-free-nonheap-object` because gcc otherwise still runs its
access-warning pass over such functions. Clang from LLVM 19 on (Apple clang 17 on)
has a pass of its own that is superlinear in such a body: EarlyCSE asks for the known
bits of values through the selects and checks of every link, and a chain of 10,000
checked operations takes minutes, 50,000 hours. A generated function of more than
4,000 temporaries, several times more than the largest functions of ordinary programs
(Clang 19 optimizes a chain of that length in about a second),
is therefore marked `GM_LONG_FN`, which compiles it without optimization (`optnone`)
on those versions of Clang and means nothing elsewhere.

A `match` is lowered in LIR (`compiler/lir/lower_pat.gm`) to a block per arm, left when
the arm's pattern fails; for a union of three or more arms, LIR emits a `Switch` on the
tag so dispatch jumps directly to the matching variant's arms. The C back end translates
that `Switch` into a C `switch` whose `default` is `__builtin_unreachable()`, since a
union holds one of its variants' tags or the program has undefined behavior (§18.4; without
the range check this saves the interpreter's dispatch loop 1–3.5% of its instructions).

A function that is long because it has many statements, rather than one long chain, is
split instead (`outline.gm`). When a body has more than 1,500 expression nodes, each of its
LIR lists of more than 256 instructions is dealt out in runs of about 600 (`LIR_RUN_WEIGHT`
in `lirc_split.gm`), and each run that no temporary crosses into or out of moves into a
helper `gm_c<tag>_K` that the function calls where the run was. A helper takes
the frame's address and defines `F` as `(*gm_Fp)`, so an instruction's code is the same as
inline; such a function keeps all its locals in the frame, and the helper also gets the
other C variables the code reads (`env`, `cx`, `inst`, `gm_out`, the backtrace record
`B`, the node of an enclosing `with`, the parameters read in place). A jump out of a run
(to a rung of the ladder, a loop's exit, the function's return) becomes `return k` with
a number per target, and the caller's `switch` jumps there; `jump` (`cgen/outline.gm`) emits every
jump that can leave a run, so it alone decides. An instruction bigger than a run
stays in the function and its own lists are split. Each C function is then small,
and the C compiler's time grows linearly with the Gamma function's length: a `main` of
10,000 assorted statements took 87 s to compile with gcc at `-O1` and now takes 4 s.
Builds with `-g` keep functions whole, so that a debugger shows the frame as `F`.

At the other end, optimized builds (every mode but Debug) declare a function of at most
64 temporaries and labels `inline` unless it carries an `#inline` hint. gcc at `-O2`
inlines a function not declared `inline` only when its size estimate is tiny, and the
frame set-up of a generated function already exceeds it, so a small function on large
values (adding two 4-element vectors) stayed a call, with its arguments copied to
temporaries, at about three times the cost of Clang's code. Declared `inline`, gcc
weighs it against its larger limit for such functions, which still keeps big ones out.

How the runtime is linked depends on the build mode:

- Checked and Fast builds are one translation unit, the runtime followed by the
  generated code, compiled at `-O2`. Everything in the runtime is `static`, so
  the optimizer sees the whole program and drops what it does not use. A very
  large program (more than 4 MiB of generated function text, such as the
  compiler itself) is split into units like a large Debug build (below) and
  linked with the cached runtime: as one unit, gcc takes over five minutes on
  the compiler's C, and the split build, at about 40 s on four cores from an
  empty cache, runs as fast. With Clang compiling for the host and `ld.lld`
  installed (`thin_lto` in `driver/native.gm`), the units and the runtime object
  are compiled for ThinLTO (`-flto=thin`) and linked with lld, which optimizes
  across them as one unit would: the compiler runs 8% fewer instructions and
  writes C about 4% faster. lld keeps what it compiled for each unit in
  `thinlto/` in the cache (at most 1 GiB, entries unused for a week removed),
  so the link after an edit takes about a second instead of the 23 s of a link
  from nothing. Building the compiler from an empty cache takes about 10 s longer.
- Debug builds favor turnaround. Compiling the runtime is most of the work of
  compiling a small program, so it is compiled once on its own (with
  `GM_RT_SEPARATE` defined, which gives the declarations marked `GM_API` external
  linkage), cached, and linked with each program; the generated code includes
  only `gm_rt.h`, with `GM_RT_PROGRAM` defined so that it skips the operating
  system's headers (parsing them took about a third of the C compiler's time on a
  small program), and is compiled at `-Og` (`-O0` with `-g`). Compared with `-O2`
  this cuts the C compiler's time by about two thirds. `-O1` takes about 40%
  longer than `-Og`; with gcc, which `-Og` keeps from inlining functions called
  once (code then runs up to three times slower), a Debug build adds that pass
  and two cheap others (`GCC_DEBUG_PASSES` in `driver/native.gm`), and runs
  within about a quarter of `-O1`. `-O0` would compile faster again but run
  several times slower. The cache
  (`driver/rtcache.gm`) is the directory `$GAMMA_CACHE_DIR` (an empty value
  turns it off), else `$XDG_CACHE_HOME/gamma`, else `~/.cache/gamma`
  (`~/Library/Caches/gamma` on macOS, `%LOCALAPPDATA%\gamma` on Windows). An object's name is a hash of the runtime
  source, the compiler's command (with its arguments and `$CFLAGS`) and `--version`
  output, and the flags, so a
  changed runtime or compiler gets a new object. Without a usable cache, a Debug
  build is one translation unit too. The test harness gives the compiler under
  test a cache directory of its own. Cached objects and executables are found by a
  hash and used without any check, so the cache directory must be private to the
  user: a cache that other users can write to lets them plant programs that
  `gamma run` then executes. The key of a
  cached executable also covers the size and modification time of the library
  files it links (the package's, those of `foreign` blocks, and those named by
  `-L` / `-l` in `$LDFLAGS`) and, for WASI, the version of `wasm-opt`. Leftover
  temporary files of builds that died are removed after an hour. The objects of the
  packages' C sources (`package_object`) are kept in `native/` as `obj-<key>.o`, the
  key covering the file's path and text, the compiler and the flags; they are compiled
  with `-MD`, and `obj-<key>.deps` lists every file the compiler read with a hash of
  its text, which must all still match for the object to be used (a header is not in
  the key). Without a cache they are compiled next to the executable and removed after
  linking (`remove_objects` in `driver/link.gm`).
- A large Debug build is split into translation units, compiled in parallel and
  then linked (`cgen/units.gm`); so is any build when `GAMMA_C_UNITS=<n>` with
  `n` > 1 forces a split (tests use it on small programs). The generator writes
  everything with internal linkage, as one unit needs, and keeps it by role
  (`Parts` in `cgen/units.gm`): support code; types; frames; function
  declarations; static data, one item per line; function definitions, by the
  source file they come from; the entry code. `split_by_file` makes one unit per
  source file (a function literal or clause goes with the function around it; the
  instances of a file's generic functions are dealt into 16 units of their own by
  a hash of their keys, so that a new instance of `List(T)` does not compile all
  the others again; helpers that belong to no file, such as per-type equality,
  have a unit of their own), units for the data, and unit 0, which holds the
  entry code. Functions
  and data get external linkage (their names all start with `gm_`, so they cannot
  clash with C code). Each unit declares only what it uses: the declarations its
  function bodies name, and those these name in turn, in an order of their own
  (types by how deeply they nest others, then everything by name), so a unit's
  text depends on its file and on the declarations it uses, not on the rest of
  the program. Units are compiled with `-Werror=implicit-function-declaration`,
  so a function left undeclared fails the build instead of being called with C's
  implicit `int` signature, at most one per processor at a time.

  Compiled units are kept in the cache (below) under a hash of their text, the
  compiler and the flags, and a build compiles only the units it does not find
  there. This is what makes rebuilding a large program after an edit fast. It
  works because the generated names are stable (`cgen/names.gm`): a function's
  C name is made from its module and name (`gm_f_<name>_<hash>`; an instance's
  from its template and type arguments, a function literal's or clause's from
  its place in the function around it), and strings, struct shapes and type
  descriptors are named after their contents or their type's text, so an edit
  does not renumber the rest of the program. On four cores a build of the
  compiler itself (a Checked build, at `-O2`, as its manifest asks) takes about
  40 s from an empty cache and 4 to 5 s after an edit of one file, which
  compiles that file's unit again, plus one unit of data for a new string
  literal and a few units of instances for new instances of generic functions.
  The cache keeps the 4,000 most recently used unit objects, and never removes
  one used in the last day, which a build running at the same time may be
  about to link. Without a usable cache the units are
  written next to the executable (`prog.c`, `prog.1.c`, …) and compiled every
  time. Code of a shape the splitter does not recognize is compiled as one unit,
  unless `GAMMA_C_UNITS` forces a split, which then fails.

  In an optimized build a small generated function is declared `inline`; split,
  it can be inlined only within its unit. An `#inline` function keeps its hint:
  its definition goes, as a C99 inline definition, to every unit that calls it,
  and the unit of its own file declares it `extern`, which makes that copy the one
  external definition, so its address is the same in all of them. The smallest of
  the other functions (up to `SHARED_SMALL_BYTES` of C, 1,600) are shared the same
  way: these are the accessors and predicates that every file of a program calls,
  and a call of one costs more than its body. Sharing all of the small functions
  would make every unit compile thousands of them; at this size the units of the
  compiler grow by a tenth and the compiler runs 6% fewer instructions. With
  `-g`, the debugger views (`views.gm`) are declarations like the types, named
  `gm_dv<number>_<kind>` with a number hashed from the type's text, and every
  function definition ends by mapping the lines after it back to the C file, since
  definitions move between units. The data is dealt into 16 units by a hash of
  each item's name, so a new string literal compiles one of them again.

  `gamma build --emit-c` with `GAMMA_C_UNITS=<n>` (`n` > 1) writes the split
  instead of one file: the runtime (`prog.rt.c`) and the units by source file
  (`prog.c`, `prog.1.c`, …), each a translation unit of its own with exactly
  the text a build compiles. Objects compiled from these texts ahead of a build
  can be handed to it: `$GAMMA_UNIT_OBJECTS` names a directory in which `<h>.o`
  is the object of the text whose SHA-256 starts with the 16 hex digits `<h>`,
  and a build that does not find a unit (or the runtime) in the cache takes the
  object from there instead of compiling it. They must be compiled with the
  compiler and the flags of that build; like the cache, the directory is used
  without any check. This is how `bootstrap/build.sh` compiles the compiler only
  once: the seed is these units of the compiler, and the script compiles them
  itself before the seed's compiler builds the current sources.
- Safe builds (`--mode=safe`) are compiled at `-O2` like Checked builds, with
  `#define GM_SAFE 1` prepended to the generated C, using the same single-unit
  and large-program split-unit pipeline as Checked builds.

The generated `main` runs the program's entry function on a thread with a 64 MiB
stack (`gm_run_main`), so recursion depth does not depend on the host's default
stack size, and roughly matches the interpreter's.


**Values.** Scalars (integers up to 128 bits, floats, `bool`, pointers) are
native C values. Every other type is a struct whose fields are read and written
with `memcpy` at the layout's offsets (`cgen/types.gm`). Values therefore have
the same bytes in every back end. Integers narrower than their C storage are
kept sign- or zero-extended, and arithmetic checks the Gamma type's range.

A struct, tuple, array, optional, result or tagged union is a *typed struct*
(`typed` in `cgen/types.gm`): members of the field types (a union's payloads in a C `union`),
at the Gamma offsets, with every byte of padding an explicit `uint8_t` member so
that a copy moves exactly the bytes the layout has and a zero-initialized value
has zero padding. A `_Static_assert` on each checks size, alignment and member
offsets against the Gamma layout. Typed structs let the C compiler see which
parts of a value are scalars (gcc's scalar replacement of aggregates gives up on
byte arrays), and types with the same shape share one definition. Every other
type (`#packed` and `#bits` structs, zero-size types)
is a *blob*, a struct holding its bytes with the layout's size and alignment.
Typed structs are not used on 32-bit targets, where C and Gamma align 64-bit
members differently, or for pointer-bearing aggregates in Safe builds, which
travel in flight as shadow-bearing blobs (`gm_sb<S>_<A>`, `types.BlobKind.SafeBlob`)
carrying a parallel `uint64_t c[W]` capability array alongside the exact byte
representation.

**Byte order.** The C back end and the runtime work on little- and big-endian
targets. An integer (at most 128 bits wide)
is one number in the target's byte order (C's own layout, read with `GM_LD`/`GM_ST`).
Code that must address the bytes of an integer goes through `gm_ibp` (the i-th least
significant byte) instead of indexing, and `gm_load_u128` /
`gm_store_u128` read and write a whole integer of any storage size. Bytes of
compile-time values are laid out for the target (`store_int` in
`cgen/consts.gm`; a `ConstKey` keeps an integer's bytes little-endian, whatever the
target), and the interpreter's memory is in target order, so constants emitted into
C are exactly what the generated code would store. Hashes mix the value of every
scalar, and bytes as little-endian words, so they agree across targets, and printed output is the same
everywhere except where a program looks at its own memory (`bits`, untagged `union`s,
`@target.endian`). Fibers switch stacks in assembly for x86-64, AArch64, s390x, 32-bit Arm
and RISC-V (WASI uses Asyncify); other architectures trap on the first fiber switch. `f16` is C's
`_Float16`; where the C compiler has none (`load.Target`), a program that uses `f16` is rejected
with an error naming the limitation.

**Functions and frames.** Each function becomes
`RET gm_f_<name>_<hash>(void *env, gm_node *cx, gm_node *inst, params…)` (see
`names.gm` for how the C names are made). The locals that
function literals and handler clauses reach live in a frame struct whose
address is the `env` of those literals and clauses, so captured variables are
shared, as §11.6 requires. The other locals of up to 32 bytes are plain C
locals (larger ones gain nothing from registers, and the stack check, which must
assume they lie below the frame, would overestimate what the function needs):
once the frame's
address escapes (into a handler node or a closure), the C compiler must keep
every field of the frame in memory, but it can still keep the locals outside it
in registers. Every local stays in the
frame in a function that contains a `with … on`, whose body is moved into a
function of its own and reaches the locals through a pointer to the frame, and
in Debug builds and with `-g`, so that the dead frame filled with `0xDD`
(§18.3) covers every local and debuggers show them all as its fields, and in a
function some of whose statements are moved into helpers (below), which share its frame.
A long function whose blocks are all short, such as one large `match`, has no such
helper and keeps its locals in C variables.

**Size of the generated C.** The C compiler's time grows faster than the size of a
function, so code that every site would repeat is shared. A write to the ambient
`Out` or `Err` (`print`, `@write`) is a call of one small function per program and
signature (`gm_pfN`, kept in `Gen.stubs`) that finds the handler and calls it, and each
literal or formatted piece of a template is one call of a second function that builds
the string and returns whether an unwind began. Generated programs with thousands of
prints in one `main` took a minute to compile before; the stubs and the register
`@black_box` cut the compile time of a 9,400-line `main` of such statements
from over 60 s to about 20 s, and the generated C from about 30 lines per statement to
about 14. What remains grows faster than linearly with the size of one function
(splitting the same statements over eight functions halves it again). An `@write` to a
function (`List.write`, `str.format`) works the same way: it computes the sink closure's
handler context once, then calls, per piece, one of two functions shared by the program,
one that calls the sink with a pointer and a length and one that formats a value and
passes it on. The second asks the runtime for a view of the value (`gm_format_view`): a
string's own bytes, an integer's digits in a buffer on the stack, and only for other
values text formatted into a heap buffer, so the common pieces of a template are written
without allocating.

**Shared template bodies.** A template is a compile-time parameter, so such functions
would have an instance per template; in the compiler those instances were 18% of its C.
Instead, a generic function that uses a `const template: string` parameter as the template of
`@write`s in its own body, or passes it on as the only template of another such function,
and otherwise only as a run-time `string` (not in the functions written in it, in a type,
in a static assertion, or passed on to a generic function in another way), has one body
per set of other arguments (`check/share.gm`). That body takes two hidden
parameters per template: a table of the template's pieces, specs and the value each
placeholder writes (`tir.Template`; a static `gm_tmpl` in C, a numbered entry of the
machine in the interpreter), and the template's text, which stands for its other uses
(`template.len`). Its writes (`tir.WriteExpr.table`) loop over the table at run time
through the same helpers as a write of a known template. Each instance remains a function
of its own whose body calls the shared one, and each template is checked against every
write of the shared body at the call that instantiates it, so diagnostics are what they
would be with an instance per template. A body that passes its template on
(`log.info` to `log.log`) calls the shared body of the function it passes it to with its
own table and text (`forward_call`), so neither has an instance per template beyond the
outer one's, and that function's writes are checked as the body's own. An instance's body
has only the parameters as locals. The compiler's C is 13% smaller, it builds 8%
faster from scratch, and formatting in a program is no slower (a loop over a table costs
about what the unrolled pieces did).

For the same reason a generic function whose work depends on its type parameter only
through the size of the type is a thin wrapper around one function on bytes (`List`'s
growth, `regrow_raw` in `lib/core/list.gm`), and failed checks (an index or slice out of
bounds, a shift too large, an unwrapped error) call runtime functions that format their
message (`gm_trap_index` and the like) instead of formatting it inline.

**Effects.** The handler context `cx` is a linked list of `gm_node`s, built on
the C stack by `with`. Performing an operation finds the innermost node for the
effect instance and calls the clause from its table. Handler declarations go
through small thunks that load the handler value. The ambient `Out`, `Err` and
`Env` have native nodes served by the runtime.

**Handler specialization.** A `with` that installs a single handler literal
around a direct call to a function performing its effect — every `for` loop over
an iterator — calls a clone of that function specialized for the handler
(Appendix D.3 of the specification; `lir/spec.gm`, `cgen/spec.gm`). In the clone,
the handler's node is known to be `cx`, so each perform of the effect outside
any `with` of the clone calls the clause by name instead of searching the
context and calling through the table, and the C compiler can inline the loop
body into the iterator. `ctl` operations and the bodies of `with … on` keep the
general path. Clones share the frame struct of their function and are generated
on demand, one per function and specialization.

A specialization passes on through the clone. A direct call that the clone makes
in its own context to a function performing the same effect (a recursive
iterator calling itself) calls that function's clone for the same handler. And a
`for` loop in the clone over another iterator (an adapter such as
`for v in inner() { yield(f(v)) }`) installs its loop body with a table of clause
clones specialized for the clone's own handler: the loop body runs with the
clone's `cx` as its context, so its `yield` calls the outer loop body by name too.
The iterator it calls is then specialized for that loop body together with the
outer handler (`SpecKey::outer`), and the chain of loop bodies can inline into
the innermost iterator. Specializations nest at most three deep (`MAX_SPEC_DEPTH`),
since a recursive iterator would otherwise nest them without end; deeper levels
use the single-level clones.

A call of a clause by name is followed by the test for a non-local exit only if
the clause may return with one (`clause_may_exit`): a loop body that does
not `break`, `return` or call anything that could needs no test, which is what
lets a chain of adapters compile to a plain loop.

**Non-local exits.** An exit whose target is in the same C function runs the
deferred statements it crosses and jumps there with `goto`; since nothing then
takes the frame's address, the C compiler can keep the frame of simple
functions in registers. `break`, `continue`, `return` and `try` aimed at another
frame, clause exits to a `with`, and `Env.exit` set a global exit record and
return. After each call that may exit this way, the caller tests the record and
runs its *ladder*: the pending deferred statements from the innermost scope
outwards, with a test at each loop and `with` for whether it is the exit's
target. A deferred statement run by a ladder sets the exit aside while it runs.
The ladder exists once per function, not once per exit: each scope ends with
its rung, reached only by `goto`, which runs that scope's part and jumps to the
rung of the enclosing scope (a block's rung has an entry per deferred
statement, so an exit runs only those registered before it). An exit is then a
single `goto`, and every deferred statement is emitted at most twice (its
normal run and its rung), which keeps the C functions of code with many calls
and `defer`s small; C compilers are slow on huge
functions. An exit within the function that crosses a deferred statement takes
the ladder too.
The test after a call reads the thread-local exit record. Returning the exit as
a flag next to the result instead (Appendix D.2) was measured on a recursive
effectful function: about 15% faster with gcc and 25% slower with clang, which
handles the two-register result less well. The record stays; instead the test is
left out wherever the callee cannot exit (see above).
Traps print their message and stop the process (status 134) without unwinding.
In Debug builds each function also links a small record (`gm_bt`) into a
per-thread chain on entry, unlinks it on exit, and stores the location of each
call it makes in it; a trap prints the chain as a backtrace. Each fiber keeps its
own chain, which continues into the chain of the `with` running it.

**Debug information.** With `-g`, the generated C maps back to the Gamma source
(`cgen/debug.gm`). Every C line of a function body is preceded by a `#line`
directive naming the absolute path and line of the Gamma statement it comes from,
so the C compiler's DWARF line table, and with it debuggers, profilers and
sanitizer reports, refer to `.gm` lines; each generated function ends with a
directive that returns to the C file's own numbering. A directive per C line is
needed because one numbers the lines after it consecutively, while a statement
usually takes several C lines. Each frame field is an anonymous union of its `lN`
name and the Gamma name of the local, typed with the type's *debugger view*
(`cgen/views.gm`), so a debugger prints `F.p.x`. A view is a C type with the
exact layout of the Gamma value but with named, typed members: struct fields by
name, tuple elements as `_0`, `_1`…, a tagged union as a `tag` of a C enum
(`Shape_Circle`) plus an anonymous union with a member per payload, an optional as
`value` and `present`, a result as `is_err`, `ok` and `err`, a slice as a typed
`ptr` and `len`, pointers as pointers to views, `bool` as `_Bool`. Views are packed
structs with members at the Gamma offsets and unnamed bit-fields as padding (which
debuggers skip), so their size is the value's and their alignment 1: they never
change the frame's layout, and a `_Static_assert` checks each size. Views reached
only through a pointer are declared after the view that points at them, so
recursive types work. On ELF targets the executable also carries gdb pretty
printers (`runtime/gdb_printers.py`) in its `.debug_gdb_scripts` section; they
recognize views by the suffix of their struct tag (`gm_dv3_union`, `_slice`,
`_string`, `_optional`, `_result`) and show the active variant only, slice
elements, string text, `null` and `!error`. For lldb, `gamma build -g` writes the
same conventions as a Python module (`runtime/lldb_formatters.py`, read from the
runtime directory at build time) to `gamma_lldb.py` next to the executable; it registers summaries and
synthetic children providers for the view tags in a `gamma` category, looking through
the anonymous union of tagged unions, and is loaded with `command script import`. The generated code never refers to these names, but
they may be macros of system headers (`linux`, `st_mtime`), so the declarations
that contain them suspend such macros with `#pragma push_macro`. Locals that
share a name, and names that are C keywords or reserved, keep only their `lN`
name. A Debug build with `-g` is compiled with `-O0` so that every local is
visible (the cached runtime object is compiled with `-g -O2`); Checked and Fast
builds keep `-O2`.

**Fibers.** The runtime switches stacks with a few lines of assembly per architecture
(`rt_ctx_switch.c`) that save the callee-saved registers. (On Windows the x86-64 version
follows the Win64 convention: it also saves `rsi`, `rdi` and `xmm6`-`xmm15`, and swaps the
stack bounds in the thread information block, `StackBase`, `StackLimit` and
`DeallocationStack`, which the system reads when it dispatches an exception, so that
code on a fiber's stack, which is ordinary heap memory, is on a valid stack as far as
Windows can tell.) The body of a `with … on` is
moved into a C function of its own, which reaches the enclosing function's frame
through a pointer, and runs on a fiber whose stack is the given memory. The
`with` itself becomes the driver loop. A `ctl` perform stores its arguments in a
request on the fiber's stack and switches to the driver, which calls the clause
through a small per-site thunk. `resume` and the cancellation by `k.cancel()` are
two more kinds of non-local exit: `resume` ends the clause and tells the driver
which fiber to switch to; a cancelled fiber unwinds to its base and switches
back. Fiber records come from a pool and are never freed, and each suspension
increments the fiber's epoch, so a continuation (fiber, epoch) that was already
consumed is always detected. In Debug and Checked builds every function entry
compares its frame's address with the lowest address the running stack may use:
the fiber's limit, or, on a thread's own stack, the bottom of that stack (found
with `pthread_getattr_np` or `pthread_get_stackaddr_np` at the start of `main`
and of each thread) plus a reserve for reporting the overflow. The check also counts the bytes of the C temporaries the function declares, since they may lie below its frame. Two kinds of function make no check of their own: an `#inline` function of an optimized build that calls only functions that check, and a function whose calls are all direct calls, nest at most three deep (`call_depth` in `cgen/func.gm`; anything that performs, calls a function value or enters a `with` has no known depth) and whose frame and temporaries take at most 256 bytes (`GM_STACK_CHECK_SHALLOW`, which the C compiler decides from the size of the frame). These are the accessors and predicates that are called everywhere and inlined into their callers with their checks; at most four such frames, 1 KiB, lie below the frame of the function that checked last, inside the reserve. Recursion always passes through a function that checks. A frame too large for what is left can still fault in the C compiler's prologue (which probes each page before the check runs), so each thread also has a `SIGSEGV` handler on an alternate signal stack that reports a fault just below the stack's limit as the same stack overflow trap. (On Windows the stack's bounds come from `GetCurrentThreadStackLimits`, each thread keeps 64 KiB of guaranteed stack with `SetThreadStackGuarantee`, and a vectored exception handler reports `EXCEPTION_STACK_OVERFLOW` and the same faults.) Large values read from a place are copied with `memmove` rather than through a C temporary.

**Formatting and comparison.** `@write` formats through the runtime's
`gm_format`, driven by type descriptors generated for each formatted type.
Structural `is`, ordering and `@hash` use C functions generated per type
(`cgen/helpers.gm`) that agree with the interpreter, including the hash
values, so hash maps iterate in the same order. The hash (§16.8 leaves the
algorithm to the implementation) keeps 64 bits of state and mixes in one 64-bit
word at a time: the state and the word are combined with exclusive or and
multiplied by an odd constant to 128 bits, whose two halves are then combined
(`gm_mix64`; `hash_word` in `tir/hash.gm` for the evaluator and the interpreter). The words of a
value are its scalars in the order of the type's structure: an integer's value extended to 64 bits
(two words for a wider one), a float's bits as `f64`, a pointer's address, 0 or 1 for a `bool`,
the number of a union's variant, the state of an optional or result, the length of a slice. Arrays
and slices of `u8`, strings above all, go in eight bytes per word. A table can use the low bits of
the result: the test `tests/conformance/run/hash_structure.gm` checks that near keys spread over
them, and pins the values, which every back end must compute on every target.

**Calling conventions and foreign code.** A function whose effects are at most
`Sys` takes no hidden parameters: it has the plain C calling convention, so it
can be passed to C as a callback, and function pointer types with such effect
sets are C function pointers (§19.1). Where a plain function is used as code
of the hidden convention (a closure, or a pointer widened to a type with
effects), the low bit of its address is set, and those calls test it. A plain
function may have a convention other than C (`#callconv(.Win64)`), kept in
the function's `callconv` and in the function type of pointer types, where it takes part in type
identity so that sema never converts between conventions. The back end turns
`Win64` into `__attribute__((ms_abi))` (`conv_attr`) on the function's prototype
and definition, on foreign declarations and exported wrappers, and in the function
pointer type that plain indirect calls cast to. Foreign functions are declared
under private C names bound to their symbols with asm labels, so they never clash
with the runtime's C headers. `gamma run` uses this back end for programs the
interpreter cannot run (inline assembly and foreign code; see "Foreign code" in the
interpreter section).

Blobs do not cross the C ABI as C structs do: a struct of two `double`s goes in
floating-point registers, a 16-byte blob in integer registers. So a struct,
untagged `union` or `#bits` struct whose fields are all C-compatible also gets a
*mirror* C type with the same fields (`mirror` in `cgen/types.gm`), with static assertions
that the C compiler lays it out exactly as Gamma does. Plain-convention
signatures (foreign functions, exports, functions with at most `Sys`, and
calls through their pointers) take and return mirrors, and values are copied
between blob and mirror with `GM_CONV` at those calls; the C compiler removes
the copies.

**Large values.** Between Gamma functions, a value larger than two words
(`by_ref` in `cgen/types.gm`: a blob over 16 bytes) is passed by address and the callee
copies it into its frame before anything else runs, unless it can read it in place
(below). The C ABI would pass such a
value through memory anyway, but by value the C compiler made several copies
per call (a temporary, the conversion union, the argument area, the frame), and
fiber stacks sized by `@stack_size` must hold them. Because the copy happens on
entry, the address may be that of any place holding the value. The C back end delays a
load until something needs its value or may write memory, so an argument read from a
local, through a pointer or from a field, and used by nothing but the call, is passed as
the address of that place (`lc_arg` in `cgen/lirc.gm`), and `return x` copies `x`
straight into the result slot. An argument built from literals only, such as the `SourceLocation` that
`@caller_location()` fills in for `new`, lives in static storage initialized at
startup like a top-level constant (`cgen/constarg.gm`), and the call passes
its address instead of building a temporary at every call. A plain function whose own signature differs from the C ABI as a result
(it has a large parameter, or returns a large mirror type) gets a separate entry
point, its C name followed by `_c`, with the C signature (`needs_wrapper`, `c_abi_wrapper`); it
is what function pointers, constants and `#export` refer to (`addr_name`),
while direct calls use the internal one.

A large result is returned through a first parameter `gm_out`, the address of
the caller's destination, and the function returns `void`. The callee writes it
only when it returns, so a call whose large result is stored in a local or returned
writes it there directly (`lc_dest` in `lirc.gm`): the assignment still happens after the
whole call, and an exit out of the call leaves the destination as it was. A struct, array,
optional, result or union value that is only stored in a local or returned is built there
too, after its operands are read (`LirC.build_dest`, which `blob` and `blob_over` take).
A function body with no pending deferred statement returns into `gm_out` itself;
otherwise the result goes to the frame's result slot (a call or construction writes
`F.ret` directly), and the deferred statements run before it is copied out. Lowering
does its part: an `if`, `match` or `else` whose value a `let` stores leaves it in that
local rather than in a result local of its own (`Lw.into` in `lir/lower.gm`).

A large parameter is read in place, without the copy, when no difference can be
observed (Appendix D.5; `cgen/borrow.gm`): the function never stores into
it, takes its address or slices it, and is *pure*: it has no effects, stores only
into its own locals, and calls only pure functions, so nothing that could change
the caller's value runs during the call. It is also read in place when every
call passes a value that nothing writes while the callee runs: a constant from
static storage (`constarg.gm`), a temporary, or a local of the caller that is
never assigned, addressed or captured after its initialization. That needs every
call to be in sight, so the function must be a named one whose address is never
taken, nor exported; and its parameter must not be captured by a function
literal. The typical case is the `SourceLocation` that `@caller_location()` gives
`new` and `destroy`, and that they pass on.

Generated code is compiled with `-fno-strict-aliasing`. Values are byte blobs
written and read piecewise with `memcpy`, so type-based alias analysis gains
nothing, and gcc 13 at `-O2` was seen to drop such writes under it.

### Freestanding targets

A target whose `os` is `Freestanding` (from a compiler that defines no
operating system macro) makes a program with no `main`: sema rejects `main`, the default
handler providers (`heap_allocator`, `system_io`, `system_output`, checked where names are
used, `check_provider_use`) and `#trap_hook` anywhere else, and records the hook in
the program. `generate_object` queues the exports and the hook instead of an
entry, and `gen_start` (constants and the build mode, once, from every export wrapper),
`gen_trap_hook` (`gm_trap_hook_call`, which builds the `string` and `SourceLocation`
arguments and calls the hook) and the absence of `main` are what differ in the generated C.
`driver/native.gm` then calls `compile_object`: one translation unit of the runtime and the generated
code, compiled with `-c -ffreestanding` into the object `gamma build` writes. There is no cached
runtime object, because the hook is code of the program and without the operating system parts
the runtime is small; there is no link step, so the packages' C sources and the `foreign` libraries
are the linker's business.

The runtime selects its freestanding variant with `GM_FREESTANDING`, defined by `compile_object`
before `gm_rt.h` (and `GM_TRAP_HOOK` when the program has a hook). Then `gm_rt.h` includes only
`<stdint.h>`, `<stddef.h>`, `<stdbool.h>` and `<stdarg.h>` and declares `memcpy`, `memmove`,
`memset` and `memcmp`; `strlen`, `strcmp` and `snprintf` become the runtime's own
(`gm_snprintf` understands the conversions the runtime and the generated code use, including an
exact `%.*f` and `%.*e`); `GM_TLS`, which is `_Thread_local` elsewhere, is empty; and `gm_rt.c`
leaves out the ambient effects, the system services, the system heap and its Debug records, and
threads, and keeps the formatter, the fiber machinery (the assembly context switch has no operating
system dependency, but it is `.local` there, and fiber records come from a static slab) and the
traps. A trap calls `gm_trap_hook_call` once (a trap in the hook executes the trap instruction
directly), or executes `__builtin_trap()`. Formatting buffers (`gm_buf`) take their memory from a
static arena (`gm_scratch`) that is emptied whenever no buffer is live. The stubs for `gm_write_out`,
`gm_args` and the like exist only so that the generated code for the ambient handlers, which
never runs without a handler installed, compiles. `gamma` refuses `run`, `test` and `bench` for
such a target (`refuse_freestanding`) and `build` calls `build_object`.

On a 32-bit target without `__int128` (32-bit Arm and RISC-V in clang), `with_int128` in
`driver/toolchain.gm` asks clang again with `-fforce-enable-int128` and, when that defines
`__SIZEOF_INT128__`, adds the option to the toolchain's command, so every compilation and the
layouts (`int128_align` 16) agree. The support libraries of such targets lack the 128-bit
routines clang then calls (`__udivti3`, `__divti3`, their remainders, and the conversions
`__floattidf`, `__fixdfti` and their relatives), so `rt_core.c` defines them, weak and hidden,
from 64-bit arithmetic only (`gm_udivmod128`, `gm_u128_to_f64`, ...; `rt_test.c` checks them
against the host's). Without a C library the rounding of a float conversion to an integer uses
the runtime's own `gm_trunc_f64` and its relatives (`GM_TRUNC`, `GM_FLOOR`, `GM_CEIL`,
`GM_ROUNDEVEN` in `gm_rt.h`) rather than the C library's `trunc`. 32-bit x86 is refused
(`target_from_macros`): its C ABI aligns 8-byte values in structs to 4 bytes, where the layouts
of `sema/layout.gm` align every scalar to its size. The `freestanding` suite runs the firmware
on QEMU's MPS2-AN386 (Cortex-M4) and RISC-V `virt` boards, with the startup code and linker
scripts of `tests/freestanding/bare/`.

`rt_ctx_switch.c` has a context switch for 32-bit Arm, in instructions that A32, Thumb-2 and
the Thumb of Cortex-M0 share, and one for RISC-V of both widths; each saves the floating-point
registers that the calling convention keeps. Clang calls `__atomic_load_8` and its relatives for 64-bit
atomics on these machines, and for smaller ones on cores without exclusive loads (Cortex-M0,
RISC-V without the A extension). `rt_core.c` defines them, weak and hidden, with
interrupts masked and, where there are exclusive loads, a spinlock against other cores. The
`fibers_and_atomics_run_on_machines` test checks both on Cortex-M4 with and without its FPU, Cortex-M0
and RISC-V, with a timer interrupt that changes the same number.

On 32-bit Linux (the `arm` and `riscv32` lanes) `gm_rt.h` asks for 64-bit file offsets and
times, and `gm_futex` calls `futex_time64`. On 32-bit Arm, bit 0 of the address of a Thumb function is
set, so the mark that tells a function with an evidence parameter from one without, elsewhere
bit 0 of the address, takes this into account (`gm_fn_tag` in `gm_rt.h`).

### Windows

The runtime has a second implementation of its system layer for x86-64 and
AArch64 Windows, selected by `_WIN32` in `runtime/gm_rt.h` and `runtime/gm_rt.c`, built with
MinGW-w64 gcc or clang. It uses the Win32 API directly rather than a POSIX emulation
such as winpthreads, so that programs need no DLL besides the system's (they are also
linked `-static`):

- Threads are `_beginthreadex` threads (the stack size is a reservation, so the
  64 MiB main stack costs address space only); the runtime's lock is an `SRWLOCK`; the
  futex is `WaitOnAddress` / `WakeByAddress*` (`-lsynchronization`); time is
  `QueryPerformanceCounter` and `GetSystemTimePreciseAsFileTime`, and sleeping a
  high-resolution waitable timer; random bytes come from `BCryptGenRandom`.
- Names cross into Win32 as UTF-16: paths, the environment and the arguments (from
  `GetCommandLineW`) are converted from and to UTF-8 at the boundary. Files are C
  runtime descriptors opened with `CreateFileW` (so all sharing modes are allowed,
  deleting an open file included) and `_open_osfhandle` in
  binary mode; the standard streams are switched to binary mode by `gm_run_main`, which
  also sets the console's output code page to UTF-8 when standard output is a console.
  Directories are `FindFirstFileW` searches. Win32 errors map to the `IoError`
  kinds that POSIX errors map to, and any other error is `Other(<Win32 code>)`.
- Sockets are Winsock 2 (`WSAStartup` on first use); `SO_REUSEADDR` is not set on
  listeners, since on Windows it allows taking over a port in use.
- A trap exits with status 134 as elsewhere. `roundeven`, which MinGW's C library
  lacks, is `rint` (`GM_ROUNDEVEN`).
- The C back end passes no `-pthread` and adds `-static -lws2_32 -lsynchronization
  -lshell32 -lbcrypt` (`windows_libs` in `driver/native.gm`); executables get the extension `.exe`.
- Source file names are stored with `/` (`compiler/source/`) so that diagnostics read the
  same on every system. `gamma` itself is cross-compiled on Linux with MinGW-w64
  (`gamma build compiler --target=x86_64-w64-mingw32 -o gamma.exe`, by any `gamma`) and linked
  statically; the platform-dependent parts of the compiler are the
  ones the standard library already has per platform (paths, the temporary and cache
  directories, process creation), the path of the executable, and the C compiler lookup
  (without `CC`, the first of `cc`, `gcc` and `clang` on `PATH`, split at `;`). `CC`,
  `CFLAGS`, `LDFLAGS` and `GAMMA_RUNNER` are split with the rules of the Windows command line,
  where a backslash is literal unless it precedes a double quote (`pkg.split_words`).
  Native builds need a MinGW-w64 `gcc` or `clang`; MSVC's `cl.exe` is not supported.

### WASI

For `wasm32-wasi` (`__wasi__`, `@target.os` `.Wasi`) the runtime keeps its POSIX
layer, as wasi-libc provides it, and replaces what WASI lacks (`GM_WASI` in
`runtime/gm_rt.h`):

- There are no threads: the runtime's lock does nothing, `gm_thread_spawn` fails with
  `ENOTSUP` (which `gm_io_error`, like `ENOSYS`, maps to `IoError.Unsupported`), a futex
  wait sleeps out its timeout, and thread-local storage is a plain global. The entry
  function runs on the module's own stack, 64 MiB, placed first in memory
  (`--stack-first`), whose bounds the linker's `__stack_low` / `__stack_high` give the
  stack checks. `Net` and `Proc` operations fail with `ENOTSUP`. Random bytes come from
  `getentropy`.
- WebAssembly cannot switch stacks, so fiber switches use Binaryen's Asyncify. Every
  context (the entry function's and each fiber's) is resumed by one driver,
  `gm_wasi_drive`, at the bottom of the module's stack: `gm_rt_switch` records the
  target, starts an unwind (Asyncify saves each frame's locals into a buffer at the low
  end of the suspending context's own stack, below its frames) and returns to the driver,
  which sets the stack pointer to the target's stack and calls its entry function with a
  rewind started, which rebuilds its frames and returns from its own `gm_rt_switch`. The
  cost of a switch is therefore proportional to the depth of both stacks. A buffer that
  would reach the frames is reported as a stack overflow.
- The C back end links without optimizing (Clang would otherwise run `wasm-opt` before
  the transformation, and its inlining would move code into the functions Asyncify must
  leave alone), then `cgen/wasi.gm` runs `wasm-opt --asyncify` and the build's
  optimization level over the module. Only a module that imports from `asyncify` is
  transformed; the generated `main` calls `gm_run_main_fibers`, the only function that
  reaches the driver, only when the program uses `with ... on` (`gm_with_go`), so a
  program without fibers keeps its size and speed. Exports (`#export`) are module exports
  (`export_name`); each calls `gm_start` (the constants, once, shared with `main`) and
  runs the function through a trampoline (`gm_xt<k>`, arguments and result in statics)
  given to `GM_RUN_EXPORT`: `gm_run_export_fibers` starts the driver under it unless one
  is already running (a call back from foreign code during `main`), `gm_run_export`
  just calls it.
- Function "addresses" are table indices, so the tag that marks a plain function in a
  function value is the top bit (`GM_PTR_TAG_BIT`) rather than bit 0.
- WASI's `proc_exit` refuses statuses of 126 and above, so a trap reports and then
  executes `unreachable` (`__builtin_trap`); Wasmtime then exits with 134 as a native
  program would, and `gamma` drops the report Wasmtime adds (`strip_wasm_trap_report` in `driver/toolchain.gm`).
  Modules are run with Wasmtime (`driver/toolchain.gm`), the current directory granted,
  the environment inherited and the native stack for WebAssembly frames raised to 256 MiB
  so that the program's own stack overflows first.

### Safe builds (native GIMSO InvisiCaps)

`--mode=safe` is implemented natively in the C back end (`compiler/cgen/safe.gm`)
and runtime (`runtime/rt_safe.c`, enabled by `#define GM_SAFE 1`), using the
GIMSO ("Garbage In, Memory Safety Out") invisible-capability model. It compiles
with any standard C compiler (GCC or Clang) and supports all C back-end targets,
including cross-compilation (`--target`), freestanding objects, WASI, split
compilation, and native fibers. The interpreter treats Safe as Checked. The
semantics are §18.7 of the specification.

- **In-memory layout and lazy `aux` tables.** Every object in memory keeps its
  exact target byte layout (`@size_of`, `@align_of`, and `@offset_of` are
  unchanged). Each allocation is described by a 64-byte `gm_cap` record
  (`gen_flags`, `lo`, `orig_size`, `r_size`, `w_size`, `aux`, `extra`, `uses`)
  stored in a two-level chunk table (lock-free reads; static slab in
  freestanding mode) and addressed by a 64-bit handle `(gen << 28) | idx` that
  retires permanently when its 36-bit generation counter saturates. When a
  pointer is stored into an allocation, a lazily allocated `aux` shadow array
  records the capability handle at the aligned word offset; any non-pointer or
  partial byte write clears overlapping `aux` slots, so forged or partially
  overwritten pointers lose their capabilities.
- **In-flight representation.** Unaddressed pointers travel as `gm_sptr`
  (`{ uintptr_t ptr; uint64_t cap; }`), and pointer-bearing aggregates travel as
  `gm_sb<S>_<A>` (`{ uint8_t b[S]; uint64_t c[W]; }`). Non-pointer scalars and
  pointer-free aggregates keep their plain C representations.
- **Locals.** Only locals whose address is taken (`safe_addressed`) have a
  capability. Its record is part of the frame, linked into the thread's or fiber's
  stack of capabilities. A named local begins and ends with its scope
  (`gm_safe_local_begin`/`end`), so a pointer kept from one iteration of a loop to
  the next, or taken out of a block, traps. LIR's `End`, lowered only in Safe builds,
  marks where the scope ends when no jump leaves it before; `lir/safe.gm`
  finds where jumps leave it and where it begins again. Compiler temporaries end with the innermost loop's iteration, or the frame.
- **Reclamation.** An access is a check followed by a use, and another thread may
  free the memory in between. So freed memory, its shadow and its table slot are
  reused only when every thread has since passed a point where it is in no access
  (quiescent-state-based reclamation, described at the top of `rt_safe.c`). Those
  points are `GM_SAFE_POLL()` at the head of functions and of loops that do more
  than compute, and system and foreign calls, for as long as they last. What such
  a call uses is pinned (`gm_cap.uses`). A local that another thread has used
  waits for the other threads before its frame goes away. Table slots are kept in
  linked lists of 512 per thread, which pass between threads and the global list as a
  whole, so the global lock is rarely taken and never held for long.
- **Views.** A function keeps what the check of a pointer found (`gm_safe_view`: the
  capability and its bounds) in local variables for the pointers it uses repeatedly
  (`cgen/safe_views.gm`). An access within the bounds of the view needs no look at the
  record (`gm_safe_view_load_*`, `_store_*`); any other opens the view again in a slow
  path (`GM_SAFE_COLD`). Views are only right between two points of reclamation, so
  `GM_SAFE_FORGET` clears them at polls, calls, waits and the ends of locals, and the
  compiler makes them only in stretches of code without those.
- **Pieces of a block.** An arena's allocations are pieces of its chunks
  (`gm_safe_heap_part`), each with a table slot of its own that is linked into the
  chunk's (`gm_cap.parts`). They end one by one, all together when the arena is reset
  (`gm_safe_heap_parts_end`), or with the block.
- **Small objects.** A block of 8 to 64 bytes has room for its shadow in the same
  `malloc` block (`gm_safe_room`), so storing a pointer in it allocates nothing.
- **Fibers.** Each fiber has its own stack of capabilities, switched with it
  (`gm_with_go`, `gm_fiber_finish`, `gm_with_end`). It runs on memory of the
  runtime's, since the program can write to the buffer it gave. A continuation is a
  number that is looked up, not a pointer. Freestanding targets have no memory to
  give, so the fiber runs on the program's buffer, whose capability is lent out
  (`GM_CAP_LENT`) until the fiber ends.
- **Pointer atomics** go through a striped spinlock table, so `(ptr, cap)` never
  tears.
- **Function pointers.** Function capabilities carry a 64-bit hash of the Safe
  signature, checked on indirect calls (`gm_safe_check_fn`), and grant no access to
  data. The address in memory is that of a wrapper with the C ABI, so C can call a
  function pointer it finds anywhere; Gamma calls the entry in `gm_cap.uses`. A
  function pointer that comes from C is called with the C ABI through a thunk
  (`safe_c_pointer_call`).
- **C.** `safe_c_call` checks that pointers are live and pins their objects for the
  call (`gm_safe_ffi_begin`/`sync`/`end`). An object whose address C may have seen
  is entered in an ordered tree (`gm_safe_expose`), where `gm_safe_from_c` finds the
  object that a pointer from C points into. On 64-bit Linux, macOS and Windows
  (`GM_SAFE_C_HEAP`), `rt_safe_heap.c` also sees the blocks that C allocates and marks
  the start and end of every block in a map with two bits for each 16 bytes of addresses.
  The first pointer from C into such a block gives it a capability, and `free` or a
  `realloc` of it ends that. How it sees them: with an ELF libc it defines `malloc`, `free`
  and their relatives, weakly (glibc's own win in a static program, and then C's blocks are
  not seen: `gm_ch_ours`); on macOS it puts a malloc zone of its own first; on Windows its
  definitions count for the code linked into the program, and since a DLL may free such a
  block unseen, a block is checked against the heap before its bounds are used
  (`gm_safe_c_current`). What is below, and what the runtime and Gamma's heap call, is
  `GM_LIBC` in `rt_c_heap.c`: glibc's `__libc_malloc`, the zone that was first on macOS, the
  C library's DLL on Windows, and with musl, which gives a program no way to its own, a small
  allocator. Any other address from C gets the one capability of C's memory
  (`GM_SAFE_FOREIGN_CAP`), which has no bounds, and so do all with AddressSanitizer,
  whose `malloc` must stay in place. After the
  call the pointers that C may have changed are compared with a copy made before it.
- **Freestanding.** The capability table is static: the program's statics, whose
  number the compiler writes (`GM_SAFE_STATICS`), and `GM_SAFE_LOCALS` (256) more
  for locals. Shadows come from a static pool of `GM_SAFE_SHADOW_WORDS`. Running out
  of either traps.
- **Diagnostics.** Safe memory errors trap through `gm_trap` with a descriptive
  reason, the offending address/bounds, the Gamma source location
  (`file:line:col`), and exit status 134.

## The native back end

The native back end (`compiler/native/`, for x86-64 and AArch64 Linux, macOS and Windows, and for WASI) goes from LIR to an ELF,
Mach-O, COFF or WebAssembly object file without a C compiler. It builds what asks for it (`--backend=native`), and Debug builds for
x86-64 Linux that name no back end (`prefers_native` in `driver/machine.gm`); if a program of those needs something
it does not have, `generate_program` goes on with the C back end. `driver/machine.gm` links the object with the runtime by the
system's `cc`; the runtime is the same C as ever (`gm_rt.c`, with `rt_native.c` after it),
compiled once for each mode and set of flags and kept in the cache directory. What the back
end does not do yet is foreign functions and pointers with `#callconv(.Win64)`, and other targets.

The compiler's own form of a function (`ir.gm`) is a control-flow graph of basic blocks over
values that are each written once (SSA), with phis at joins. An integer in a register is
always extended to 64 bits as its Gamma type says, so a comparison or a conversion to a wider
type needs no instruction; integers over 64 bits are two words in memory.

| Files | Contents |
| --- | --- |
| `ir.gm`, `cfg.gm`, `dump.gm` | the instructions; predecessors, dominators and block order; functions as text, and the check of their form |
| `data.gm` | the symbols and static data of the object file |
| `lower.gm`, `lower_fn.gm`, `lower_inst.gm`, `lower_with.gm`, `lower_arith.gm`, `lower_builtin.gm`, `lower_type.gm`, `lower_const.gm`, `lower_main.gm` | LIR to the graph: functions, the C calling convention of foreign code, handlers and unwinding, checked arithmetic, builtins, type descriptors, constants, the program's entry and the order of the passes |
| `lower_simd.gm`, `lower_vector.gm` | operations of `#simd` types: on whole SSE2 registers where the instruction set has them, or else lane by lane |
| `lower_safe.gm`, `lower_access.gm` | Safe builds: capabilities, the objects of the program and calls of C; the checks of accesses |
| `lower_asm.gm` | `@asm`: a C function around the same statement in GNU C, since the template and the constraints are the C compiler's to understand |
| `sroa.gm` | stack slots to values |
| `opt.gm` | the simplifications: constants, algebra, common subexpressions, loads whose value is known, branches that are decided, division by constants, vector operations |
| `inline.gm` | the functions in the order callees first; copying small ones into their callers; dropping what nothing names any more |
| `spec.gm` | copies of functions for the function values that a call gives them |
| `flow.gm`, `clone.gm` | the loops of a function, and the changes to its flow: branches whose outcome is known on one way in, loops tested at their end; copies of blocks and what joins their values again |
| `licm.gm` | what is the same in every round of a loop goes before it; loops that start at an address the processor likes |
| `carry.gm` | elements that the next round of a loop reads again stay in registers |
| `vectorize.gm`, `round.gm` | loops over arrays on whole vector registers; a round of such a loop, with its branches, as one list of operations |
| `switch.gm` | chains of comparisons with constants to a jump table, a set of bits or a binary search |
| `tail.gm` | calls of the function itself in tail position to loops, also where its result is added to something |
| `narrow.gm` | which bits of each value something reads |
| `isel.gm` | addressing modes, immediate operands, compare-and-branch, large and aligned stack slots, the final order of the blocks |
| `cpu.gm` | what each processor has: its registers, and what the calling convention does with each |
| `regalloc.gm` | registers |
| `emit.gm`, `emit_x64.gm`, `emit_a64.gm` | the frame, the moves between places and the calls; the prologue and the instructions of each processor |
| `asm.gm`, `asm_x64.gm`, `asm_a64.gm` | jumps and references to symbols; the encoders |
| `object.gm`, `elf.gm`, `macho.gm`, `coff.gm` | the object file: what goes in which section and what is left to the linker, and its form on Linux, on macOS and on Windows, there with the unwind information |
| `dwarf.gm` | debug information (`-g`); for WebAssembly, `wasm.gm` puts it in custom sections |
| `layout.gm` | the layouts of the runtime's structs that code reads and writes, for pointers of 64 and of 32 bits |
| `emit_wasm.gm`, `wasm.gm`, `runtime_types.gm` | WebAssembly: a function's body, the object file, and the types of the runtime's functions |

Lowering is simple-minded: every local, temporary and aggregate gets a stack slot. Then
`split_slots` turns each slot whose address does not escape into one value for each part
that is read or written, which removes nearly all of them, structs, slices and optionals
included. Functions are simplified callees first, so that a caller takes in the finished
body of a small callee (`worth` in `inline.gm` has the limits), and its slots and constants
meet the caller's in the next round. Debug builds do not inline, since their backtraces show
a frame for each function.

A function that is given a function value, such as `sort_by`, calls what it cannot know. Where a
caller passes a value whose code is known, in Checked and Fast builds `spec.gm` makes a copy of
the function for that code, in which inlining then finds an ordinary call. What a copy knows
(`KnownCode`) is that a certain word of memory reached from a parameter holds a certain
function; it may be in the function value itself, or in its context, where a closure keeps the
function values that it captured. Copies of recursive functions pass on what they know, and calls
that know the same share one. The copies have a budget: a share of the program's size
(`SPEC_PART`), so that they cannot double it.

After the last round of inlining come the passes for loops (`improve_flow` in `lower_main.gm`),
in an order that each needs: branches first, then `hoist`, the vectors, and loads carried to the
next round. `vectorize` leaves the loop as it is and puts a second one before it that does as many
whole vectors as fit. `round.gm` turns the branches of the body into conditions, so a round is one
list of operations: a store on a condition keeps the old elements in the other lanes, a sum adds
zeros there, and a way out of the loop is a condition too.

What `vectorize` cannot prove it tests. Before the new loop: that stores do not overlap what other
accesses read, that every index of those rounds is in bounds and does not wrap around, and that a
checked sum of narrow elements has room for all of them. Inside it, in all lanes together: that no
checked operation overflows, and that no round leaves the loop. The new loop computes everything
before it stores anything, so when a lane fails, the old loop starts again with the first round of
those lanes, and a trap comes after exactly the stores that came before it. Two rules keep the new
loop from touching memory that the program does not:

- An element is stored on a condition only if every round reads it. Writing the old value back
  would otherwise be a race with another thread, or fault in memory that is only for reading; where
  no lane is stored, nothing is written.
- A loop that is left early (a search) reads whole vectors only within one page (`PAGE`) of an
  element that it reads anyway. From the second time on, the first array is read from addresses
  that are multiples of the vectors' size; for the others the loop tests each time.

Lanes are as narrow as the results allow (`want`, `range_of`); counts and sums that are wider than
the elements are added up in lanes of 64 bits. Sums of floating-point numbers stay scalar, since
their order matters.

In optimized builds a perform calls the clause directly where the handler is known while
lowering (`handler_of`): in the body of the `with` that installs it, and in clones of the
functions called there, as in the C back end. Clones are made only of functions that perform
the effect themselves or are small and at most two calls away from one that does
(`performs_soon` in `lir/spec.gm`): a clone of everything that allocates would make the
compiler's own code half as large again and no faster.

Instruction selection finds the pairs of operations that the processor does in one: the two
halves of a product, a quotient and its remainder, and an addition or subtraction with the
comparison that computes its carry. The second result is a `Res2`, as the second word that a
call returns is.

Registers are given out by a linear scan over live intervals with holes, which splits an
interval where a register is not free for all of it (Wimmer and Mössenböck's algorithm,
working on SSA form as Wimmer and Franz describe). A value that is not always in a register is stored
once, where it is made. Blocks marked cold (traps, `else` of a failed check, code after
`#cold` calls) count little when it chooses what to spill, and go to the end of the function;
each trap is a call in a stub there, whose arguments name its site.

The two processors share all of this, up to the emitter. The passes ask `Fn.arch` where the
machines differ. On x86-64, `isel.gm` keeps a constant or a load as an operand of the
instruction that uses it, and an instruction writes over its first operand. AArch64 has three
operands, no instruction that computes from memory, and constants of a few forms (`bitmask` in
`asm_a64.gm` has the one for logic), so there `isel.gm` puts the others in registers, and makes
`madd`, `msub` and shifted operands instead. Division there traps by a comparison of its own,
since the instruction does not. Atomics are loops of exclusive loads and stores, which every
ARMv8 processor has. The operations of `#simd` types keep the names of SSE2 in the graph, and
`emit_a64.gm` has the NEON instructions for each. A conditional jump reaches 1 MiB, so a
function whose code is larger is emitted once more with jumps around branches (`far`).

Values are represented, laid out and passed as in the C back end where the runtime or foreign
code sees them: type descriptors, evidence frames, fibers' entry functions, `#export` and
`foreign` functions with the convention of the system (System V, that of Windows, or AAPCS64: `place_c` in `lower_fn.gm`). Between
Gamma functions an aggregate goes by address. `rt_native.c` asserts the layout of each struct
that generated code touches.

On x86-64 Windows the functions of Gamma follow the system's convention like those of C, since both
call each other (`WIN64_CPU` in `cpu.gm`):

- An argument's position gives its register, integer or vector, so there are four in all, and the
  caller leaves 32 bytes free above the return address (`shadow`). A frame keeps this space
  for all its calls; since there is no red zone, the emitter also uses it as scratch memory.
- A struct whose size is not 1, 2, 4 or 8 goes by address, also as a result. That includes the
  pairs of words that the runtime takes and returns (`call_two_rt` in `lower.gm`).
- The callee saves `rsi`, `rdi` and `xmm6` to `xmm15` too.
- `.pdata` and `.xdata` tell the system how to find the caller of each function (`write_unwind` in
  `coff.gm`), from what the prologue recorded (`unwinds` in `emit.gm`). Debuggers and
  exception handlers in C code need this. A frame of a page or more touches its pages in order through `___chkstk_ms`.
- A thread-local variable is at a fixed distance from the thread's block for the program, the
  first in the array at `gs:0x58`. MinGW's GCC reaches its own thread-locals through a call
  (`__emutls_get_address`) that machine code cannot share, so in GCC builds the runtime puts the few
  that native code reads in the section `.tls$` itself (`GM_TLS_VAR` in `gm_rt.h`). That the
  program's block is the first is checked as it starts (`gm_nt_main`).

On AArch64 Windows, calls are as on Linux and fewer things differ:

- A function of C with variadic arguments takes all of its arguments, floats too, in the integer
  registers and then on the stack, by the word (`word_args` in `lower_fn.gm`).
- `x18` belongs to the system; the array of thread-local blocks is at 0x58 from it.
- In `.xdata` every instruction of a prologue has a code, and so does every one of an epilogue, whose
  places are listed (`write_unwind_a64`). There are codes only for some ways to save registers: a
  pair must be of neighbors, and a lone return address at most 504 bytes from the stack pointer. The
  code for failed checks of a function that saves nothing has an entry of its own, since only there
  the return address is on the stack (`Emitter.failing`).
- `__chkstk` touches the pages of a large frame, whose size it takes in `x15`.
- An address in an object file has room for an addend of 1 MiB (`address_a64`), so relocations name
  symbols instead of places in sections.

WebAssembly has no registers and no jumps, so it leaves the common path after `opt.gm`:
`prepare_wasm` takes the place of `isel.gm`, and `emit_wasm.gm` that of the register allocator and
the emitter.

- An integer is 64 bits wide in a variable as everywhere in the graph, and pointers and `usize`
  are 32 bits wide in memory (`Layout.word`). An address is cut to 32 bits where it is used.
- Loops use vectors as elsewhere (`vectorize.gm`), with the instructions of `simd128`; the module
  names that feature. An index that is computed is cut to 32 bits. Where the cut could only change an index
  that wraps around, a test before the new loop makes sure that none does (`note_straight`), and where the
  sum is only an address, the cut does not matter.
- A value that is read once is computed where it is read, if nothing between the two changes
  what it reads (`choose_trees`); the others share variables by a linear scan (`choose_homes`).
- Branches become nested blocks and loops along the dominator tree (`structured`). A loop with
  two entries has no such form; `dispatch` puts the blocks of its function in one loop around a
  table.
- A module traps, or is not valid, if a function is called with another type than it has, so each
  symbol of one has a type (`Sym.sig`). Functions of Gamma take all integers as 64 bits and return a second word in
  the global variable `gm_second`; those of C follow clang's convention (`c_passing`).
- The number of a function in the table takes the place of its address, and its top bit marks a
  plain function (`fn_mark`). The linker cannot set that bit in static data, so the runtime does
  as the program starts, at the places in `gm_nt_marks`.
- Fibers and `#export` work as in the C back end ([above](#the-c-back-end)): `choose_driver` has the
  runtime's fiber driver run the program only if it switches, and `lower_exports` makes the
  trampolines.

On macOS, x86-64 code is as on Linux but for the object file and thread-local variables; on AArch64
Apple's rules for calls of C differ from the standard ones:

- Arguments on the stack take only the space they need, at the alignment of their types
  (`CPlace.Packed`); the words of the stack are made in memory first and passed from there.
- Variadic arguments are always on the stack, in 8 bytes each. A 128-bit integer may start at any
  register.
- A thread-local variable is found by calling a function that its description in memory names
  (`tls_addr` in `emit_a64.gm`, `tlv_addr` in `emit_x64.gm`). That function keeps nearly every
  register, so the call is made in place, unknown to the register allocator.
- Relocations of Mach-O name symbols, so all data that code refers to has one; those that start
  with `l` do not stay in the executable. The names of functions are unique in the file, because
  `dsymutil`, which gathers the debug information of a build with `-g`, finds them by name.

Safe builds use the runtime of the C back end's ([above](#safe-builds-native-gimso-invisicaps)),
with the same objects, shadows and messages. While a function is lowered, each address has a
*side* (`Side` in `lower_safe.gm`), which says what its memory is: nothing the program can point
to; a value in flight, whose words have their capabilities a fixed distance after them; or
memory behind a pointer, with the pointer's capability. The functions that load, store and copy
look at the side, so the rest of the lowering does not know about capabilities, and an address
whose side was lost has none and traps, rather than going unchecked. A pointer is passed and
returned as two words. `sroa.gm` splits a value in flight like any other slot. A capability has 64 bits;
where a word has 32 (WASI), a value in flight has the low halves of all its capabilities after it and
then the high halves, so that each half too is at one distance from its word. The capabilities of
static data are constants in the code (`static_cap`), which the runtime compares with those it
gives out when the program starts.

An access checks its object inline (`reach` in `lower_access.gm`): the generation and flags in the
record, the bounds, and for a local, that it is this thread's. Whatever is unusual goes to the
runtime's own check, in cold code, which traps or does the access. In code that frees nothing
(`lir.quiet`) what was read of the record is kept in a view, a stack slot that `sroa.gm` turns into
values, so accesses to one object in a loop read its record once; and accesses to the fields
behind one pointer share the check of the whole. Accesses that name a variable need no check, only the
upkeep of its shadow.

With `-g`, lowering puts a `Line` instruction where the place in the source changes. It does
nothing but become a row of the line table, so optimized builds have lines too, also those of
functions copied into others. A Debug build keeps every local in the function's frame, one stack
slot that no pass touches (`Slot.pinned`), at the place that `.debug_info` gives. The types there
have their Gamma names, and members and enumerators have the names that the views of the C back
end give them, so both share the debugger scripts. A nested function finds the locals around it
as compiled code does, from the frame that its environment points to.

A program can have more functions than fit in memory at every stage, so the work for each
function happens in an arena that is emptied after it, and only the result is kept: the body,
then the simplified body, then the code (`generate` in `lower_main.gm`). Tables that last longer,
such as those of symbols and types, copy what they keep into their own allocator.

One pass over the finished functions of a program writes the object: the code in one section, each
table and constant once, and relocations against sections, which are what a linker handles
fastest.

What the design leaves out on purpose: a loop optimizer and a vectorizer (`#simd` is how a
program asks for vectors), alias analysis beyond stack slots and constant data, and
instruction scheduling. The programs of the Benchmarks Game take as long as with
Clang's `-O3` on the C back end's code (the geometric mean of the ten, with SSE2 in both), and
build in an eighth of the time. The compiler itself builds in 7 s of processor time instead of
285 s with Clang, and that build checks the compiler 1.2 to 1.3 times as slowly.

Much of the plan follows FTLC, a C and C++ compiler built for speed whose documentation
describes its design (<https://github.com/rysana-os/ftlc>): a single linear scan with splitting instead
of a graph-coloring allocator, passes that visit each function a fixed number of times, an
own encoder and object writer, and a runtime compiled ahead of time.

## Tests and benchmarks

`test "name" { … }` and `bench "name" { … }` are one syntax-tree item (with a `bench` flag)
and are collected only when tests are enabled (`gamma test`, `gamma bench`, `gamma lint`, the
language server). `check/tests.gm` turns each body into a function whose error type is
inferred from its first `try`, and wraps it in an entry function that calls a runner of the
core prelude: `run_test` (tracking allocator, test handlers, leak check) for a test,
`run_bench` for a benchmark. A benchmark's entry is wrapped like `main`, so it runs under the
system handlers. `run_bench` finds the number of runs per sample by growing batches, takes 20
timed samples with the `Clock` effect, and prints one line, `gamma-bench: <runs> <ns> <ns> …`,
that `compiler/testing/` turns into the report (the benchmark's own output precedes it).
`@black_box` is the identity in the interpreter, and in C an empty `asm` statement that may
change the value (integers and booleans; other types: a round trip through a
`volatile` pointer).

`gamma test` and `gamma bench` (`compiler/testing/`) check the program as a library with its
tests (the modules of the root's package that it imports; all of them with `--all`), compile
the chosen tests into one executable whose `main` runs the test given by its first argument,
and run it once per test with captured output. With `--backend=interp` there is no
executable: each test is interpreted (`driver.run_interp_entry`) in a process of its own, so
traps, exits and `--timeout` work as for an executable. On Linux (glibc) that process is a
copy of `gamma` made by `fork` (the runtime's `gm_proc_fork`), in which the program is
checked and lowered already; the copy runs the test and ends with its status. Worker threads
have small stacks, so they ask the main thread to fork, and the test runs on its stack.
Elsewhere (macOS, where a forked copy of a threaded process can find its locks held by a
thread it lacks, and Windows) each test runs in a `gamma` started with the same command
line plus the hidden option `--run-test=j`, which checks the program again and interprets
the `j`th selected test. The tests that reach foreign code or assembly (`driver.needs_native`) are
compiled into one executable of their own and run natively, in their place in the report. `run.gm`
selects the cases (`--filter`), runs them, on `--jobs` threads that only start processes, and
prints the results in order; a test passes if its exit status is 0, and a trap's message and
location reach the report from standard error. A test that exceeds `--timeout` is killed by a
watching thread, which cannot reach processes the test started or a test that closed its
output and then ran on. A benchmark builds in Fast mode unless `--mode` is given.

Coverage (`--coverage`, `coverage.gm`) is a rewrite of the checked program: before each
statement, and before the value of each block, of the functions of the package that are not
tests, it inserts a `Cover(n)` builtin, where `n` numbers a source line. The C back end
compiles the builtin to `GM_COVER(n)`, an atomic increment of a counter array that the test
executable's `main` allocates (`gm_cover_init`); at exit the runtime writes the counters, one
per line, to the file named by the executable's second argument (after the index of the
test), and the runner, which starts one process per test, adds up the files of all tests. The
instrumentation runs after every function the executable needs has a body, so the instances
of generic functions are counted too. Nothing is inserted, and nothing slows down, without
the option.

## Tools

### Formatter

`gamma fmt` (`compiler/fmt/`, style in [`fmt.md`](fmt.md)) gives every syntax tree one text. It
parses the source, and then works in two halves on the tokens, which unlike the tree have the
comments and the spelling of literals:

- **A walk over the syntax** (`syntax.gm` for declarations and statements, `expr.gm` for
  expressions, types and lists) follows the grammar, without errors to handle, and writes a list
  of operations with the state in `build.gm`: tokens, possible line breaks, indentation, and
  *groups* whose line breaks are taken together. `classify.gm` says which tokens are written
  tight against their neighbours, `merge.gm` which would lex differently if joined. The walk
  leaves out and adds the optional separators, and attaches comments.
- **The printer** (`print.gm`) goes over the operations once. A group is on one line if it fits in
  100 columns up to the next possible line break after it. Otherwise it breaks all its lines,
  or, by its policy, only if that helps, or leaves breaking to the groups inside it. Comments at
  the ends of lines and blank lines around long declarations are settled afterwards.

The walk never looks at where the source breaks its lines, except for blank lines and whether a
comment has its own line. `fmt.gm` parses the result again and refuses to write one whose tokens
(apart from separators), tree or comments differ from the source. Files with syntax errors are
not formatted. Directories are walked in name order, skipping hidden directories and a
package's `target`.

### API documentation

`gamma doc` (`compiler/doc/`) works on the syntax tree only, so a module needs to parse but
not to type-check. `collect.gm` reads the `pub` declarations of a module (a directory or a
file), copies each signature from the source text between the spans the parser recorded, and
attaches its `///` comments and the `//!` comments at the top of the module's files.
`markdown.gm` and `html.gm` render a module and the index of a set of modules, and
`md_html.gm` is the small Markdown renderer for doc comments (everything is escaped);
`brief.gm` renders `--brief`, the signatures alone, each after the first sentence of its doc
comment, a listing that costs a reader (or an agent's context) about half the page. The
output depends only on the sources, never on the machine or the time, so the standard library
reference in `docs/std/` is checked in and a test of the harness fails when it is stale. A
module with syntax errors is reported with the diagnostics of `gamma check`, and the command
fails.

### Lint and fix

The lint rules are split by what they need. Rules that walk the syntax tree are in
`compiler/lint/syntax.gm`; they walk the tokens and trees the loader made when it read the
program (it keeps them when `Loader.parsed` is set), not a second parse of the files.
The rules preferring the short forms (`needless-return`, `prefer-arrow`, `prefer-or-and`,
`prefer-typed-constant`) are in `style.gm`; `prefer-arrow` and `prefer-or-and` report only an
`if` whose value is used, which the walk tells from a statement by `Walk.stmt_at`, the start
of the expression statement being walked.
Rules that read the checked program are in `checked.gm` (unused
locals and declarations, variables that never change, comparisons with a known result; and,
from `check.possible_dead_values`, the `stale-element-pointer`, `missing-invalidates` and
`missing-tied` rules), and `copy.gm` (the `mutated-copy` rule: locals holding a copy of a list or map that are
changed as if they were the original). Addresses of locals
kept where they outlive the local are a compile error where certain (§15.1,
`check/dangling.gm`) and the `dangling-address` lint where likely; uses of pointers certainly
freed or past their local's scope, or used after a call declared `#invalidates`, are compile
errors as well (§15.6, §15.7, `check/dead.gm`). The table of rules is `LINT_RULES`
(`load/manifest.gm`, which checks the `[lint]` table against it); `lint.gm` holds their levels
(defaults, the `[lint]` table of `gamma.toml`, the command line, `#allow`) and the diagnostics.
Each finding is a warning whose `code` is the rule's name, with a fix where one is safe. Linting
checks the program with its tests (as `gamma test` would), and, in a package, with the other
modules of the package.

`compiler/lint/command.gm` is the `gamma lint` command line, with `--fix`: it reuses `gamma fix`'s
planning (`compiler/fix/`) in rounds and, when a round of fixes breaks the program, undoes it
and retries the fixes one at a time, leaving out the ones that break it. Both only edit the
package's own files, never the standard library.

### REPL

`gamma repl` (`compiler/repl/`) has no incremental compilation or persistent interpreter
state to build on: locals die when `main` returns. Each input is therefore checked as part of
a complete program synthesized from the session's state, in an arena of its own that is
released afterwards, and run in the interpreter:

| Part of the file | Content |
| --- | --- |
| helpers | `__repl_type`, which names the type an expression gets by default (`1 + 2`) |
| declarations | the source text of each earlier top-level item, and for a declaration input the new text |
| `main` | the kept statements, the replay marker, then the new input |

- `report.gm` turns the output into what the user typed: diagnostics relative to the input,
  trap reports, and the filter that hides the output of replayed statements.
- `input.gm` classifies text by parsing it twice, as top-level items and as the body of a
  function. `x := e` parses as an item but is not a declaration, so it is read as a
  statement. Items that are plain `name :: value` bindings are tried as constants first and as
  local variables if that fails. An unfinished input asks for more lines.
- `main` returns `IoError!()` so `try` works on the standard library's I/O.
- An expression statement is tried as written (it must have type `()`), then as
  `__repl_v := e` followed by `print("{}\n", __repl_v)`.
- Variables are replayed before the new input, with the output of `Out` and `Err` hidden until
  a marker string. A statement is kept if it checks with the effect set `Alloc` and the kept
  statements before it, which separates repeatable statements from those with visible
  effects. A variable defined from an effectful expression is kept anyway, and flagged.
- Redefining a variable renames the new one (`x__2`) and rewrites later inputs at the token
  level (identifiers after `.` or before `:` are left alone).

### Language server

`gamma lsp` serves the Language Server Protocol over standard input and output; users are
pointed to [`lsp.md`](lsp.md). This section is about how it works.

| File | Responsibility |
| --- | --- |
| `compiler/lsp/transport.gm` | JSON-RPC messages with `Content-Length` framing, and the thread that reads them |
| `compiler/lsp/json.gm` | building and reading JSON values |
| `compiler/lsp/position.gm` | byte offsets to and from LSP positions (UTF-16 units, or bytes when the client offers UTF-8) |
| `compiler/lsp/analysis.gm` | one run of the compiler over a module, and its diagnostics as LSP diagnostics |
| `compiler/lsp/features.gm` | hover, definition, completion, signature help and symbols, as JSON |
| `compiler/lsp/refs.gm` | find references and rename across the modules of a package |
| `compiler/lsp/workspace.gm` | the modules of a package, and a cache of what was learned from checking each |
| `compiler/lsp/server.gm` | open documents, when to analyze, and request dispatch |
| `compiler/lsp/supervisor.gm` | runs the server in a child process and restarts it after a crash |
| `compiler/ide/` | the index that the requests are answered from, built from a checked program |

A second thread only reads messages and queues them. The main loop handles a message, and
checks the open modules when the queue is empty, so a burst of edits costs one run. A request
that needs a current answer checks first. Each analysis allocates from an arena that is freed
when the analysis is replaced.

**Analysis.** A module is a directory (spec §3.1), so each run checks the whole directory that
contains an open document. The loader's overlays map paths to the text of open documents, so
importers see unsaved buffers of the modules they import. An edit marks stale every analysis
that read a file of the edited directory; the next idle moment re-checks them. The run is the
same as for `gamma test` (so `main` is not required), with `keep_going` set so that syntax
errors do not stop it. Diagnostics are published for every open document of the directory and
for every other file that has diagnostics. Files that had diagnostics before and have none now
get an empty list. A diagnostic without a location goes to line 0 of the first open document.
Labels become `relatedInformation`; the explanations that a diagnostic carries are appended to
its message.

**Crashes.** A trap cannot be caught in the process that traps, so `gamma lsp` is a
supervisor: it runs the server as `gamma lsp --worker` and passes messages through,
keeping the `initialize` request and the notifications that carry the session's state
(`initialized`, configuration and workspace-folder changes, and per document its `didOpen`
and its last full-text `didChange`; `didClose` drops the document's). If the child ends
without an `exit`, the supervisor shows the trap's reason (`window/showMessage`, with the
whole standard error in `window/logMessage`), answers the requests the child had not
answered with `InternalError`, starts a new child and replays what it kept, dropping the
answer to the replayed `initialize`. A child that crashes before the client sent anything
new would crash again on the same state, so the next one starts with the next client
message instead. `GAMMA_LSP_DEBUG_TRAP` makes the request `gamma/debugTrap` trap, for the
tests.

**The index** (`compiler/ide/`) reads the state of a finished run and adds no code to the
checking passes, so ordinary compilation is unaffected.

- `facts.gm` walks the typed IR of every function of the module (not the instances of
  generics, and not the core library). It records the type of each expression by span, the
  function each call resolves to, the declared locals, and a reference from each use of a local
  to its declaration. Where several expressions share a span, the innermost one is the first.
- `walk.gm` and `items.gm` re-parse the files of the module and walk the syntax tree with
  their own lexical scopes. They resolve a name to a local, or to a declaration of the module,
  its imports or the universe scope. A field, method, variant, operation or named argument is
  resolved through the type of the expression before the `.` or of the call, which comes from
  the facts. The walk records references, the hover text of each declared name, the locals
  visible at each offset (name, type and the byte range where it is visible), and the outline
  of each file.
- `info.gm` describes declarations: a function signature printed from the checked signature
  (with effects), the source text of a type, the members that `.` offers for a type (fields,
  then the functions of the type's module that take it as their first parameter) and for a
  module (its `pub` names).

A declared name is found at a position through the references that point to it, and also
through the outline, the local scopes and the hover table, so that a declaration that is not
used in its own module (the usual case for the `pub` names of a library) can still be asked
about. `print` and the other builtin functions are not declared in any source, so they have no
location.

**Syntax errors.** The parser recovers at separators: after an error it skips to the next
`;`, or the next `,` of the list it is in, passing over balanced brackets and stopping
before a closing bracket that matches none it passed (`recover_from` in `parse/parser.gm`), so
a statement that does not parse becomes an error expression and the rest of the function is
checked. What it cannot do is notice that a block is unclosed: a missing `}` or `)` makes
every later declaration part of the open construct. In the editor path a file whose lexing had
errors is lexed again with `lex_recovering`, which closes all open brackets, reporting each as
unclosed, wherever a line starts in the first column with `name ::`, `pub`, `handler`,
`test "…"` or an attribute. Gamma code is formatted with declarations in the first column and
nothing else is, and the second pass runs only if the text already has errors, so well-formed
text, and ordinary compilation, are unaffected.

**References and rename.** References across modules need the analyses of modules other than
the open one. `workspace.gm` finds the module directories under the package root and the roots
of its path dependencies, and analyzes one, keeping its references as (file path, offsets)
pairs for uses in its own files, the text of its files, its local scopes, and for each
declared name the names declared next to it. An entry is valid while a hash of the files that
the analysis read (the list of `.gm` files of each directory and their contents, buffers
instead of disk) is unchanged. Only directories whose files contain the name are analyzed.
Locals and parameters are searched in the open module alone.

Rename finds the declaration and its uses this way, then refuses if the target is in the core
or standard library or outside the package root, if the new name is not an identifier, is a
keyword or names a builtin type, if a sibling declaration or an overlapping local scope has
the name, or if a local named so is visible at one of the uses. The edits are the exact name
ranges, narrowed from the recorded span when it covers more than the name (as `a.name` may).

**Completion.** Names come from the locals visible at the cursor, the declarations of the
module and the universe scope. Members after `.` come from the index of the current text when
it has the receiver. Typing `x.` usually leaves text that does not check. The server then
takes out the dot and what was typed after it, checks the module again with that text, and
looks up the receiver by its byte range, which the edit did not move.

**Limitations.**

- A name in a part of the file that is not taken by a top-level `when` is not resolved.
- Tuple element names and the members of builtin types are not references; the builtin
  methods of numbers and slices are listed by name only.
- Completion after `.` re-checks the module when the current text has no receiver for the
  dot, which is as slow as an edit.
- The layout heuristic of syntax-error recovery assumes declarations start in the first column
  and nothing else does; an unclosed bracket in a file that is not so formatted still
  swallows the rest of its construct.
- Rename does not check for a clash between the new name and a name in an importing module's
  own scope beyond the locals at the uses.
- Symbolic links are not resolved when paths are compared, and the response to each request is
  not freed, so the process grows slowly. On Windows, where output cannot be written
  unbuffered through `/dev/stdout`, responses can be held back until the buffer fills.

## Installation layout

A release archive is an installation prefix: `bin/gamma` (`bin/gamma.exe` on Windows),
`lib/gamma/std/`, `lib/gamma/core/`, `lib/gamma/runtime/` (`gm_rt.c`, `gm_rt.h`, `rt_*.c` and the
debugger scripts) and `lib/gamma/doc/` (the specification and the primer). `gamma` needs no
environment variables to find them: `compiler/load/exe.gm` asks the system for the path of the
running executable (`/proc/self/exe` on Linux, `_NSGetExecutablePath` and `realpath` on macOS,
`GetModuleFileNameW` on Windows) instead of trusting `argv[0]`, which is only a name when the
program is started through `PATH`. The standard library is then `../lib/gamma/std` from the
executable's directory, the core library beside it, and the runtime `runtime` beside that (in a
repository checkout, where there is none, two levels above `std`). `$GAMMA_STD`, `$GAMMA_CORE` and
`$GAMMA_RUNTIME` override each (`compiler/load/roots.gm`). A native build also needs a C compiler
on the machine, as everywhere. Packaging and installation are described in
[`contributing.md`](contributing.md#releases).

## Conventions

- **Memory.** A compilation allocates from an arena that is released at the end, so the
  compiler's data structures do not free their parts one by one. An allocation failure traps
  (`x!` on the result): a compiler that runs out of memory has nothing better to do.
- **Errors are diagnostics.** Problems in the input are reported to a `diag.Diagnostics` and
  the stage goes on; only a failure of the environment (an unreadable file) is an error value.
- **No dependencies** beyond the standard library.
- **Structure.** Each module of the compiler keeps one concern, and the comments say why.
  Where Gamma has a better way to say a thing (`try` for early return, `defer` to restore
  parser state), the code uses it, and the [guide](guide/README.md) describes these patterns.
- Sources are formatted with `gamma fmt compiler`; a test checks it.
