# The Gamma Language Specification

Gamma is a systems programming language intended to replace C: C in which everything a function depends on appears in its signature, with algebraic effects carrying the context that C leaves implicit — allocation, I/O, iteration, early exit and coroutines.

This specification is self-contained. Chapters 1–23 and Appendices A–B are normative; [Appendix C](#appendix-c-design-rationale) explains the reasoning behind the design, and [Appendix D](#appendix-d-implementation-notes) sketches the intended implementation.

| § | Chapter |
| --- | --- |
| 1 | [Introduction](#1-introduction): the idea, the principles and a first program; notation, terms, build modes |
| 2 | [Lexical structure](#2-lexical-structure) |
| 3 | [Programs, modules and top-level declarations](#3-programs-modules-and-top-level-declarations) |
| 4 | [Bindings, scopes and mutability](#4-bindings-scopes-and-mutability) |
| 5 | [Types](#5-types) |
| 6 | [Literals, constants and conversions](#6-literals-constants-and-conversions) |
| 7 | [Expressions](#7-expressions) |
| 8 | [Sequences and control flow](#8-sequences-and-control-flow) |
| 9 | [Patterns](#9-patterns) |
| 10 | [Optionals and results](#10-optionals-and-results) |
| 11 | [Functions](#11-functions) |
| 12 | [Effects and handlers](#12-effects-and-handlers) |
| 13 | [Iteration](#13-iteration) |
| 14 | [Fibers and continuations](#14-fibers-and-continuations) |
| 15 | [Memory and allocation](#15-memory-and-allocation) |
| 16 | [Generics](#16-generics) |
| 17 | [Compile-time evaluation](#17-compile-time-evaluation) |
| 18 | [Safety, checks and undefined behavior](#18-safety-checks-and-undefined-behavior) |
| 19 | [Interoperability and low-level facilities](#19-interoperability-and-low-level-facilities) |
| 20 | [Attributes and intrinsics](#20-attributes-and-intrinsics) |
| 21 | [The core library](#21-the-core-library) |
| 22 | [The standard library: scope and admission](#22-the-standard-library-scope-and-admission) |
| 23 | [Errors and diagnostics](#23-errors-and-diagnostics) |
| A | [Grammar](#appendix-a-grammar) |
| B | [Reference tables](#appendix-b-reference-tables) |
| C | [Design rationale](#appendix-c-design-rationale) |
| D | [Implementation notes](#appendix-d-implementation-notes) |

---

## 1. Introduction

Gamma is a systems programming language intended as a replacement for C. Its design follows from one idea:

> **Gamma is C in which everything a function depends on appears in its signature.** Its inputs are in its parameter list, its failures in `E!T`, its absences in `?T`, and its *context* — the allocator, input and output, the clock, randomness, the consumer of the values it produces, its scheduler, the outside world — in its effect set, after `needs`. Handlers supply that context, so it is explicit without being passed by hand.

C programs reach their context through globals, `errno`, callbacks with a `void *`, `setjmp` and hand-written state machines. Gamma expresses all of these with **algebraic effects and handlers**, which the type system tracks and which tests can replace. Five principles follow from the three words *modern C alternative* and *algebraic effects*; every rule of this specification is meant to be derivable from one of them, and Appendix C gives the derivations.

| | Principle | What it means |
| --- | --- | --- |
| **P1** | **Data is bytes you can lay out.** (*C*) | Values have C layout, copy bitwise, own nothing and run no code when copied or dropped (§5, §15). |
| **P2** | **Cost is visible where it is paid.** (*C*) | No construct allocates, calls user code, converts or suspends unless its syntax or its signature says so. Run-time checks are the one cost Gamma inserts by default: every one is listed in §18.2 and removed by Fast builds (§18.1). Apart from them, nothing costs more than the equivalent C (§15.3, §18). |
| **P3** | **Context is an effect.** (*algebraic effects*) | Anything a function uses that it is not passed is in its effect set and is supplied by a handler; `Sys` marks the edge of the model (§12). |
| **P4** | **Mistakes are rejected, not interpreted.** (*modern*) | Ambiguous text is a compile error, invalid states are not representable (no null, tagged unions, exhaustive `match`), a failed run-time check traps, and arithmetic is never undefined. C's footguns — implicit conversions, octal literals, `x & 1 == 0`, fallthrough, null by default, undefined overflow — are gone. |
| **P5** | **Every rule is local.** (*modern*) | Legality never depends on global resolution or on how clever the compiler's analysis is. Generics are checked once where they are written, and a reader can tell from a call which code runs. |

One rule breaks ties: **when two features could do one job, one is removed.** "Fast" and "simple" are consequences rather than goals of their own: abstractions (generics, effects, iteration) compile away when their implementation is known statically (P2), and the language stays small because every feature must earn its place against the others.

One rule of style runs through the syntax: **words for logic, sigils for shapes.** `and`, `or`, `not`, `is` and `in` are words: `not`, `is` and `in` always give `bool`, and `and` and `or` combine `bool`s and, in the same sense, values that may be absent or may have failed (§7.8); a sigil tells one story about a value's shape across types, operators, unwrapping and patterns: `?` may be absent, `!` may have failed, `^` is a pointer (§B.2).

Four rules show how the principles combine, and are the best place to start reading:

- **An operation's kind is its cost** (§12.2). An effect operation is declared `fn` (it always returns: a call), `esc` (it may exit: a flag test after the call) or `ctl` (it may suspend: a stack switch). The effect system that carries the context (P3) also says what using it costs (P2).
- **Compile-time evaluable means an empty effect set** (§17.1). There is no `constexpr` and no compile-time sublanguage: a function that needs nothing has no hidden state, because `Sys`, the edge of the model, cannot be handled (§12.10). The same fact makes test handlers sound.
- **`for` is a `with`** (§13.2). A loop installs a handler for `Yield`, so iterators are ordinary functions, `break` unwinds them, and an iterator can be written as a loop over another.
- **Results or `esc`** (Appendix C.1). If the nearest caller should decide about a failure, it is a result; if whoever installed the context should, it is an `esc` operation. There are no exceptions.

**Admitting a feature.** A feature belongs in Gamma when it answers three questions in a sentence each: *Which word does it come from* — *C* (layout or cost), *algebraic effects* (context) or *modern* (rejecting mistakes, local rules)? *What does it replace* — which feature does it make redundant, or why does none overlap it (the tie-breaker)? *Where is its cost written* — in its syntax, in a signature, or in §18.2? Appendix C.8 lists features that failed.

A short program shows most of this at once:

```
fs    :: import "std/fs"
arena :: import "std/arena"

// An iterator: yields the lines of a text, without their line breaks.
lines :: fn(text: string) needs Yield(string) {
    start: usize = 0;
    for i, b in enumerate(text) {
        if b is '\n' { yield(text[start..i]); start = i + 1 }
    }
    if start < text.len { yield(text[start..]) }
}

// The signature says everything the function touches: a file system and an allocator.
count_todos :: fn(path: string) -> IoError!usize needs Fs + Alloc {
    text := try fs.read_all(path);           // from whatever allocator is current
    defer free(text);
    n: usize = 0;
    for line in lines(text) { if line.starts_with("TODO") { n += 1 } }
    n
}

main :: fn() -> IoError!() needs Fs + Alloc + Out {
    scratch := arena.new();                  // the caller chooses where memory comes from
    defer scratch.deinit();
    with scratch.allocator() { print("{} to do\n", try count_todos("plan.txt")) }
}

test "counts TODO lines" {                   // tests run on an in-memory file system
    ok(fs.write_all("plan.txt", "TODO: parse\ndone: lex\nTODO: check\n"));
    expect_eq(ok(count_todos("plan.txt")), 2);
}
```

### 1.1 Status of this document

This document is the complete, normative definition of Gamma as of the release it ships with. The language is versioned with its releases ([`docs/versioning.md`](docs/versioning.md)): releases before 1.0 are previews, and a minor one may change the language incompatibly, with each such change listed in the changelog. Sections and paragraphs marked *Note*, *Example*, *Rationale* or *Implementation note* are non-normative.

### 1.2 Notation

Grammar productions use EBNF:

| Notation | Meaning |
| --- | --- |
| `'x'` or `` `x` `` | literal token |
| `a b` | sequence |
| `a \| b` | alternative |
| `[ a ]` | optional |
| `{ a }` | zero or more |
| `a % ','` | one or more `a` separated by `,`, with an optional trailing `,` |

The complete grammar is collected in Appendix A.

In code examples, `...` stands for elided code and is not Gamma syntax.

### 1.3 Terms

- **Compile error.** The program is ill-formed. A conforming implementation must reject it with a diagnostic.
- **Trap.** Execution stops abnormally: the implementation reports the source location and reason (in Debug and Checked builds) and terminates the process. A trap is not catchable by Gamma code and does not run `defer` expressions. *Note:* `trap` is not an exception mechanism; recoverable failure uses results (§10).
- **Checked operation.** An operation with a precondition that is verified at run time in Debug and Checked builds (where a violation traps) and assumed in Fast builds. §18 lists every checked operation and what a violation means in Fast builds.
- **Unspecified value.** A valid value of the correct type, about which nothing else is promised. Different evaluations may produce different values. Producing an unspecified value is never undefined behavior by itself.
- **Undefined behavior (UB).** The program has no meaning. The complete list of operations that can cause UB is in §18.4; anything not on that list is defined, unspecified, implementation-defined, or a trap.
- **Implementation-defined.** The implementation chooses and documents the behavior.
- **Place.** An expression that denotes a storage location (§7.2).
- **Dead value.** A pointer, many-pointer or slice into an object whose lifetime has ended (§15.6).

### 1.4 Conformance and build modes

A conforming implementation provides three build modes, Debug, Checked and Fast, and may provide a fourth, Safe, on the targets where it can. They differ only in the handling of checked operations, in diagnostic extras and in what memory errors do; a program that performs no failing checked operation and no UB has the same observable behavior in all of them.

| Mode | Checked operations | Required extras |
| --- | --- | --- |
| **Debug** | trap on failure | see §18.3 |
| **Checked** | trap on failure | none |
| **Safe** (optional) | trap on failure | memory errors trap (§18.7) |
| **Fast** | not performed | none |

Safe builds follow every rule this specification states for Checked builds; where it says "Debug and Checked builds", Safe builds are included.

How a mode and a target are chosen is implementation-defined; the reference implementation takes `--mode=debug|checked|safe|fast` (default `debug`; `safe` compiles with Fil-C through the C back end) and `--target=<triple>`, and `@target.mode` (§3.6) reports the mode.

---

## 2. Lexical structure

### 2.1 Source text

A source file is a sequence of Unicode scalar values encoded as UTF-8. A byte-order mark at the start of a file is ignored. A file that is not valid UTF-8 is ill-formed. Source files have the extension `.gm`.

Line terminators are LF (U+000A) or CR LF. A CR (U+000D) that is not immediately followed by LF is ill-formed everywhere, including inside string literals. Inside raw string literals, a CR LF line terminator is normalized to LF.

The horizontal tab (U+0009) and space (U+0020) are whitespace. No other Unicode whitespace is permitted outside comments and string literals.

### 2.2 Comments

- A line comment starts with `//` and extends to the end of the line.
- A block comment starts with `/*` and ends with the matching `*/`. Block comments nest: `/* a /* b */ c */` is one comment.
- A doc comment is a line comment starting with `///`. It attaches to the declaration that follows it. Doc comments have no semantic effect.
- A module doc comment is a line comment starting with `//!`. The `//!` lines at the top of a file, before its first declaration, document the module; the lines are Markdown, with one leading space removed. Like a doc comment it has no semantic effect, and to the compiler it is an ordinary line comment. Tools such as `gamma doc` use the doc comments of `pub` declarations and the module doc comments to write API documentation.

A comment is equivalent to whitespace, except that a block comment containing a line terminator is equivalent to a line terminator for the purposes of §2.8.

### 2.3 Tokens

The token classes are: identifiers, keywords, literals, operators and punctuation, intrinsic names (`@name`) and attribute names (`#name`). Whitespace, newlines included, and comments separate tokens and are otherwise ignored (§2.8). Tokenization is maximal munch: at each point the longest token that matches is taken, with the exceptions stated in §2.6.

### 2.4 Identifiers and keywords

```
ident      = ident_start { ident_cont }
ident_start= 'A'..'Z' | 'a'..'z' | '_'
ident_cont = ident_start | '0'..'9'
```

Identifiers are ASCII. They are case-sensitive. The identifier consisting of a single `_` is the *discard* and cannot be referenced (§4.6).

**Keywords** (reserved everywhere):

```
and      break    continue ctl      defer    effect   else     enum
errdefer esc      false    fn       for      if       import   in
is       match    not      null     or       pub      resume   return
struct   true     try      union    using    when     while    with
```

**Contextual keywords** are ordinary identifiers except in the syntactic position given:

| Word | Special only |
| --- | --- |
| `const` | immediately after `^`, `[^]` or `[]` in a type (§5.5), and at the start of a function parameter, before its name (§16.5) |
| `on` | after the handler list of a `with` (§12.7) |
| `where` | after a function signature or a type's parameter list (§16.3), and after the pattern of a `match` arm, before its guard (§8.6) |
| `needs` | right after the parameter list or result type of a function signature (declarations, literals, `fn` and `^fn` types, foreign members, §11.1), and after the type of a handler declaration (§12.4) |
| `handler` | at the start of a handler literal, when an effect reference follows (`handler Log { … }`, `handler m.Log { … }`, §12.4), and at the start of a top-level declaration followed by an effect reference or `(` (`handler Log for T`, `handler(params) Log for T`); at top level `handler ::` and `handler :` declare a binding named `handler`, and elsewhere `handler` followed by anything but an identifier is an ordinary name (`handler(x)`, `handler.f`) |
| `foreign` | when a string literal follows (`foreign "c" { … }`, §19.2) |
| `test`, `bench` | at the start of a top-level declaration, before a string literal (§3.8, §3.9) |

`type` and `cont` are not keywords; they are predeclared, reserved type names (§21.1).

### 2.5 Literals

#### 2.5.1 Integer literals

```
int_lit    = ( dec_lit | hex_lit | oct_lit | bin_lit ) [ int_suffix ]
dec_lit    = digit { [ '_' ] digit }
hex_lit    = '0x' hexdigit { [ '_' ] hexdigit }
oct_lit    = '0o' octdigit { [ '_' ] octdigit }
bin_lit    = '0b' bindigit { [ '_' ] bindigit }
int_suffix = ( 'u' | 'i' ) width | 'usize' | 'isize'
width      = nzdigit { digit }                   // 1 … 128, no leading 0
```

`digit` is `0`–`9`, `nzdigit` is `1`–`9`, `hexdigit` is `0`–`9`, `a`–`f`, `A`–`F`, `octdigit` is `0`–`7` and `bindigit` is `0` or `1`. The prefixes `0x`, `0o`, `0b` are lowercase. A literal immediately followed by an identifier character that does not form a valid suffix (`12abc`, `0x1g`) is ill-formed.

A decimal literal may not have a leading `0` unless it is exactly `0` (so `017` is ill-formed, avoiding C's octal trap). Underscores separate digits and have no meaning; a literal may not begin or end with `_` and may not contain `__`. The value of an integer literal is a mathematical integer of unbounded size. A suffix fixes the type (§6.1); without one the literal is *untyped*.

#### 2.5.2 Float literals

```
float_lit  = dec_lit '.' dec_lit [ exponent ] [ float_suffix ]
           | dec_lit exponent [ float_suffix ]
           | dec_lit float_suffix
           | hex_lit [ '.' hexdigits ] 'p' [ '+' | '-' ] dec_lit [ float_suffix ]
exponent   = ( 'e' | 'E' ) [ '+' | '-' ] dec_lit
float_suffix = 'f16' | 'f32' | 'f64'
```

Both sides of the `.` are required (`1.` and `.5` are not float literals). This keeps `1..10` a range and `x.0` a field access. A decimal integer with a float suffix is a float literal (`1f32` is `1.0f32`); in a hexadecimal literal `f` is a digit, so `0x1f32` is the integer `0x1f32`. A hexadecimal float needs the `p` exponent but not a fraction (`0x1p4` is 16.0); in a hexadecimal literal a `.` begins a fraction only when hex digits and a `p` exponent follow, so `0xFF.abs()` is a member access on an integer. The value of a float literal is an exact rational number; it is rounded only when it receives a type (§6.1).

#### 2.5.3 Character literals

`'c'` is an **integer literal** whose value is the Unicode code point of `c`. `c` is a single Unicode scalar value or one escape sequence (§2.5.5). `''` is ill-formed. A character literal is untyped and receives its type like any integer literal; `'€'` (U+20AC) does not fit `u8` and is a compile error at type `u8`. A character literal beyond ASCII (U+0080 and above) at an 8-bit type (`u8`, `i8`) is a compile error even when its value fits, as `'é'` (U+00E9) does: an 8-bit integer usually holds a byte of UTF-8 text, where such a character takes two or more bytes, so no byte equals it; the byte value is written as an integer (`0xe9`). Wider types hold any code point that fits: `c: u16 = 'é'` is a UTF-16 code unit.

*Rationale:* `b is 'é'` with `b: u8` would compile and always be false on UTF-8 input.

#### 2.5.4 String literals

| Form | Example | Type |
| --- | --- | --- |
| Regular | `"tab\there"` | `string` (`[]const u8`) |
| Raw | `` `C:\dir` `` | `string` |
| C string | `c"hello"` | `cstring` |

- Regular strings may not contain an unescaped line terminator.
- Raw strings are delimited by one or more backticks; a raw string opened with *n* backticks ends at the next run of exactly *n* backticks. Raw strings contain no escapes and may span lines. If the opening delimiter is immediately followed by a line terminator, that line terminator is not part of the string.
- A C string is a regular string with a `c` prefix. It may not contain `\0`; a NUL terminator is appended.
- All string literals denote UTF-8 bytes stored in read-only static memory for the life of the program. A regular string literal is not NUL-terminated.
- Adjacent string literals are **not** concatenated.

#### 2.5.5 Escape sequences

| Escape | Meaning |
| --- | --- |
| `\n` `\r` `\t` `\0` | LF, CR, TAB, NUL |
| `\\` `\"` `\'` | backslash, double quote, single quote |
| `\xHH` | the byte HH (exactly two hex digits) |
| `\u{H…}` | the UTF-8 encoding of the scalar value H… (1–6 hex digits; surrogates ill-formed) |

In a string literal `\xHH` inserts one raw byte, so a string literal may hold invalid UTF-8 if written that way. In a character literal `\xHH` denotes the value HH.

### 2.6 Operators and punctuation

```
+    -    *    /    %    <<   >>   &    |    ~
+%   -%   *%   <<%
+|   -|   *|   <<|
+?   -?   *?   <<?
=    +=   -=   *=   /=   %=   <<=  >>=  &=   |=   ~=
+%=  -%=  *%=  <<%= +|=  -|=  *|=  <<|=
<    <=   >    >=
?    !    ^    @    #
..   ..=  ...  ---  ::   :=   :    ,    .    ;
=>   ->
(    )    [    ]    {    }
```

`...` appears only as the variadic marker of a foreign function type (§19.2).

Exceptions to maximal munch:

- `[^]` is three tokens, `[`, `^`, `]`; the parser recognizes the sequence.
- `---` is always one token, so `a---b` is ill-formed; write `a - -b`.
- A numeric field name is lexed as a plain decimal integer: after a `.` token, digits form an integer token and never a float literal, so `t.0.1` is `t` `.` `0` `.` `1` (the field `1` of the field `0` of `t`).
- The words `is not` and `not in`, when they appear together (separated only by whitespace or comments), form the single operator tokens `is not` and `not in` (§7.3).
- `==` and `!=` are not tokens; the character pairs are ill-formed (equality is written `is` and `is not`, §7.6). Implementations should say so and may read them as `is` and `is not` to continue.
- `&&` and `||` are not tokens either: logic is written `and` and `or` (§7.8). `a || b` does not parse, and `a && b` is `a & (&b)`, which is never well-typed; implementations should name the word to write instead.

`;` is the sequence operator (§8.1) and `,` the separator of lists (§2.8).

### 2.7 Intrinsics and attributes

`@` immediately followed by an identifier forms an **intrinsic name** (`@size_of`). `#` immediately followed by an identifier forms an **attribute name** (`#packed`). Whitespace between `@`/`#` and the identifier is not permitted. The set of intrinsics and attributes is closed and listed in §20.

```
intrinsic_name = '@' ident        // one token; written INTRINSIC in Appendix A
attribute_name = '#' ident        // one token; written ATTR in Appendix A
```

### 2.8 Whitespace, sequences and lists

Newlines are whitespace, like spaces and tabs: no rule of the grammar depends on where a line ends, and an expression may be broken across lines anywhere a space may appear.

Two tokens give structure instead:

- **`;` sequences.** `a; b` evaluates `a`, then `b`, and has the value of `b`; the names `a` declares are in scope in `b` (§8.1). It is an operator, the loosest of all, and appears mostly inside a block `{ }` or parentheses.
- **`,` separates the items of a list**: arguments and parameters, the elements of a tuple or array constructor, the fields of a struct, the variants of an enum, the operations of an effect, the clauses of a handler, the arms of a `match` and of a case block (§8.6). It is never an operator: each item is a complete expression, `;` sequences included, so `f(a; b, c)` passes the values of `a; b` and `c`. A trailing `,` after the last item is allowed.

An item or sequence element that **begins with a block-like form** — `if`, `match`, `while`, `for` or `with` (or a label before one), `when`, `defer` or `errdefer` directly followed by `{`, or a block `{` itself — ends at the `}` that closes that form, and the `;` or `,` after it may be left out. Such an element takes no further operators: `if c { a } else { b } + 1` as a sequence element is the `if` followed by a stray `+ 1`; write `(if c { a } else { b }) + 1`. Any other element, including a binding whose initializer ends in a block (`x := if c { 1 } else { 2 }`), needs its `;`. Likewise, the `,` may be left out after a match arm, a case (§10.4) or a handler clause whose body is such an element.

The top level of a file, and the bodies of `foreign` blocks and top-level `when` branches, hold declarations without any separator: every declaration starts with a token that cannot continue the expression before it (§A.1).

---

## 3. Programs, modules and top-level declarations

### 3.1 Packages and modules

- A **module** is a directory. Every `.gm` file directly inside the directory belongs to the module; subdirectories are separate modules, and a directory without `.gm` files is not a module. All files of a module share one top-level namespace, and the order of files and of declarations within them has no meaning.
- A **package** is a directory tree containing a `gamma.toml` manifest at its root. The manifest names the package and lists its dependencies, each as a name mapped to a source location and version. The manifest format is implementation-defined, except as stated here; the reference implementation's is described in chapter 15 of the guide (`docs/guide/15-packages.md`).
- The **root module** of a program is the module named on the compiler's command line. (The reference implementation also accepts a single `.gm` file there, which then forms a module by itself.) It must declare `main` (§3.7). A library has no `main`; a tool that only checks a root module without `main` (the reference implementation's `gamma check`) checks it as a library, with its tests (§3.8).

### 3.2 Imports

```
import_expr = 'import' string_lit
```

An import is an expression that may appear only as the initializer of a top-level `::` binding (possibly inside a top-level `when`, §3.6):

```
io   :: import "std/io"
util :: import "./util"
```

The binding's name is chosen by the importer and has no relation to the path. The import path is resolved as follows:

1. A path starting with `./` or `../` is relative to the importing module's directory. It may not leave the package root.
2. Otherwise, the first path segment names a package: `std` is the standard library; any other name must be a dependency listed in the importing package's `gamma.toml`. The remaining segments name a directory inside that package.

A module is identified by its resolved directory. Importing the same module twice (under any names) yields the same module.

Since the files of a module share one namespace, each file that uses a module may import it: an import repeated in another file of the module with the same name, the same path and the same visibility declares nothing new. Any other repeated name is an error (§3.4).

The import graph must be acyclic; a cycle is a compile error naming the modules in it.

An imported module's `pub` declarations are accessed as `name.member`. A module binding is not a value: it cannot be passed, stored, or compared. A `pub` module binding is itself a member: if module `top` declares `pub s :: import "./shapes"`, then `top.s.area(c)` and `top.s.Circle` reach `shapes`'s declarations, so a module can gather others under one import.

### 3.3 Visibility

```
visibility = 'pub' [ '(' 'package' ')' ]
```

Top-level declarations and struct fields are private to their module unless marked. A private name is accessible from any file in the same module, and from nowhere else. A name marked `pub(package)` is accessible from every module of the same package (§3.1), and one marked `pub` from everywhere. `package` is not a keyword; it has this meaning only in `pub(…)`.

`pub(package)` is for what the modules of a package share with each other but not with its users: a compiler's checker calling helpers of its type module, a library's modules sharing a representation. Tools that document a package's interface (`gamma doc`) show only `pub` names.

- A declaration's signature must not mention a type less visible than the declaration: a `pub` declaration no private or `pub(package)` type, a `pub(package)` declaration no private type. The fields of a struct count with the visibility of the field, up to the struct's own: the `pub(package)` fields of a `pub` struct may mention `pub(package)` types, and its private fields any type.
- A struct with any field that is not visible at a place cannot be constructed, spread, or matched with a struct pattern there. It can still be copied, passed and compared with `is`.
- A method call (§7.10) finds a function only where the function's name is visible: a private function of a type's module is not a method of the type in other modules.
- Enum variants are public whenever the enum is.
- Effect operations are public whenever the effect is.

### 3.4 Top-level declarations

```
top_decl = [ doc ] { attribute } [ visibility ] binding
         | 'when' expr top_block { 'else' 'when' expr top_block } [ 'else' top_block ]
         | handler_decl
         | 'test' string_lit block
         | 'bench' string_lit block
binding  = ident '::' expr
         | ident ':' type ':' expr
         | ident '.' ident '::' fn_lit                // a function in a type's namespace
```

Top-level declarations follow one another without separators (§2.8). Every top-level binding is immutable and its initializer is evaluated at compile time (§17). The kinds of value a top-level binding can denote are: a constant of any type whose value is known at compile time, a function, a type (`struct`, `enum`, `union`, an alias), a type function (§16.4), an effect, a named effect set (§12.3), a module (`import`), and a foreign block. The `#global` attribute (§19.3) introduces the only kind of mutable top-level storage.

A function may be declared in the **namespace of a type**: `T.f :: fn(…)`, where `T` names a struct, enum or union (generic or not) that the same module declares. Its name is `T.f`, written so wherever it is named — `T.f(args)`, `m.T.f` from another module, `T.f` as a value — and it does not occupy the module's name `f`: one module may declare `Scheduler.deinit`, `Waiters.deinit` and a plain `deinit`. If its first run-time parameter takes a `T` (as `T`, `^T` or `^const T`), it is a method candidate of `T` (§7.10). `T` must not have a variant `f`, and `make` and `load` are reserved for the builtins of those names. Its visibility is its own, as for any declaration.

```gamma
Queue :: struct { items: List(u32) }
Stack :: struct { items: List(u32) }

Queue.deinit :: fn(q: ^Queue) { q.items.deinit() }
Stack.deinit :: fn(s: ^Stack) { s.items.deinit() }
Queue.new :: fn() -> Queue needs Alloc => Queue(items: list(u32))    // not a method

main :: fn() needs Alloc {
    q := Queue.new();
    defer q.deinit();                                                 // Queue.deinit(&q)
}
```

*Rationale:* methods are found in the module that declares the type, by name, so without namespaces two types of one module could not both have a `deinit` or a `wait`, and types that belong together were split into modules for that reason alone. Free functions taking `T` first remain method candidates, so the two forms can be mixed; `T.f` is the form that does not compete for the module's names.

Top-level declarations are mutually visible regardless of order. Their dependency graph — *A* depends on *B* if evaluating *A*'s initializer or computing *A*'s type requires *B*'s value — must be acyclic, except that functions may refer to each other (including recursively) and types may refer to each other through pointers. A cycle is a compile error naming every declaration in it.

### 3.5 Type aliases

A top-level binding whose initializer is a type expression that is not a `struct`, `enum`, `union` or `effect` literal is an **alias**: `Bytes :: []u8` makes `Bytes` and `[]u8` the same type. A `struct`, `enum` or `union` literal that is the whole initializer of a binding (or the whole body of a type function, §16.4) creates a new **nominal** type, which the binding names; written anywhere else, it is an **anonymous** type, which is structural (§5.18). `effect` literals are always nominal. A binding whose initializer is just the name of another declaration — `name` or `m.name` — that is a type (including a generic type), a function (including a generic one), an effect, an effect operation or a module is another name for that declaration: `Seq :: List`, `area :: shapes.area`, `Shape :: shapes.Shape`; `Seq(T)` then instantiates `List`, and a `pub` alias re-exports the declaration. An instantiation of a generic effect may be named the same way: `Bytes :: Yield(u8)` makes `Bytes` stand for `Yield(u8)` in effect sets, handler literals and `Bytes.yield(b)`. An alias may also be declared inside a function body (`Elem :: @type_of(xs[0])`, `Row :: [N]T`); it is in scope in the rest of its sequence, like a local (§4.6). A `struct`, `enum` or `union` literal may be bound inside a function body too (`Row :: struct { id: u32, name: string }`, with the attributes it takes at top level, in function, test and handler clause bodies). It declares a **local type**, equivalent to a private top-level type of the module, in scope in the rest of its sequence; like a nested function (§11.8) it captures nothing. Its field types, default values and payload types may refer only to top-level and predeclared names and to local types, aliases and compile-time constants in scope, and may not depend on a type or value parameter of the enclosing function, or on a run-time local: a local type in a generic function is the same type in every instance, and a reference to a parameter is a compile error. A local type may refer to itself through a pointer (`next: ?^Node`), but not to a local type declared later. A local type cannot be generic (`struct(T: type)`) and cannot be `pub`; its name follows the rule for local names (§4.6). Two functions may declare local types of the same name; they are different types. Since method candidates come from the top-level functions of the declaring module (§7.10) and no top-level function can mention a local type, local types have no methods; nested functions and function literals of the same block may take them as parameters. `effect` literals are declared only at top level.

### 3.6 Conditional compilation: `when`

```
when @target.os is .Linux {
    sys :: import "./sys_linux"
} else {
    sys :: import "./sys_other"
}
```

- The conditions of a `when` must be compile-time constant `bool` expressions (§17). Exactly one branch (or none, if there is no `else`) is **taken**.
- A top-level, struct-body or enum-body `when` does not introduce a scope: the declarations in the taken branch are declared in the enclosing scope as if written there. A top-level branch holds declarations without separators, like the top level (§2.8); a branch in a body holds fields or variants separated by `,`, and the `when` is itself an item of the body.
- Declarations in untaken branches are parsed but not otherwise checked; names in them need not resolve.
- `when` may appear at top level, among the fields of a `struct` body or the variants of an `enum` body, and in a function body (§8.9).
- A `when` condition may not depend on a type parameter of an enclosing generic (§16.7).

The intrinsic `@target` (§20.3) is a compile-time constant struct describing the compilation target: `@target.os` (an enum: `.Linux`, `.MacOS`, `.Windows`, `.FreeBSD`, `.Wasi`, `.Freestanding`), `@target.arch` (`.X86_64`, `.Aarch64`, `.Riscv64`, `.S390x`, `.Wasm32`, `.Other`), `@target.endian` (`.Little`, `.Big`), `@target.ptr_bits` (an untyped integer constant) and `@target.mode` (`.Debug`, `.Checked`, `.Safe`, `.Fast`). What can differ between targets is reached through intrinsics, so that a program shows where it depends on the target.

### 3.7 The entry point

The root module of an executable declares `main` with one of these signatures, with any effect set drawn from the **ambient effects** `Alloc`, `Out`, `Err`, `In`, `Clock`, `Rand`, `Fs`, `Net`, `Proc`, `Env`, `Sys` (§12.9):

```
main :: fn() needs …
main :: fn() -> u8 needs …               // exit status
main :: fn() -> E!() needs …             // E is any type
```

The runtime installs the default handler for each ambient effect, calls `main`, and exits with status 0 (or the returned `u8`). If `main` returns an error, the runtime writes `error: ` and the error value to standard error, formatted as by `{}` (§21.6.1) and, for an enum, preceded by its type name (`error: ConfigError.Missing`), and exits with status 1.

Command-line arguments and the environment are obtained through the `Env` effect.

#### 3.7.1 Freestanding programs

A target whose `@target.os` is `.Freestanding` (§3.6) has no operating system: firmware, kernels, boot code. Everything that needs an operating system is absent, and the program supplies the rest itself through the same mechanisms a hosted program uses:

- **No `main` and no ambient defaults.** The root module does not declare `main`. The program's entry points are its `#export`ed functions (§19.4), called by the startup code, interrupt table or host program it is linked with. An exported function's effect set is empty or `Sys`, so it installs every handler its body needs: an allocator over a static buffer (`with trapping(fb.allocator())`, `std/fixed_buffer`), an `Out` handler that writes to a serial port with `@volatile_store`, a `Clock` handler that reads a timer register. The default handlers `heap_allocator()`, `system_io()` and `system_output()` (§21.1) do not exist there; naming one is a compile error.
- **Traps call the program.** The program may declare one top-level function with the attribute `#trap_hook`, of type `fn(msg: string, loc: SourceLocation) -> never needs Sys`. A trap calls it with the reason and location (the location is unspecified in Fast builds) instead of writing to standard error and terminating the process (§18.5); it must not return, typically halting or resetting the machine. Without a hook, a trap executes the target's trap instruction. `#trap_hook` is a compile error on a hosted target.
- **The build produces an object file** with the exported functions and the run-time support they use, to be linked by the target's toolchain; there is no executable. Fibers work as on hosted targets (their stacks are provided by the program, §14.1); Debug builds have no guard pages and no leak reports.

Tests and benchmarks run on the host (§3.8), so a freestanding program's modules are tested there with test handlers in place of the hardware.

#### 3.7.2 Hosts without some services

A hosted target may lack some of the services that the ambient effects and the standard library reach. The program keeps its shape (it has `main`, and every ambient effect has its default handler), and an operation the system does not offer fails with `IoError.Unsupported` (§21.7). On WASI (`@target.os` is `.Wasi`, a WebAssembly module run by a WASI runtime), there are no child processes, sockets or threads: every operation of `Proc` and `Net` fails that way, and so does starting a thread (`std/thread`). Files and directories are those the runtime grants the module. Everything else, fibers included, works as on other hosts.

### 3.8 Tests

```
test "parse rejects letters" {
    expect(parse_u16("12a") is !.BadDigit(at: 2));
    expect_eq(ok(parse_u16("42")), 42);
}
```

A `test` declaration is compiled only when building tests. Its body is the body of an anonymous function of type `fn() needs …` that returns nothing, so `return` ends the test and `try` cannot propagate from it. It may perform any ambient effect, each handled by the **test handler** listed in §12.9, and the effect `Test`, through which the body, or any function that declares `Test`, fails the test:

```
Test :: effect {
    note: fn(bytes: []const u8),                         // part of a failure report
    fail: esc(msg: string, loc: SourceLocation) -> never,  // fail the test here
}
```

`expect`, `expect_eq` and `ok` (§21.6) are ordinary functions that perform `Test`: `expect(c)` fails the test unless `c` holds, `expect_eq(a, e)` unless `a is e`, and `ok(x)` returns the success value of a result `x` or fails the test, reporting the error. A helper that checks something on a test's behalf declares `needs Test`, which says in its signature that it can fail a test. Because `fail` is an `esc` operation, a failure unwinds the test's frames, running their `defer`s, and ends the test; the test handler then writes the report: the `note`s, the message, and the location with the function containing it. Wherever a test reports an error value it is formatted as by `{}` (§21.6.1), so an enum value is `.Name`, without the type name that `main` adds (§3.7). Only test and benchmark bodies are given a handler for `Test`; `main` cannot perform it.

Running a program's tests runs those of its root module and of every module of the same package that the root module imports, directly or indirectly; the tests of the standard library and of dependency packages run only when one of their modules is the root. A test passes if its body completes; it fails if it performs `fail`, if a trap occurs, or if the test `Alloc` handler detects a leak, which it reports with the size of each block still allocated and, for blocks from `new`, `make`, `make_fill` and `dupe`, the source location of that call (a test that failed is not also checked for leaks). Test names in a module must be distinct.

The tool runs tests one at a time in the order they are found, or several at a time on request; either way each test has its own handlers and its own leak check, and the results are reported in that order. It can also run the tests of every module of the package, imported or not, and count which source lines the tests ran (a coverage report); these options do not change what a test means.

### 3.9 Benchmarks

```
bench "push 1000 items" {
    list := make_list(1000);
    _ = @black_box(list.len);
}
```

A `bench` declaration has the same form and body as a `test` (§3.8) and is compiled only when building tests or benchmarks, but it measures instead of checking. The tool runs the body repeatedly: first in batches that grow until one takes long enough to time, then in a fixed number of timed samples of that many runs each, and reports the mean time per run with its relative standard deviation. A benchmark times everything in its body, including setup, so the body should do only what is to be measured. Unlike a test, a benchmark runs under the same handlers as `main` (§3.7), plus one for `Test`, without the leak check, so it measures the real system. It fails if its body performs `Test.fail` (as through `ok` or `expect`) or traps, and passes otherwise. Benchmark names in a module must be distinct, and may repeat the name of a test. Tests do not run benchmarks, but they type-check them.

A compiler may remove work whose result is unused or compute it at compile time, which makes a benchmark measure nothing. `@black_box(x)` (§20) returns `x` while hiding from the optimizer both that the value is known and that it is used: pass inputs and results through it.

---

## 4. Bindings, scopes and mutability

### 4.1 Binding forms

| Form | Meaning |
| --- | --- |
| `x :: e` | immutable binding; type from `e` |
| `x: T : e` | immutable binding of type `T` |
| `x := e` | mutable variable; type from `e` |
| `x: T = e` | mutable variable of type `T` |
| `x: T = ---` | mutable variable of type `T`, uninitialized (§4.4) |
| `(a, b) := e` / `(a, b) :: e` | destructure (§4.5) |
| `P := e else d` | bind a refutable pattern or leave (§4.5) |

A binding is an expression of type `()`. The names it declares are in scope in the rest of the sequence that contains it (§4.6, §8.1), so a binding is normally followed by `;`: `n := count(xs); n * 2`.

Mutable variables (`:=`, `: T =`) may appear only inside function bodies, `test` bodies and handler clause bodies. At top level, only immutable bindings exist (plus `#global`, §19.3).

The type of `x` in `x := e` and `x :: e` is the type of `e`. If `e` is an untyped literal, that type is found by literal inference (§6.1), so `count := 0` takes its type from how `count` is used. Exception: an immutable binding without a type annotation whose initializer is an untyped constant expression is an untyped constant (§6.2), not a variable of an inferred type. With an annotation, `e` is coerced to `T` (§6.4) in both forms: `x: T = e` and `x: T : e` differ only in mutability. A literal whose type is fixed by a suffix or a variant is preferred to an annotation where it says the same: `limit :: 10u32`, `d := Dir.North`.

### 4.2 Immutability

An immutable binding's value never changes after initialization.

- It is not a place that can be assigned (§7.2).
- `&x` gives `^const T`, and slicing `x[i..j]` gives `[]const T`.
- Its fields and elements are likewise not assignable.

Immutability is shallow with respect to pointers: if `p :: &v` and `v` is mutable, `p` is `^T`, `p` cannot be rebound, but `p^` can be assigned.

An immutable local is evaluated at compile time if its initializer is a constant expression (§17.2); otherwise at run time when control reaches it.

### 4.3 Function parameters

Parameters are immutable bindings (§11.2). A parameter that the function wishes to modify is copied into a local: `n := n` is not allowed (shadowing, §4.6); write `m := n`.

### 4.4 Uninitialized storage: `---`

`x: T = ---` declares `x` without initializing it. It is permitted only when `T` is a **plain-data type**: an integer or float type, or an array, tuple or struct (including `#packed` structs) all of whose element and field types are plain-data, or a `#bits` struct whose fields are all `bool`, integers or such `#bits` structs. Reading an uninitialized object (or any part of one) yields an unspecified value; it is never undefined behavior.

Types that are not plain-data — `bool`, enums, optionals, results, pointers of every kind, slices, function pointers, `cont` — have invariants an arbitrary bit pattern could violate, so `---` is a compile error for them.

*Note:* Debug builds fill `---` storage with a recognizable pattern (`0xAA` bytes).

`---` is an expression, not only a form of declaration: it may appear wherever a value of a known plain-data type is expected, such as the value of a struct field in a constructor, an argument or the right side of an assignment, with the same restriction on that type: `Buf(len: 0, data: ---)`, `new(T: Page, ---)`. Inside a generic function, `---` at type `T` requires the constraint `Plain(T)` (§16.3).

### 4.5 Destructuring and pattern bindings

The left side of `:=` or `::` may be a pattern (§9) instead of a name. When the pattern is irrefutable for the type of `e` (§9.4), the binding declares the names it binds, as mutable variables with `:=` and immutable bindings with `::`; `_` discards a part. A tuple pattern takes the elements of a tuple in order, and a struct pattern takes fields by name (§9.2), so with `divmod` returning `struct { q, r: u32 }`, `(q, r) := divmod(17, 5)` declares `q` and `r`, and `(a, _) :: pair` an immutable `a`. The names may not be annotated individually; annotate the whole binding: `(q, r): (u32, u32) = (17 / 5, 17 % 5)`.

**Pattern bindings with `else`.** A binding `P := e else d`, where `P` is a refutable pattern (§9.4), matches `e` against `P` as a binding condition does (§8.2), including `p?` and `p!` (§9.3). If it matches, `P`'s names (immutable, §9.2) are in scope in the rest of the sequence; otherwise `d` is evaluated, and `d` must have type `never`: `return`, `break`, `continue`, `trap(…)`, or a block ending in one of them.

```
eval_pair :: fn(v: Value) -> EvalError!i64 {
    .Pair(a, b) := v else return !.NotAPair;
    a + b
}
```

`P := e else d; rest` means `if P := e { rest } else { d }`. `else` binds the whole binding, and the operators of `e` bind tighter, so `n? := find(k) or cached() else return` falls back first and leaves only if both are absent. An irrefutable pattern before `else` is a compile error, as an irrefutable binding condition is (§8.2); a plain name takes its fallback with `or` instead (`x := opt or d`, §10.4). So is an `else` that captures an error (`else e => …`). A refutable pattern without `else` is a binding condition, allowed only as a condition (§8.2).

### 4.6 Scopes and shadowing

Scopes nest: the universe scope (predeclared names, §21.1) contains each module's top-level scope, which contains function bodies, which contain blocks.

- A local binding is in scope in the rest of the sequence that contains it (§8.1): from the `;` after the binding to the end of the innermost block, parenthesized sequence or list item that holds the sequence. The bindings of the condition of an `if` or `while` are also in scope in its branches or body (§8.2). A binding's own initializer cannot refer to it.
- A local binding may not have the same name as another local binding or parameter of the same function that is in scope (**no shadowing** within a function). Locals *may* reuse the names of top-level declarations other than types, imported module names and predeclared names other than types; the local hides them for its scope. A local may **not** have the name of a type visible where it is declared: a predeclared type of §21.1 (`u8`, `string`, and every sized integer name such as `u1` or `i24`), a type or generic type declared or aliased at top level, a type parameter, or a local type alias or local type (§3.5). (A local `u2 := …` would otherwise make `x: u2` mean something else in its scope.) A name that hides a predeclared one hides it completely. The operations of the predeclared effects other than `yield` are not in the universe at all (§21.1), so a program may name its own declarations `now`, `read` or `exit` freely.
- Function literals and handler literals are part of their enclosing function for this rule.
- Top-level names in one module must be distinct, across all files of the module.
- `_` never introduces a binding and may be used any number of times.

### 4.7 Assignment

```
place = expr          place op= expr
```

Assignment is an expression of type `()`, at the level of bindings (§7.3): looser than every operator but `;`, and not associative (`a = b = c` is a compile error). The left side must be a mutable place (§7.2), or `_`, which evaluates and discards the right side (§7.14). The right side is converted to the place's type by the implicit coercions of §6.4.

Compound assignment `p op= e` is `p = p op e` with `p` evaluated once. It exists for `+ - * / % << >> & | ~` and the wrapping and saturating forms `+% -% *% <<% +| -| *| <<|`. There is no `+?=` (its result would be an optional). For the arithmetic and bitwise operators, `e` may have a numeric type that converts losslessly to the type of `p` (§6.5), and is converted first: `total += x` adds a `u32` to a `u64` total. This is the one place where an operand widens implicitly; it cannot lose information, and the result has the place's type either way.

The order of evaluation is: the place's sub-expressions (left to right), then the right side, then the store.

Multiple assignment `(a, b) = (b, a)` assigns a tuple to a parenthesized list of places; all right-side values are computed before any store, so it swaps: `(a, b) = (b, a + b)`. Elements of the list may be `_`.

---

## 5. Types

Types are compile-time values of type `type`. A type expression may appear wherever a type is expected (after `:` in a binding or parameter, after `->`, in a constructor head) and as an argument to a parameter of type `type`.

### 5.1 Predeclared types

| Name | Kind |
| --- | --- |
| `u1` … `u128`, `i1` … `i128` | fixed-width integers (§5.2) |
| `usize`, `isize` | pointer-sized integers |
| `f16`, `f32`, `f64` | IEEE 754 binary floating point |
| `bool` | `true` or `false` |
| `()` | the unit type: the empty tuple, with the single value `()` |
| `never` | the type with no values (§5.17) |
| `type` | the type of types; compile-time only |
| `rawptr` | an untyped, non-null address (§5.5) |
| `string` | alias for `[]const u8` |
| `cstring` | alias for `[^]const u8`, by convention NUL-terminated |
| `rune` | alias for `u32` |

`usize` and `isize` are distinct from every `uN`/`iN`, even the one with the same width on the target: code that is correct on a 64-bit target must not silently break on a 32-bit one.

### 5.2 Integer types

`uN` holds the integers 0 … 2ᴺ−1, `iN` holds −2ᴺ⁻¹ … 2ᴺ⁻¹−1, for 1 ≤ N ≤ 128. Signed integers are two's complement. `usize` and `isize` have the target's pointer width. The limits of a fixed-width integer type are its members `min` and `max`, constants of that type: `u8.max` is 255, `i16.min` is −32768, also through an alias (`rune.max`, `c.c_int.min`). `usize` and `isize` have no members, since their limits depend on the target, and neither does a type parameter, whose type the body does not know (§16.1): for those, and for any integer type, the intrinsics `@min_value(T)` and `@max_value(T)` (§20.3) give the limits. `usize.max` is a compile error that names the intrinsic (§23.4).

**Storage.** An integer of width N occupies the smallest of 1, 2, 4, 8, 16 bytes that holds N bits. Alignment equals the size up to 8 bytes; 16-byte integers have the alignment the target C ABI gives `__int128` (or 16 if none). Byte order is the target's. The bits above N in the storage are **padding**: they have unspecified content, and loads ignore them. There is no implicit bit-packing of integers in arrays or ordinary structs; use `#bits` structs (§5.10.5) for that.

*Rationale:* widths stop at 128 because arithmetic on wider integers is a loop over machine words, which an operator would hide (P2). A program that needs it uses a library type whose calls show it.

### 5.3 Floating-point types

`f16`, `f32` and `f64` are IEEE 754 binary16, binary32 and binary64. Arithmetic is correctly rounded with round-to-nearest-even; no contraction (fused multiply-add), reassociation or flush-to-zero is performed unless the program opts in per function with `#fast_math` (§20.2). NaN payloads are unspecified except as preserved by `bits` (§6.6).

*Rationale:* complex numbers are not built in. `std/complex` declares `Complex(T)`, an ordinary struct with the layout of C's `_Complex` types, whose arithmetic is methods (`a.mul(b).add(c)`), like any library type's: operators never call library code (C.3), and giving one library struct operators would be a privilege no other type could have.

### 5.4 `bool`

`bool` occupies one byte holding 0 (`false`) or 1 (`true`). Any other byte value in a `bool` object is undefined behavior to read (it can arise only through `bits`-style reinterpretation, an untagged `union` (§5.11.1), or foreign code).

### 5.5 Pointers

| Type | Points to | Arithmetic | Null |
| --- | --- | --- | --- |
| `^T` | one `T` | no | never |
| `^const T` | one `T`, read-only through this pointer | no | never |
| `[^]T` | the first of an unknown number of `T` | yes | never |
| `[^]const T` | as `[^]T`, read-only | yes | never |
| `rawptr` | unknown | no | never |

All pointer kinds are one machine address in size and alignment. No pointer type admits null; nullable pointers are spelled `?^T`, `?[^]T`, `?rawptr` and so on, and are guaranteed to have the same size as the pointer, with null represented as address 0 (§5.12).

**Dereference.** `p^` is the place `p` points to. Field access auto-dereferences exactly one level of pointer: if `p: ^S` then `p.f` means `p^.f`. Indexing a `[^]T` (`p[i]`) is the place at address `p + i·stride(T)` and is unchecked. `^T` and `^const T` cannot be indexed.

**Pointer arithmetic.** `[^]T` supports `p + n` and `p - n` for `n: usize` or `isize`, giving `[^]T`, and `p - q` giving `isize` (the element distance; both must point into the same allocation, §18.4). `[^]T` can be sliced: `p[a..b]` is `[]T`.

**Implicit coercions** (also listed in §6.4):

- `^T` → `^const T`; `[^]T` → `[^]const T`; `[]T` → `[]const T`.
- `^[N]T` → `[]T` and `^const [N]T` → `[]const T` (the slice covers the whole array). This and the next coercion do not apply to enum-indexed arrays (§5.6.1).
- `^[N]T` → `[^]T`, and `^T` → `[^]T` (a pointer to one element is a pointer to the first of one).
- Any pointer kind → `rawptr`.
- Each of the above also applies inside `?`: `?^T` → `?^const T`, and so on.
- A sequence of the coercions in this list counts as one coercion: `^u8` → `[^]const u8` (adding `const` and changing kind) is allowed directly.

Converting back from `rawptr`, from `[^]T` to `^T`, from `const` to non-`const`, and between unrelated pointee types uses the explicit `p.cast(P)` (§6.6).

### 5.6 Arrays

`[N]T` is an array of exactly `N` elements of type `T`, where `N` is a compile-time `usize` constant (0 is allowed). Arrays are values: assignment, parameter passing and return copy the whole array. An array never converts implicitly to a pointer or slice; only a *pointer to* an array does (§5.5).

Layout: `N` elements at consecutive multiples of `stride(T)` (= `@size_of(T)`, which is always a multiple of `@align_of(T)`). Alignment is `@align_of(T)`.

`a.len` is the constant `N`.

#### 5.6.1 Enum-indexed arrays

`[E]T`, where `E` is a simple enum (§5.11), is an array with one element of type `T` per variant of `E`, indexed by values of `E` rather than by integers. It replaces C's table indexed by an enumeration constant (`names[COLOR_COUNT]`), with the two mistakes such tables invite ruled out: an element cannot be missing or listed against the wrong constant, and an index cannot be out of range.

```
Dir :: enum { N, E, S, W }

NAMES    :: [Dir]string(N: "north", E: "east", S: "south", W: "west")
OPPOSITE :: [Dir]Dir(N: .S, E: .W, S: .N, W: .E)

counts := [Dir]u32(..0);
counts[.E] += 1;                                  // `.E` takes its type from the index
for d in @variants(Dir) { print("{}: {}\n", NAMES[d], counts[d]) }
```

- **Type.** `E` must be a concrete simple enum type (not a type parameter); writing the name of any other type as an array length is a compile error. `[E]T` is a type of its own: it is not `[N]T` for the number `N` of `E`'s variants, and neither converts to the other. Two enum-indexed arrays are the same type when their enums and element types are the same.
- **Layout.** That of `[N]T` with `N` the number of variants: the element of each variant is at the position of the variant in `@variants(E)`, which is declaration order, whatever the tag values (§5.11). `a.len` is `N`.
- **Construction** names every variant exactly once, in any order (values are evaluated in the order written, §7.1), or repeats one value: `[E]T(V1: x1, …)`, `[E]T(..x)` (a fill, §7.11). Positional elements are not allowed, for the reason struct construction is by name (§7.11). `---` is allowed for plain-data `T` (§4.4).
- **Indexing.** `a[e]` takes an `e` of type `E` exactly (an integer is a compile error) and needs no check (§7.9). It is a place when `a` is (§7.2); a pointer to an enum-indexed array indexes it too.
- **Positions only on request.** `a[..]` is a slice of the elements in the order of `@variants(E)`; it is the only slicing form, and an enum-indexed array has no methods (§21.3) and is not adapted to a slice or many-pointer implicitly (§5.5, §7.2), since each of those would address elements by position. Everything else is as for arrays: copying, `is`, `@hash`, `for x in a` (elements in variant order), formatting as an array (§21.6.1) and compile-time evaluation.

#### 5.6.2 Vectors

`#simd [N]T` is a **vector**: an array of `N` **lanes** of type `T` whose operators work lane by lane, for the single-instruction-multiple-data units of processors. It is how a program asks for vector instructions rather than hoping a compiler finds them: an operation on vectors that performs no check is one vector instruction on targets that have it (*Implementation note:* the C back end uses the GCC/Clang vector extensions).

```
F4  :: #simd [4]f32
B16 :: #simd [16]u8

dot :: fn(a, b: F4) -> f32 => (a * b).reduce_sum()

count_byte :: fn(s: []const u8, c: u8) -> usize {
    n: usize = 0;
    i: usize = 0;
    needle := B16(..c);
    while i + 16 <= s.len {
        n += B16.load(s[i..]).lanes_eq(needle).count();  // a mask of the matching bytes
        i += 16;
    }
    for x in s[i..] { if x is c { n += 1 } }
    n
}
```

- **Shape.** `T` is `i8`, `i16`, `i32`, `i64`, `u8`, `u16`, `u32`, `u64`, `f32`, `f64` or `bool`, and a concrete type; `N` is a constant power of two, at least 2, and the vector has at most 64 bytes. Types whose size depends on the target (`usize`, `isize`) and narrow types are not lanes, so a vector's layout is the same on every target.
- **Layout.** That of `[N]T` (`bool` lanes are a byte each), aligned to its size. A vector is not C-compatible (§19.1): C passes vectors by target-specific conventions.
- **Values.** A vector is constructed like an array, with exactly `N` lanes or a fill: `F4(1, 2, 3, 4)`, `F4(..0)`, or `---` for plain lanes. Lanes are indexed and assigned like elements (`v[i]`, checked), a vector can be sliced and iterated like an array, and `V.load(xs)` makes a vector of the first `N` elements of a slice (checked: `xs.len >= N`), which `v.store(dst)` writes back.
- **Operators** (§7.4.6) apply to each pair of lanes and give a vector. `is` and `is not` compare whole vectors and give `bool`, as for arrays, so vectors are `Eq` (§16.3); they are not ordered, so `< <= > >=` do not apply to them. Lanes are compared by methods that give a **mask** `#simd [N]bool`: `v.lanes_eq(w)` and `v.lanes_ne(w)`, and for numeric lanes `lanes_lt`, `lanes_le`, `lanes_gt` and `lanes_ge`. A mask is tested with `.all()`, `.any()`, `.count()` or `.first()`, not as a condition.
- **Conversions.** A spread moves lanes between a vector and an array: `V(..a)` and `[N]T(..v)` (§11.4). `W(v)` converts between vectors of the same lane count where each lane converts losslessly (§6.5) — with one argument and at least two lanes it cannot be a construction — and `v.to(F)` gives the nearest `f32` or `f64` lanes. `.bits(U)` reinterprets as for any plain data (§6.6).
- **Methods** (§21.3): the lane comparisons above, `reduce_sum()`, `reduce_min()`, `reduce_max()`, `min(w)`, `max(w)`, `abs()`, `sqrt()`, `shuffle(i0, i1, …)` (the lanes at the constant indices, as a vector of as many lanes) and `shuffle(w, i0, …)` (the same over the lanes of `v` followed by those of `w`, a vector of the same type, so index `N + k` is `w[k]`), `swizzle(idx)` (byte lanes only: lane `i` is `v[idx[i]]`, or 0 where `idx[i] >= N`, for a run-time `idx` of type `#simd [N]u8`; *Implementation note:* one byte-shuffle instruction for 16 lanes where the target has one, such as x86 with SSSE3), `store(dst)`; the conversions `trunc(I)`, `round(I)`, `floor(I)`, `ceil(I)` (float lanes), `wrap(I)` (integer lanes) and `sat(I)` to a vector of as many `I` lanes (`I` an integer lane type), each lane converted by the scalar rule of §6.6, checks included; on masks `all()`, `any()`, `count()`, `first()` (the index of the lowest set lane, or `null`; *Implementation note:* a mask-to-bits move and a count of trailing zeros where the target has them) and `select(a, b)` (each lane from `a` where the mask is set, else from `b`).

#### 5.6.3 Math vectors

`#vec [N]T` is a **math vector**: an array of `N` numbers whose operators work element by element, for coordinates, colors and the like. Unlike a vector (§5.6.2, in this specification *vector* alone always means `#simd`), it promises no instructions and has exactly the layout of `[N]T`, so it fits in C structs, vertex buffers and file formats.

```
Vec3 :: #vec [3]f32

reflect :: fn(d, n: Vec3) -> Vec3 => d - 2 * d.dot(n) * n

lerp :: fn(a, b: Vec3, t: f32) -> Vec3 => a + (b - a) * t
```

- **Shape.** `T` is a concrete integer or float type, and `N` is a constant 2, 3 or 4.
- **Layout.** That of `[N]T`. A math vector is C-compatible where an array is: as a struct field (§19.1).
- **Values.** As for an array: constructed with exactly `N` elements, a fill or `---` (`Vec3(1, 0, 0)`, `Vec3(..0)`); indexed and assigned (`v[i]`, checked), iterated and sliced; `v.len` is `N`. A spread moves elements between a math vector and an array (`V(..a)`, `[N]T(..v)`), and `W(v)` converts between math vectors of the same length whose elements convert losslessly (§6.5).
- **Operators** (§7.4.7) apply element by element, and `*` and `/` also scale by a scalar. `is` and `is not` compare whole math vectors, as for arrays (§7.6); unlike arrays, math vectors are not ordered, since no order of points is the natural one.
- **Methods** (§21.3): `v.dot(w)` (`v[0]·w[0] + …`, added in element order with the rules of `+` and `*`), `v.cross(w)` (`N` = 3), `v.norm()` (`√(v.dot(v))`, float elements), and element by element `min(w)`, `max(w)` and `abs()`. A math vector has none of the array methods (§21.3).

*Rationale:* the operators cost `N` scalar operations, at most four, with the checks of the scalar operator for each element (§18.2), so they hide no loop (C.3); this is why the length is bounded, and why ordinary arrays have no arithmetic. Matrices and quaternions are left to libraries (C.8).

#### 5.6.4 Structure-of-arrays

`#soa [N]S`, for a struct type `S`, is an array of `N` values of `S` stored **by field**: one array `[N]F` for each field `f: F` of `S`. `#soa []S` and `#soa []const S` are the slices of such arrays. They replace the parallel arrays a C program keeps in step by hand, which a library cannot generate from a struct, since Gamma has no field reflection (C.8).

```
Particle :: struct { pos, vel: #vec [2]f32, alive: bool }
Particles :: #soa []Particle

step :: fn(ps: Particles, dt: f32) {
    for i in 0..ps.len {
        if ps[i].alive { ps[i].pos += ps[i].vel * dt }    // touches three columns
    }
}

simulate :: fn(n: usize) needs Alloc + Out {
    ps := Particles.make(n);
    defer ps.free();
    for i in 0..n { ps[i] = Particle(pos: #vec [2]f32(..0), vel: #vec [2]f32(1, 0), alive: true) }
    step(ps, 0.5);
    print("{}\n", ps[0].pos);                            // [0.5, 0]
    xs: []#vec [2]f32 = ps.pos;                          // a whole column, contiguous
}
```

- **Element type.** `S` is a struct type that is not a `#bits` struct, has at least one field and has no field named `len`.
- **In generic code.** `S` may be a type parameter, or a generic type of one: `#soa []T`. A generic body does not know `T`'s fields, so it has the operations on whole elements and on the shape — `a[i]` read and assigned, `a.len`, slicing, the coercions, `for`, `copy_from`, `T.make(n)` and `s.free()` — but not the columns (`a.f`, `a[i].f`), construction, `is` on slices, `@hash` or formatting, which are compile errors there. Each instantiation checks that its argument is an element type as above, as it checks literals (§16.1), and has the layout of that struct's `#soa`. A `#soa []const T` parameter infers `T` from a `#soa []S` argument, as `[]const T` does from `[]S` (§16.2). Growable containers stored by field are written this way, as library code (`std/collections/soa_list`).
- **Layout.** `#soa [N]S` has the layout of a struct with one field `f: [N]F` for each field of `S`, in declaration order (§5.10.4), and is plain data when `S` is. `#soa []S` is a many-pointer `[^]F` (or `[^]const F`) for each field, in the same order, followed by `len: usize`; like a slice it is not C-compatible (§19.1).
- **Elements.** `a[i]` is element `i`, with the bounds check of indexing (§18.2). Read, it gathers the fields into an `S`; assigned (`a[i] = s`), it stores each field. It has no address: `&a[i]`, and a method call on it whose receiver must be a `^S`, are compile errors. `a[i].f` is element `i` of column `f`, an ordinary place (§7.2) of type `F`: it is read, assigned, extended by fields and indexing (`a[i].pos[0]`) and has an address.
- **Columns.** `a.f` is the column of field `f`: for an array the array `[N]F` itself (a place when `a` is one), for a slice the slice `[]F` (`[]const F` for `#soa []const S`). `a.len` is the number of elements.
- **Slicing and coercion.** `a[lo..hi]` and `a[..]` of an array place or a slice give a `#soa []S`, checked as slicing is (§7.9). `^#soa [N]S` coerces to `#soa []S`, `^const #soa [N]S` and `#soa []S` to `#soa []const S`, as for arrays (§5.5).
- **Construction.** `#soa [N]S(e1, …, eN)`, `#soa [N]S(..s)`, and `---` when `S` is plain data.
- **Iteration and comparison.** `for s in a` gathers each element in order. `is` compares the elements (for slices also the lengths), so it compares the columns; `@hash` agrees with it (§16.8). They are not ordered. Of the array methods (§21.3) they have only `a.copy_from(src)`, for an array place or a slice that is not `const`: `src` is coerced to `#soa []const S`, must have the same length (checked) and may overlap `a`; each column is copied as by the slice method. Formatting writes the columns: an array as `#soa [2]P(x: [1, 2], y: [3, 4])`, a slice as `(x: [1, 2], y: [3, 4])` (§21.6.1).
- **Allocation.** For a slice type `T :: #soa []S`, `T.make(n) -> T needs Alloc` allocates `n` elements, uninitialized as by `make` (§21.2), in one block that holds every column, each aligned for its type; `s.free() needs Alloc` releases it, and must be given exactly what `make` returned.

*Rationale:* the layout is one a C programmer would write (P1), and the costs are those of the C: `a[i].f` is one access, `a[i]` as a whole one per field (P2). Elements are not addressable because no `S` exists in memory; that rule is local to the expression (P5).

### 5.7 Slices

`[]T` and `[]const T` are a pair `(ptr: [^]T, len: usize)` (`[^]const T` for the `const` form), laid out as a struct with those two fields in that order. The fields can be read but not assigned; build a slice by slicing (§7.9).

An empty slice still holds a non-null, suitably aligned pointer, which must not be dereferenced. `empty_slice(T)` (§21.1) is an empty `[]T`, for when there is nothing to slice.

### 5.8 Strings

`string` is exactly `[]const u8`. String literals are UTF-8 (unless escapes say otherwise), but `string` values carry no encoding guarantee. There is no character type; iterate with `bytes(s)` (yields `u8`), `runes(s)` (yields `rune`, replacing invalid sequences with U+FFFD) or the standard library's grapheme iterator (`graphemes` in `std/text`).

`cstring` is exactly `[^]const u8`. A `c"..."` literal is a `cstring`. `s.cstr_len()` counts bytes up to the NUL.

### 5.9 Tuples

A tuple type `(T1, T2, …)` is structural: two tuple types are the same type iff they have the same element types in order. A tuple's elements have no names: a tuple with names is a struct, which may be anonymous (`struct { x, y: f32 }`, §5.10), so `(x: f32, y: f32)` is not a type. `(T)` with one element and no trailing comma is just a parenthesized `T`; a one-element tuple is `(T,)`. `()` is the empty tuple.

Elements are accessed by position: `t.0`, `t.1`.

**Tuple expressions.** `(e1, e2, …)` builds a tuple, and `(e,)` a tuple of one element. When a tuple expression appears where a tuple type with as many elements is expected — directly, or wrapped in optionals or results (`?(T1, T2)`, `E!(T1, T2)`) — each element is a coercion site (§6.4) for the corresponding element type: `(1, null)` where `(u8, ?u8)` is expected is `(u8(1), ?u8(null))`, and `(1, v)` with `v: u8` wraps `v`. A tuple value that is not written as a tuple expression does not convert to another tuple type; build one: `(i64, i64)(..p)`. A parenthesized list whose elements are all named, `(a: 1, b: 2)`, is not a tuple but an anonymous struct literal (§5.10.1).

A tuple expression may contain spreads `..e` (§11.4), and its elements are then those of an argument list: `(1, ..t)` with `t: (i32, i32)` is a three-element tuple, and `(..a)` is the elements of an array `a: [N]T` as a tuple. Spreading a struct supplies named elements, so `(..p, z: 0)` is an anonymous struct literal (§5.10.1). Once the spreads are expanded, the elements must be all unnamed (a tuple) or all named (an anonymous struct literal), and each element is a coercion site as above.

Layout: like a struct with the same fields in the same order (§5.10.4).

### 5.10 Structs

```
Vec2 :: struct { x, y: f32 }

Window :: struct {
    pub title: string,
    size: Vec2 = Vec2(x: 800, y: 600),
    open: bool = true,
}
```

A `struct` literal bound to a name creates a new nominal type (§3.5). Fields are declared `name: Type`, separated by `,`, optionally with `= default` where `default` is a constant expression (§7.15) of the field's type, evaluated once, at compile time, when the struct is declared (§17.2): a default that traps or cannot be evaluated is a compile error at the default, whether or not any construction uses it, and each construction takes the resulting value. A default that constructs the struct itself, directly or through the functions it calls, is a declaration cycle (§3.4). A default cannot name the type parameters of a generic struct; when the field's type mentions one (`next: ?T = null`), the default is checked in the declaration and its value is taken at each construction. `a, b: T` declares several fields of one type. Fields may be `pub` (§3.3). Field names must be distinct. A struct or enum may not contain itself by value, directly or through the fields, elements and payloads of other types, since it would be infinitely large; it may hold a pointer to itself.

**Anonymous structs.** A `struct` literal written anywhere other than as the whole initializer of a binding (§3.5) is an **anonymous struct**: `divmod :: fn(n, d: u32) -> struct { q, r: u32 }`. Its fields are visible wherever the type is, and take no `pub`, defaults, `using` or attributes; it cannot be generic and has no methods (§7.10). Anonymous struct types are structural: two are the same type iff they have the same field names and types in the same order. A value of an anonymous struct type coerces to a named struct type whose fields have the same names and types in the same order, if all of them are visible (§6.4): a function returning `struct { q, r: u32 }` may be given to a `QR :: struct { q, r: u32 }`. The other way, spread it: `(..p)` is a `struct { … }` of the fields of `p`.

#### 5.10.1 Construction

`S(args)` constructs a struct. The arguments follow the call rules (§11.3), except that positional arguments are not allowed: named arguments fill fields by name, `..e` spreads a tuple or struct (§11.4), and fields not supplied take their defaults. A field without a default that is not supplied is a compile error. A field may be supplied as `---` if its type is plain-data (§4.4).

An **anonymous struct literal** `(name: e, …)` — a parenthesized list whose elements are all named — has the anonymous struct type of its fields, in the order written: `(q: n / d, r: n % d)` is a `struct { q, r: u32 }`. Where a struct type is expected (directly, or wrapped in optionals or results), it is a construction of that type: it must name every field, in any order, and each element is a coercion site for its field (§6.4), as in `midpoint(p, (x: p.y, y: p.x))`. A struct that has fields not visible at the literal cannot be built this way, as by `S(…)` (§3.3).

#### 5.10.2 Parameters

`struct(P1: T1, …) { … }` declares a generic struct (§16.4). Its parameters are compile-time values.

#### 5.10.3 Embedding

The first field of a struct may be declared `using name: S` where `S` is a struct type, or `using name: []T` (or `[]const T`), a slice. Embedding a struct:

- The fields of `S` (recursively through `S`'s own `using` field) are accessible directly: `p.pos` means `p.base.pos`. A name declared in the outer struct takes precedence over a promoted one.
- `^Outer` coerces to `^S` and `^const Outer` to `^const S`. The embedded field is at offset 0, so the coercion is free.
- `p.downcast_unchecked(Outer)` on a `^S` gives `^Outer` (and on `^const S`, `^const Outer`). It is never checked; if `p` does not point at the first field of an `Outer`, the result reads and writes whatever bytes follow `p^` as an `Outer` (§18.4), which is undefined behavior where the access runs past the object or the bytes are not a valid value.

Embedding a slice makes the struct usable as its elements. For a value `c` of the struct, or a pointer to one (seen through once, as in §7.10):

- Indexing `c[i]` and slicing `c[a..b]`, in every form (§7.9), are those of `c.name`; so is `c[i] = x`.
- `for x in c` iterates `c.name` (§8.4), and `x in c` tests it (§7.7).
- A name that the struct does not declare, as a field or a method candidate (§7.10), is looked up on the slice: `c.len` is `c.name.len`, and `c.sort()` and `c.index_of(x)` are the slice's builtin methods (§21.3).
- `c` coerces to `[]T` and `[]const T` (§6.4), which reads the field, so it passes for a slice argument: `str.join(names, ", ")`. A slice parameter of a generic function binds its type parameters from the slice's type (§16.2).

The struct's own fields and methods take precedence over the slice's. If the first field is a struct that embeds a slice itself, the slice is reached through it. The pointer coercion and `downcast_unchecked` are for embedded structs only. Promotion does not depend on the visibility of the `using` field: declaring it says how the type is used.

```gamma
Stack :: struct {
    using items: []u32,
    top_name: string,
}

sum :: fn(xs: []const u32) -> u32 {
    t: u32 = 0;
    for x in xs { t += x }
    t
}

main :: fn() needs Out {
    buf := [3]u32(4, 5, 6);
    s := Stack(items: buf[..], top_name: "six");
    s[0] = 1;
    print("{} {} {} {}\n", s.len, s[1..], 5 in s, sum(s));   // 3 [5, 6] true 12
}
```

Only the first field can be `using`, so there is no ambiguity and no multiple embedding.

*Rationale:* a container is used through its elements far more often than through its bookkeeping. The core `List(T)` embeds its `items`, so `l[i]`, `l.len` and `for x in l` work on a list, and the cost of each is the slice operation it stands for. The declaration says so once, instead of each use writing `.items`.

#### 5.10.4 Layout

Fields are laid out in declaration order. Each field is placed at the next offset that is a multiple of its alignment; the struct's alignment is the maximum field alignment (1 if empty), and its size is rounded up to a multiple of its alignment. This is the C layout algorithm, so a struct whose fields are all C-compatible types (§19.1) is layout-compatible with the corresponding C struct.

- `#packed` places every field at the next byte offset, with alignment 1. Fields are read and written directly, but a pointer or slice into a field of a `#packed` struct may not be formed when what it points to has alignment above 1 (`&h.count` with `count: u32` is a compile error; `&h.flags` with `flags: u8` is allowed): such a pointer could be misaligned.
- `#align(n)` on the struct raises its alignment to `n` (a power of two). On a field, it raises that field's alignment.
- An empty struct has size 0.

#### 5.10.5 Bit structs

```
Mode :: #bits(u16) struct {
    read, write, exec: bool,   // 1 bit each
    kind: u4,
    _: u9,                     // explicit padding, unnamed
}
```

`#bits(U)` packs the fields into the unsigned integer type `U` starting at the least significant bit, in declaration order. Field types must be `bool` (1 bit), `uN`, `iN`, simple enums (§5.11) with an explicit tag type, or other `#bits` structs. The widths must sum to exactly the width of `U`; fields named `_` are padding that is zero when constructed and cannot be named in a construction. The struct has the size and alignment of `U`. Fields cannot have their address taken. A `#bits` struct is **plain** when every field is a `bool`, an integer or a plain `#bits` struct: then every bit pattern of `U` is a valid value, so the struct is plain-data (§5.19), converts to `U` by `U(m)` (§6.5) and from it by the spread `Mode(..u)` (§7.11), and takes the bitwise operators (§7.4); padding fields stay zero, so `~` complements only the named fields. A `#bits` struct with an enum field converts to `U` by `bits` (§6.6), and from `U` only by constructing it. A field of a nested `#bits` field is read and assigned like any field: `r.inner.flag = true`.

### 5.11 Enums

```
Shape :: enum {
    Circle(f32),
    Rect(w: f32, h: f32),
    Empty,
}
Dir :: enum { N, E, S, W }                   // no payloads: a simple enum
Errno :: enum i32 { Ok = 0, Perm = 1, NoEnt = 2 }
```

An `enum` literal is a **tagged union**: a set of variants, each with a distinct name and either a payload or none. Bound to a name it creates a new nominal type (§3.5). Written anywhere else it is an **anonymous enum**, which is structural: two anonymous enum types are the same type iff they have the same variants (names and payload types), tag type and tag values, in the same order, and a value of one coerces to a named enum of the same shape (§6.4), so `d is (enum { N, E, S, W }).S` compares a `Dir` with the variant of an anonymous enum. An anonymous enum takes no attributes and has no methods. An enum none of whose variants has a payload is a **simple enum**.

- **Payloads.** `V(T)` carries one `T`. `V(T1, T2, …)` carries the tuple `(T1, T2, …)`, and `V(a: T1, b: T2, …)` the anonymous struct `struct { a: T1, b: T2, … }` (`V(w, h: f32)` shares a type, as fields do).
- **Tag type.** By default the tag is the smallest of `u8`, `u16`, `u32` able to number the variants. `enum T { … }` sets it explicitly; `T` must be an integer type. A generic enum writes it after its parameters: `enum(T: type) u8 { … }`.
- **Tag values.** By default variants are numbered 0, 1, 2, … in declaration order. Explicit values `Name = c` are allowed only when a tag type is given; a variant without an explicit value takes the previous value plus one. Tag values must be distinct and fit `T`.
- **Construction.** `.Name(payload)` or `.Name` when the enum type is known from context; `Shape.Circle(1.0)` otherwise. A tuple or struct payload's elements are written directly as arguments: `.Rect(w: 2, h: 3)`, `.Pair(1, 2)`.
- **Inspection.** `match` (§8.6), binding conditions (§8.2) and `is` (§7.6). The conversion `T(u)` to the tag type, or to an integer type the tag type widens to, gives the tag value of `u`, payload or not (§6.5): `u8(Dir.S)` is 2.
- **From a raw tag.** For a simple enum, the conversion `?Dir(x)` of an integer `x` of any integer type gives `?Dir`, which is `null` unless `x` is the tag of one of its variants: `?Dir(2)` is `.S` and `?Dir(9)` is `null`. A literal `x` must be a value of the tag type. It is the only way to turn an integer into an enum; there is no unchecked form, and `Dir(x)` is an error. An enum with payloads cannot be made from an integer, since a tag alone cannot give a payload.

*Rationale:* both directions are conversions, written with the type, as every change of type is; `?` in the target says that the conversion can fail, which an integer reaching an enum from C or the network may.
- **Reflection.** `@variants(T)` is a compile-time constant of type `[N]T` holding every variant of the simple enum `T` in declaration order, so `for d in @variants(Dir)` visits each variant and `@variants(Dir).len` counts them. `T` must be a concrete type (not a type parameter). `@variant_name(x)` gives the name of the active variant of any enum value `x` as a `string`, as written in the declaration and without the dot: `@variant_name(Dir.E)` is `"E"`. It evaluates `x` once. Neither applies to an untagged `union` (§5.11.1).

```
for d in @variants(Dir) { print("{} ", @variant_name(d)) }    // N E S W
```

- **Layout.** An enum is laid out as a struct `{ tag: TagType, payload: P }` where `P` is an untagged union of all payload types (size = maximum payload size, alignment = maximum payload alignment). A simple enum is just its tag.
- **Spread.** `..E` in an enum body, for an enum type `E`, declares every variant of `E` there, in `E`'s order, with the same names and payload types; they take the next tag values (`E`'s explicit tag values are not carried over). A name that `E` and the enum both declare is a compile error, and so is an enum that includes itself. The enum **includes** `E`, and every enum that `E` includes, so that a value of `E` lifts into it variant by variant (§10.6). A named enum is still a distinct nominal type: a spread copies variants, not identity.

```
ReadError :: enum { NotFound(string), Denied, Io(IoError) }
LoadError :: enum { ..ReadError, ..ParseError, Missing }   // NotFound, Denied, Io, the variants of ParseError, Missing
```

*Rationale:* an error type that composes others either nests them (`Read(ReadError)`), so that a caller matches two levels and the variants of `ParseError` are no longer at hand, or repeats their variants and converts by hand. Spreading keeps one flat enum, written once, whose values the inner errors lift into by name.

#### 5.11.1 Untagged unions

`union { a: A, b: B }` is an untagged union with C layout: all fields at offset 0; size and alignment are the maximum. Fields are separated by `,`, and every field has a type. Bound to a name it is nominal, and anonymous elsewhere, like a struct (§5.10). It has no tag, cannot be matched or compared with `is`, and is constructed with exactly one named field: `U(a: x)`. Reading a field other than the one most recently written reinterprets its bytes (as `bits` does); doing so with a field type that is not plain-data is undefined behavior if the bytes are not a valid value of that type.

### 5.12 Optionals

`?T` holds either a value of `T` or `null`. `T` may be any type, including another optional: `??T` has two distinct "absent" values (§10.1).

**Layout.** If `T` is a non-null pointer kind (`^T`, `^const T`, `[^]T`, `[^]const T`, `rawptr`, `cstring`) or a function pointer `^fn(...)`, then `?T` has the layout of `T` with null as address 0. For every other `T`, the layout of `?T` is unspecified (implementations may use spare bits of `T`), and `?T` is not C-compatible.

### 5.13 Results

`E!T` holds either a success value of type `T` or an error value of type `E`. `E` may be any type, though it is conventionally an enum. `!` in a type is right-associative and binds looser than prefix type operators: `E!?^T` is `E!(?(^T))`. The error side may not be an optional without parentheses: `?E!T` is a compile error, written `?(E!T)` for an optional result or `(?E)!T` for a result whose error is optional, since either reading is natural (as with mixing `and` and `or`, §7.8). Layout is unspecified.

### 5.14 Function types

There are two kinds of function type.

| Type | Kind | Captures | Effects |
| --- | --- | --- | --- |
| `fn(params) -> R needs E` | **function**: second-class (§11.6) | may capture locals by reference | `E` are handled by whoever calls it; any others it performs are handled where it was written |
| `^fn(params) -> R needs E` | **function pointer**: first-class | none | exactly `E`, handled by whoever calls it |

`-> R` may be omitted when `R` is `()`. `needs E` is omitted when the set is empty. Parameter names in function types are optional and are not part of the type; parameter types, the return type, and the effect set are. A function pointer type also has a calling convention, `.C` unless written otherwise (§19.2); it too is part of the type.

A function pointer is one code address in size, C-compatible when its signature is (§19.1), and comparable with `is`. A top-level or nested named function (both capture nothing) converts to either kind. A function literal converts to a function pointer only if it captures nothing.

### 5.15 Effect, handler and continuation types

- An `effect` literal creates a new nominal **effect type** (§12.1). Effects are not types of values; they appear in effect sets and `with`.
- A `handler` literal has an anonymous second-class type (§12.5).
- `cont(T)` is the type of a one-shot continuation that expects a value of type `T` (§14.2).

### 5.16 Ranges

`a..b` has type `Range(T)` and `a..=b` has type `RangeIncl(T)`, where `T` is an integer type (or, for `Range`, any type with `Ord`). Both are predeclared structs with fields `lo` and `hi`. They are ordinary values: they can be stored, passed, iterated (§13.3), used with `in`, and used to slice. `a[r]` with `r: Range(usize)` (or `RangeIncl(usize)`) is `a[r.lo..r.hi]` (or `a[r.lo..=r.hi]`). When a range expression is used as a value rather than directly in `for`, `in` or slicing, its `T` comes from the expected range type if there is one, and otherwise from the bounds; untyped bounds that nothing else fixes take `usize` at that point (§6.1).

### 5.17 `never`

`never` has no values. An expression of type `never` does not complete normally: `return`, `break`, `continue`, `resume`, a call to a function returning `never`, a `while true` loop with no `break`, and a `match` all of whose arms are `never`. `never` coerces implicitly to every type.

### 5.18 Type identity

- Predeclared types, arrays, slices, pointers, optionals, results, function types, tuples and anonymous `struct`, `enum` and `union` types are **structural**: two such types are the same iff they are built the same way from the same types (for arrays, also the same length; for anonymous types, the same names in the same order, and for anonymous enums the same tag type and values).
- A `struct`, `enum` or `union` literal bound to a name (§3.5), and every `effect` literal, is **nominal**: each such literal is a distinct type, even if two are written identically.
- An instantiation of a generic type `G(a1, …)` is identified by `G` and its arguments: type arguments compare by identity, value arguments compare with `is` — except function arguments, which compare by the identity of the named function they denote (§16.4).
- An alias is the same type as what it names.

### 5.19 Plain-data types

A type is **plain-data** if every bit pattern of its size is a valid value: integer and float types; plain `#bits` structs (§5.10.5); arrays, tuples and structs whose elements and fields are all plain-data. (Padding bytes are ignored.) Plain-data types are the ones that may be initialized with `---` (§4.4), reinterpreted with `bits` (§6.6), and read from an untagged `union` without restriction.

---

## 6. Literals, constants and conversions

### 6.1 Typing literals

An integer, float or character literal without a suffix is **untyped**: it denotes an exact number, and its type is determined by **literal inference** within the enclosing function body (or the enclosing top-level declaration).

**Literal inference.** Each untyped literal *L* is given a fresh type variable α\_L, restricted to integer types (for integer and character literals), or to float types (for float literals). Type variables are unified with each other and with concrete types by the ordinary typing rules, wherever a type equality is required:

- a variable binding `x := L` gives `x` the type α\_L, so later uses of `x` constrain it (an immutable `x :: L` is an untyped constant instead, §6.2);
- the two operands of a binary operator (other than a shift), the two bounds of a range, both sides of an assignment and of a comparison, the arms of an `if`/`match` expression, and the operand of `in` and its element type must have equal types;
- a coercion site (§6.4) whose target type is known fixes the variable to that type (no widening is inferred: the variable becomes exactly the target type). If the target is `?T` or `E!T` (possibly nested), the variable becomes `T`, the type that the wrapping coercion starts from;
- the amount operand of a shift (§7.4.3), an index (§7.9) and a slicing bound need not equal any other type; a variable used there is restricted to unsigned integer types.
- a `match` scrutinee (or part of one) that integer literal or range patterns test is restricted to integer types; the patterns' values and the `match`'s exhaustiveness are checked against the final type, so a later expression may still fix it (`a := 1; match a { … }; n: u8 = a` makes `a` a `u8`).

Inference considers the whole function body at once; the order of its elements does not matter. After unification, every variable that is still unresolved takes its **fallback**: `usize` if it was created for, or unified with, a range bound, an array length, an index, a slicing bound or a shift amount (anything that counts or positions); otherwise `i32` for an integer variable and `f64` for a float variable. A few constructs need a variable's type while the body is still being checked, and there the variable takes its fallback early, from the constraints met so far: `@type_of` (§20.3), an intrinsic whose operation depends on the type a pointer points to (`@atomic_add(&x, …)`, `@volatile_load`), a format argument whose placeholder has a spec (`{:x}`, §21.6.1; `{}` formats by the final type), the handler value of `with` (§12.7), `expect_eq` (§21.6) and a type parameter that only literals determine (§16.2). Later uses must then agree with that type, and the program is rejected, not reinterpreted, wherever the whole-body rule would have chosen differently: `x := 0; T :: @type_of(x); y: u8 = x` is an error because `x` is already `i32`, and so is `n := 0; print("{:x}", n); for i in 0..n { … }`, where the range bound would have made `n` a `usize`. The error names the place that fixed the type; annotating the variable (`n: usize = 0`) resolves it. Then each literal is checked against its final type:

- An integer literal must be exactly representable in its type. If the type is a float type, the integer must convert exactly: the float holds the integer itself, whatever its size (`x: f32 = 16777216` and `x: f64 = 1 << 60` are fine; `x: f32 = 16777217` is a compile error, and `16777217.0` is how to ask for the nearest `f32`).
- A float literal at a float type is rounded to nearest-even; it is a compile error if the result is infinite. A float literal can never have an integer type (`3.0` cannot be an `i32`).

A suffix (`200u8`, `1.5f32`) fixes the type directly.

```
count := 0;                    // usize: fixed by the comparison below
while count < items.len { count += 1 }
total := 0;                    // i32: nothing else constrains it
scale := 1.5;                  // f64
for i in 0..10 { ... }         // usize, unless i is used at another type
mask := 0xff; b: u8 = ...; if b & mask is 0 { ... }   // u8
```

*Rationale:* this is unification restricted to literals. It keeps `count := 0` working in every common case while never converting between types implicitly: the variable gets one type, and a literal that doesn't fit it is an error, not a wrap.

### 6.2 Untyped constants

An immutable binding without a type annotation whose initializer is an **untyped constant expression** — built only from untyped literals, other untyped constants, the arithmetic operators `+ - * / % << >> & | ~` and unary `-`, comparisons, and parentheses — is an **untyped constant**:

```
PAGE :: 4096
MASK :: PAGE - 1
PI   :: 3.14159265358979323846
TAU  :: 2 * PI
```

Its value is computed exactly (integers are unbounded in principle, but an integer, or the numerator or denominator of a rational, of more than 2^22 bits is a compile error; float-valued expressions are exact rationals; `/` on two integer values is truncating integer division; mixing an integer and a float value makes a float value). A float value also has a sign when it is zero, as in IEEE arithmetic: unary `-` flips it, so `-0.0` is negative zero; a product or quotient whose exact value is zero is negative when exactly one operand is negative (counting negative zero); a sum or difference whose exact value is zero is negative zero only when it is `-0.0 + -0.0` or `-0.0 - 0.0`. Comparisons treat both zeros as equal. Each *use* of the constant is treated as if its exact value were written there as a literal, typed by literal inference (§6.1). `x: u8 = PAGE` is a compile error (4096 doesn't fit).

Untyped constants are permitted at top level and as locals. A typed constant states its type: `MAX: usize : 4096`.

### 6.3 Typed constants and the meaning of `::`

`x :: e` where `e` has a type, and `x: T : e`, are typed immutable bindings (§4.1). At top level the initializer is evaluated at compile time; locally it is evaluated at compile time if it can be (§17.2).

`x: T : e` gives the binding type `T`, and `e` is coerced to it (§6.4), exactly as in the mutable `x: T = e`: `MAX: usize : 4096`, `SCALE: f64 : 1 << 60`, `TABLE: [4]u8 : [4]u8(1, 2, 4, 8)`. An untyped constant expression given a type is evaluated exactly first (§6.2), then typed: `SCALE` is 2^60, not a shift of `f64`s. `x :: T(e)` means the same when `T(e)` is a conversion (§6.5), and the annotation is preferred where a conversion is written only to choose the binding's type.

*Rationale:* the two binding forms differ only in their last character, `:` for immutable and `=` for mutable, with or without a type between the colons; `x :: e` is `x: T : e` with `T` inferred, as `x := e` is `x: T = e`.

### 6.4 Implicit coercions

Gamma has no implicit conversions between different numeric types in expressions. Binary operators require operands of the identical type (§7.4); the one exception is the right side of a compound assignment (§4.7). The following coercions happen implicitly at **coercion sites** only: initialization of a binding, assignment, argument passing (including named and spread arguments), return, field values in constructors, the right operand of `or` (§7.8), the operand of a `break` that supplies the value of a `with` or `for` (§12.7, §13.2), and arms of `if`/`match` expressions joined to a known result type.

| From | To | Rule |
| --- | --- | --- |
| `uN` | `uM`, M ≥ N | widening |
| `uN` | `iM`, M ≥ N + 1 | widening |
| `iN` | `iM`, M ≥ N | widening |
| `uN`, N ≤ 32 | `usize` | see note |
| `uN`, N ≤ 31; `iN`, N ≤ 32 | `isize` | see note |
| `fN` | `fM`, M > N | exact |
| `T` | `?T` | wrap present |
| `T` | `E!T` | wrap success |
| `never` | any | |
| pointer forms | see §5.5 | const-adding, array-to-slice, to `rawptr` |
| `?S`, `E!S` | `?T`, `E!T` | when `S` becomes `T` only by gaining `const` (§5.5), at any depth of `?` and `!`: `?[]u8` → `?string`, `E!^T` → `E!^const T`. The two have one representation, so nothing is converted |
| `[N]T` | `[]const T` | a slice of the whole array; a temporary array is held as in §15.1 |
| `^Outer` | `^S` | embedding (§5.10.3) |
| struct embedding a `[]T`, or a pointer to one | `[]T`, `[]const T` | the embedded slice (§5.10.3) |
| anonymous struct | named struct | the same fields: names, types and order, all visible from the site (§5.10.1) |
| anonymous enum | named enum | the same variants: names, payloads and tag values, in the same order, and the same tag type (§5.11) |
| named or nested function | function, function pointer | §5.14 |
| `^fn(...) needs A` | `^fn(...) needs A + B` | effect subsumption (§12.3) |

Note on `usize` and `isize`: Gamma targets have a pointer width of at least 32 bits, so these widenings are lossless on every target. `usize` and `isize` never widen implicitly to a fixed-width type, and wider fixed-width types never widen to them, because whether that is lossless depends on the target.

Coercions do not chain, with one exception: any number of wrap-present / wrap-success steps may follow at most one other coercion (`u8` → `?u16` and `T` → `??T` are allowed).

### 6.5 Lossless conversion: `T(x)`

`T(x)` with a single positional argument is a **conversion** when `T` is not a composite type: a struct, union, tuple or array type. For those, `T(…)` is always construction (§7.11), so one composite is never converted to another: `(i64, i64)(..p)` builds a tuple from `p: (i32, i32)`, coercing each element, and `B(..a)` builds a struct `B` from the fields of `a`. When `x` coerces to `T` implicitly (§6.4), the conversion is that coercion: `string(buf)` with `buf: []u8`. Otherwise it is permitted exactly when the conversion is lossless for every value of the source type, and is a compile error otherwise:

| `x: S` | `T(x)` permitted when |
| --- | --- |
| integer | `T` is an integer type that contains every value of `S` |
| integer | `T` is a float type whose significand holds every value of `S` (`u24`/`i25` → `f32`, `u53`/`i54` → `f64`, `u11`/`i12` → `f16`) |
| float | `T` is a wider float type |
| `bool` | `T` is an integer type (`true` → 1, `false` → 0) |
| enum (§5.11) | `T` is its tag type, or an integer type its tag type widens to; the value is the tag, without any payload |
| plain `#bits(U)` struct (§5.10.5) | `T` is `U` |

The reverse of the last row, from `U` to a plain `#bits(U)` struct, is the construction `Mode(..u)` (§7.11), since a struct type is constructed, never converted to.

`T` is any type: a name, an applied generic type (`Pair(i32)(a: 1, b: 2)`), a type with a prefix (§A.7 rule 12) or a parenthesized type, which is how a function type or a `struct`, `enum` or `union` literal is converted to or constructed: `(^fn() -> i32)(f)`, `(struct { a: i32 })(a: 1)` (§A.7 rule 8). `T` is the expected type of `x`, so `Dir(.N)` and `(^fn() -> i32)(f)` need no other context; among numeric types, though, only a literal takes its type from `T` (below).

For `usize` and `isize` the rule is applied against every supported target (pointer width ≥ 32): `usize(x)` is permitted for `x: uN` with N ≤ 32, and so on. Converting between `usize`/`isize` and wider fixed-width types uses the methods of §6.6.

When the type of `x` is still a literal type variable (§6.1), `T(x)` with an integer type `T` fixes the variable to `T`, like a coercion site, and the conversion does nothing. With a float type `T`, only an expression made of literals takes `T` (`f64(1 + 2)` is the `f64` 3.0); a variable keeps its own integer type and is converted from it, so `for i in 0..n { f64(i) }` converts from `usize` and needs `i.to(f64)`.

### 6.6 Lossy and reinterpreting conversions

Every conversion that can lose information is a named builtin method. `T` is a type argument.

| Method | On | Meaning |
| --- | --- | --- |
| `x.to(T)` | integer → integer | the same value at `T`; **checked**: it must fit `T` |
| `x.wrap(T)` | integer → integer | the value modulo 2^bits(T), as `T`: keep the low bits of the two's-complement representation, which sign-extends a negative signed `x` when `T` is wider (`i8(-1).wrap(u32)` is `0xFFFF_FFFF`); always defined |
| `x.trunc(T)` | float → integer | round toward zero; **checked**: the result must fit `T` and `x` must not be NaN |
| `x.round(T)` | float → integer | round to nearest, ties to even (`2.5.round(i32)` is 2); checked as above |
| `x.floor(T)`, `x.ceil(T)` | float → integer | checked as above |
| `x.to(F)` | integer → float, float → float | the nearest value of float type `F` (ties to even); overflow gives ±∞; never traps |
| `x.checked(T)` | integer → integer | `?T`: `null` if the value doesn't fit |
| `x.checked(T)` | float → integer | `?T`: `null` if not integral or doesn't fit |
| `x.sat(T)` | integer → integer, float → integer | clamp to `T`'s range; NaN → 0 |
| `x.bits(T)` | plain-data, `bool` or `#bits` struct → plain-data | reinterpret the bytes; `@size_of` must match |
| `p.cast(P)` | pointer → pointer | change pointee type, constness, or pointer kind; checked: the address must be suitably aligned for `P`. A function pointer converts only to another function pointer type with the same calling convention and number of parameters, whose parameters and result are each the same type as before or both pointers (to any pointee, including `rawptr`; `?` on both or neither); the effect sets may differ. Other signatures are a compile error. Calling the result is undefined if the pointee types make the callee misuse its arguments (so a `^fn(arg: ^T)` called as `^fn(arg: rawptr)` must be called with a `^T`) |
| `p.addr()` | pointer → `usize` | the address |
| `n.to_ptr(P)` | `usize` → `?P` | the pointer with address `n`; `null` if `n` is 0 |

The integer narrowings mirror the overflow flavors of the operators (§7.4.2): `to` is the plain, checked one, `wrap` the `%` one, `sat` the `|` one and `checked` the `?` one. The roundings `trunc`, `round`, `floor` and `ceil` convert floats only; on an integer they are an error that names `to` and `wrap`.

*Rationale:* the conversion written most often is the one that says "this fits", and it is checked, like `+`; keeping the low bits is the deliberate case, and `wrap` names it. A single name for both, as C's cast and Rust's `as` have, hides which one a program meant.

`bits` accepts `bool` and any `#bits` struct as a source but not as a target, and accepts no non-plain-data target, so it can never create an invalid value. `cast` between `?P` types maps null to null.

In a Safe build (§18.7) an address is not a pointer: a pointer made by `to_ptr` has the right address but grants access to no object, so accessing memory through it traps, even when the address came from `addr` of a valid pointer.

### 6.7 Conversions that do not exist

There is no implicit or `T(x)` conversion from integer to `bool` (write `x is not 0`), from `bool` to anything but integers, from integers to enums (use `?E(x)`, which is `null` for an integer that is not a tag, §5.11), from slices to pointers (use `.ptr`), from arrays to slices (take a pointer or slice explicitly), or between distinct named struct types (construct one: `B(..a)`).

---

## 7. Expressions

### 7.1 Evaluation order

Operands, arguments, constructor fields, array elements and tuple elements are evaluated **left to right**, each completely (including its side effects) before the next begins. The exceptions are the short-circuit operators `and` and `or`, and the conditional constructs. In a sequence `a; b` (§8.1), `a` is evaluated before `b`. The callee of a call is evaluated before its arguments. For an assignment, see §4.7.

### 7.2 Places

A **place** is an expression that denotes a storage location: a variable or parameter name, `p^`, `e.f` where `e` is a place or a pointer (auto-deref), `a[i]` where `a` is a place of array type or any slice or many-pointer, and a parenthesized place.

A place is **mutable** if it is rooted in a mutable variable (through fields and array elements), or is reached through a non-`const` pointer, slice or many-pointer (`p^`, `p.f`, `s[i]`, `m[i]`). Assignment, compound assignment and `&` producing a non-`const` pointer require a mutable place. `&` of an immutable place gives a `const` pointer; `&` of a non-place expression is a compile error (no implicit temporaries are materialized), with one exception: when `&e` is itself an argument of a call whose parameter has type `^const T`, a non-place `e` is held in a temporary for the duration of the call, as for a method receiver (§7.10): `trace(&transpose(&m))`. This holds in every argument position of a call whose parameter has that type: positional, named (in any order, so `trace(opts: o, m: &transpose(&m))` too), generic, method, indirect and operation calls. Where a pointer `^T` or `^const T` is expected, the operand of `&` is checked with `T` expected, so a variant or tuple takes its type from it: `area(&.Circle(2.0))`. The pointer is valid only during the call; storing it (`p := &f()`, a tuple or struct field) or passing it for a `^T` (mutable) parameter is still an error. Arrays need no such exception: an array stands for a `[]const T` at every coercion site (§6.4), arguments included, as a slice of the whole array, and a temporary array is held until the end of its block (§15.1): `total(scores)`, `total([_]i64(1, 2, 3))`, `opts := Options(flags: [_]string("-O2", "-g"))`. A `[]T` parameter still needs an explicit `a[..]` of a mutable place, so that passing an array for mutation is visible at the call. An enum-indexed array (§5.6.1) always needs `a[..]`.

These rules follow one principle: **mutation of an argument is visible at the call.** An argument passed for read-only access (`^const T`, `[]const T`) may be a temporary or an array, which the compiler adapts, since nothing can change through it; an argument passed for mutation must be a mutable place, written explicitly (`&x`, `a[..]`). The same holds for any value that is not an argument: a `[]const T` binding or field may be given an array, a `[]T` one only a slice of a mutable place. The one exception is the receiver of a method call (§7.10), which is the subject of the call: `names.push(x)` visibly acts on `names`.

### 7.3 Operator summary

Precedence, tightest first. Operators on one level associate left-to-right unless stated.

| Level | Operators | Notes |
| --- | --- | --- |
| 1 | `e?` `e!` `e^` `e(args)` `e[i]` `e[i..j]` `e.name` `e.0` | postfix; `e?` and `e!` unwrap (§10.3) |
| 2 | `-e` `~e` `&e` `!e` `try e` | prefix; `!e` makes an error value (§10.2) |
| 3 | `*` `/` `%` and `*% *| *?` | |
| 4 | `+` `-` and `+% +| +? -% -| -?` | |
| 5 | `<<` `>>` and `<<% <<| <<?` | non-associative; see §7.4.3 |
| 6 | `&` `|` `~` | bitwise; see §7.4.4 |
| 7 | `..` `..=` | non-associative |
| 8 | `is` `is not` `in` `not in` `<` `<=` `>` `>=` | non-associative |
| 9 | `not` | prefix |
| 10 | `and`, `or`, `e or x => d`, `e and x => d`, `e or { cases }`, `e and { cases }` | one kind per chain (mixing requires parentheses); §7.8, §10.4 |
| 11 | `p := e`, `p :: e`, `p: T = e`, `p: T : e`, `e = e`, `e op= e`, `p := e else d` | bindings and assignment (§4, §8.2); non-associative; type `()` |
| 12 | `a; b` | sequence (§8.1); right-associative |

Below every level is `,`, which separates the items of a list (§2.8) and is never an operator: `f(a; b, c)` passes two arguments, the first of them a sequence.

**Bodies after `=>`.** The body of a function literal `fn(…) => e`, of a conditional branch `if c => e` (§8.2), and of a capture `x or e => d` (§10.4), and the operand of `return` and `break` (§8.7), extend over every operator but `;`: they stop at `;`, `,`, `else` and a closing bracket, so `if c => n += 1` and `fn(x) => total += x` assign, and `x or e => log(e); fallback` is `(x or e => log(e)); fallback`. A body that needs a sequence parenthesizes it or is a block. The body of a match arm or a case is an item of its comma-separated list and may be a whole sequence.

**Mixing `and` and `or` requires parentheses**, as does mixing different bitwise operators and combining shifts with arithmetic. These are the C precedences most often misread; Gamma makes them compile errors instead of choosing.

**Binary `~` is exclusive-or.** It is the one operator that does not keep its C meaning, because `^` is the pointer sigil. Unary `~` is complement, as in C.

**Two-word operators.** `is not` and `not in` are single operators. After `is`, the word `not` always begins `is not`; before `in`, it always ends `not in`. Like every token, their words may be separated by any whitespace, newlines included (§2.8).

**Type operators.** In type expressions, the prefix forms `?T`, `^T`, `^const T`, `[]T`, `[]const T`, `[N]T`, `[^]T`, `[^]const T` apply to the entire type that follows (so `?^T` is `?(^T)` and `[]?u8` is a slice of `?u8`). The infix `E!T` is right-associative and looser than every prefix form: `E!?^T` is `E!(?(^T))`. A type expression used as a value argument (`list(?u8)`) parses the same way.

**Forms after `or` and `and`.** After `or` or `and`: an identifier immediately followed by `=>` begins a capture (§10.4); `{` begins a case block if its first element is a pattern followed by `=>` or `where`, and an expression block otherwise (§10.4); anything else is the right operand. After `else`, which follows only an `if` branch or the pattern binding of a let-else (§8.2): `if` continues an `if` chain, an identifier followed by `=>` begins an error capture of a binding condition (§8.2), and anything else is the `else` branch or fallback.

### 7.4 Arithmetic

#### 7.4.1 Operand types

Binary arithmetic and bitwise operators require both operands to have the same type (an untyped literal or constant takes the other operand's type, §6.1). The result has that type. (In a compound assignment the right operand may be a narrower numeric type, §4.7.) Integer operators apply to integer types; `+ - * /` and unary `-` also apply to float types; `%` does not apply to floats (use `math.rem`). Unary `-` applies only to signed integers and floats. Bitwise operators apply to unsigned and signed integers (as bit patterns) and to plain `#bits` structs (§5.10.5; on the underlying integer, so fieldwise).

A unary `-` applied directly to an untyped literal is part of the literal for typing purposes: `-128i8` and `x: i8 = -128` are valid.

#### 7.4.2 Overflow flavors

For `+ - * <<` on integers:

| Form | Result type | On overflow |
| --- | --- | --- |
| `a + b` | `T` | **checked** (§18): traps; in Fast builds, unspecified value |
| `a +% b` | `T` | wraps modulo 2ᴺ |
| `a +| b` | `T` | saturates to `T`'s minimum or maximum |
| `a +? b` | `?T` | `null` |

**Chaining `?` flavors.** An operand of `+? -? *?`, or the left operand of `<<?`, may itself be `?T`, so `a *? b +? c` needs no parentheses or `or` between steps. Both operands are evaluated, left to right; if either is `null` the result is `null`, otherwise the operator applies to the values. The other flavors and the unflavored operators never take optional operands: `a *? b + c` is a compile error.

Overflow means the mathematical result is not representable in `T`. For `<<`, overflow means any bit shifted out differs from the result's sign bit (for signed) or is 1 (for unsigned); `<<%` discards shifted-out bits; `<<|` saturates; `<<?` gives `null`.

Unary `-x` overflows only for the minimum signed value; it is checked like `+`.

#### 7.4.3 Shifts

`a << n` and `a >> n` require `n` to be an unsigned integer type of any width (it need not match `a`'s type). The shift amount must be less than the width of `a`'s type; this is **checked** for all flavors (in Fast builds a too-large shift gives an unspecified value). `>>` on signed integers is arithmetic (sign-filling); on unsigned, logical. `>>` never overflows and has no flavors.

A shift may not be an operand of `*`, `/`, `%`, `+`, `-` or another shift without parentheses, and none of those may be an operand of a shift without parentheses: `1 << n - 1` is a compile error; write `(1 << n) - 1` or `1 << (n - 1)`.

#### 7.4.4 Bitwise

`a & b` is and, `a | b` is or, `a ~ b` is exclusive-or, `~a` is complement. A chain may use only one of `&`, `|`, `~`; `a & b | c` is a compile error.

#### 7.4.5 Division

`a / b` and `a % b` on integers truncate toward zero; `a % b` has the sign of `a`, and `(a / b) * b + a % b is a`. Division by zero, and `MIN / -1` / `MIN % -1` for signed types, **always trap, in every build mode**. There are no flavored division operators.

Float division follows IEEE 754 (division by zero gives ±∞ or NaN; it does not trap).

#### 7.4.6 Vector operators

Arithmetic and bitwise operators do not apply to arrays: on an array of any length they would be a hidden loop (P2). They apply to vectors, whose operations are single instructions, and to math vectors, whose operations are at most four scalar operations (§7.4.7).

On vectors (§5.6.2) every operator applies lane by lane, with the rules and checks of the scalar operator for each lane; the two operands have the same vector type (a scalar is never spread over the lanes: use `V(..x)`), except that a shift takes one scalar amount for every lane.

| Operators | Lanes | Result |
| --- | --- | --- |
| `+ - *` and their `%` and `\|` flavors, unary `-` | numeric (the flavors and `%`, `\|`: integer; unary `-`: signed or float) | the vector type |
| `/` | float | the vector type |
| `& \| ~`, unary `~`; `<< >>` (and `<<%`) by a scalar amount | integer; `& \| ~` also `bool` | the vector type |

`/` and `%` on integer lanes do not exist: no target divides integer lanes in one instruction, so the cost would be hidden (P2); divide lanes one by one. The `?` flavors do not exist, since a lane cannot be absent, and `and`, `or`, `not` and `in` take `bool` values, not masks: combine masks with `&`, `|` and `~`. `is` and `is not` compare whole vectors (§7.6); lanes are compared by the `lanes_*` methods (§5.6.2), so that a word always gives `bool` (§1).
#### 7.4.7 Math-vector operators

On math vectors (§5.6.3), the operands of `+`, `-`, `*` and `/` have the same type, except that `*` also takes a scalar of the element type on either side and `/` one on the right (an untyped literal takes the element type: `2 * v`, `v / 2`).

**Math vectors** apply each operator element by element, with the rules and checks of the scalar operator for each element (§7.4.1–§7.4.5), and give the math vector type: `+ - *` and their `%` and `|` flavors, unary `-`, `/` and `%`, and for integer elements the bitwise operators and shifts by one scalar amount. A scalar operand of `*` or `/` takes part in every element's operation. The `?` flavors do not exist, since an element cannot be absent.

Compound assignment works as for scalars (§4.7): `v *= 2`, `v += w`.

### 7.5 Comparison

`< <= > >=` apply to two operands of type `bool` (`false < true`), the same integer type, the same float type (IEEE ordered comparison: false if either is NaN), the same simple enum type (compared by tag value), the same many-pointer type (which must point into the same allocation, §18.4), or the same tuple, array or slice type whose element types are all `bool`s, integers, floats, enums, or (recursively) such tuples, arrays and slices. Vectors and math vectors are not ordered (§5.6.2, §5.6.3).

Tuples, arrays and slices (including `string`) compare **lexicographically**: find the first index `i` at which element `i` of `a` is not `is`-equal to element `i` of `b`; then `a < b` is element `i` of `a` `<` element `i` of `b`. If there is no such position, the shorter is less (tuples and arrays of one type have equal length, so they are equal). `a <= b` is `a < b or a is b`; `>` and `>=` are the mirror images. Strings therefore compare bytewise. Structs are deliberately **not** ordered: their field order records layout, not priority. To order structs, order a tuple of keys (`sort_by_key`, §21.3).

Comparisons do not chain: `a < b < c` is a compile error.

### 7.6 Equality: `is`

`a is b` and `a is not b` give `bool`. `is` is **value equality**, defined by type:

| Type | `a is b` when |
| --- | --- |
| integers, `bool` | same value |
| floats | IEEE equality: `nan is nan` is false, `0.0 is -0.0` is true |
| pointers of every kind, function pointers | same address |
| arrays, vectors, tuples, structs | every element/lane/field pair is `is`-equal (padding is ignored) |
| slices (including `string`) | same length and every element pair is `is`-equal: **content**, not address |
| enums | same tag, and payloads are `is`-equal |
| `?T` | both `null`, or both present and the values are `is`-equal |
| `E!T` | both errors with `is`-equal error values, or both successes with `is`-equal values |
| `type` (compile time) | same type |

Comparing slices by content is the one place where `is` looks through a value to memory it points to. It is a deliberate exception to P1's view of a slice as a `(ptr, len)` pair, so that `name is "admin"` means what it says; to compare the pairs, compare the fields (`a.ptr is b.ptr and a.len is b.len`).

`is` is not defined for second-class function values, handlers, continuations, untagged `union`s, or any type containing one. Comparing a struct with private fields is allowed everywhere.

**Pattern tests.** If the right operand of `is` is a *pattern form* that is not itself a value — a variant with `_` in its payload (`.Circle(_)`), a variant name whose payload is omitted (`.Circle`), `null` for optionals (which is also a value), or an error pattern `!p` where `p` is `_` or one of these — then `is` tests whether the left operand matches the pattern. A pattern on the right of `is` may not bind names; `s is .Circle(r)` is a compile error (use `if .Circle(r) := s`).

**`is not`** is one operator. Because `not` binds looser than comparisons, an operand of `is` cannot start with `not`; `a is (not b)` needs parentheses.

### 7.7 Membership: `in`

`x in c` and `x not in c` give `bool`:

| `c` | `x in c` when |
| --- | --- |
| `Range(T)` `lo..hi` | `lo <= x and x < hi` |
| `RangeIncl(T)` `lo..=hi` | `lo <= x and x <= hi` |
| array, slice, struct embedding a slice (§5.10.3) | some element `e` has `e is x` |
| tuple | some element `e` has `e is x` |

The tuple form is written inline: `c in ('\n', '\r')`, `d in (.N, .S)`. `x` and the members are compared at one type, found as for the branches of an `if` (§7.12): for an array or slice, the element type, to which `x` must coerce (§6.4); for an inline tuple, the first of `x`'s type and the members' types to which all the others coerce; for a tuple value, the type of its elements, or their join to which every element converts as in `for` (§8.4), so that with `p: []u8` both `p in ("get", "put")` and `p in names` (`names: []string`) compare `string`s. When `x` is an optional or a result, the members of an inline tuple convert to its type as the right operand of `is` does (§7.6): with `c: ?u8`, `c in (' ', '\t')` is true only for a present space or tab, and `null` may be a member. A member may also be a pattern form as on the right of `is` (§7.6): `k in (.Fn(_), .Handler(_), .Type)` is `k is .Fn(_) or k is .Handler(_) or k is .Type`, with `k` evaluated once. When one member is such a pattern, every member must have the shape of a pattern (a variant, a literal, `null`, `_`, an error pattern or a tuple of these), and none may bind a name.

`in` is defined only for these built-in forms, whose test is a comparison or a scan the reader can see. A library container answers membership with a method (`m.contains(k)`), and a generic function that needs a membership test takes it as a function parameter (`has: fn(x: T) -> bool`) or the elements as an iterator (§13.5); see C.8.

### 7.8 Logical operators

`not` takes and gives `bool`. `and` and `or` short-circuit, and work on `bool`s, optionals and results:

| `a or b` | `a and b` |
| --- | --- |
| `a` if it succeeds, else `b` | `b` if `a` succeeds, else `a`'s failure |

A `bool` succeeds when it is `true`, an optional when it is present and a result when it is a success. On two `bool`s they are the familiar logical operators. On optionals and results they are the fallback and the chaining of §10.4, where their typing is given: the right operand of `or` may be a plain value (`x or 0`), while both operands of `and` must fail the same way. A `bool` operand of `and` or a left operand of `or` takes only another `bool`: `x or false` with `x: ?bool` is a fallback giving `bool`, but `flag and opt` with `flag: bool` is an error (write `if flag => opt else null`).

Mixing `and` and `or` in one expression requires parentheses, including inside a capture body (§10.4). There are no truthy values: conditions must be `bool` (or binding conditions, §8.2).

### 7.9 Indexing and slicing

- `a[i]` where `a` is an array, a pointer to an array, or a slice: `i` must have an unsigned integer type. The access is **checked**: `i < len`.
- `a[e]` where `a` is an enum-indexed array `[E]T` or a pointer to one: `e` must have type `E`. The access needs no check, since every value of `E` has an element (§5.6.1).
- `p[i]` where `p` is a many-pointer: unchecked.
- `a[lo..hi]`, `a[lo..=hi]`, `a[lo..]`, `a[..hi]`, `a[..]` give a slice. Open-ended ranges are allowed only here. `a` must be an array, a pointer to an array, a slice, or a many-pointer (for which both bounds are required). Checked: `lo <= hi <= len`. The result is `[]const T` if `a` is an immutable place, a `const` view or a temporary array, `[]T` otherwise. A temporary array (`[_]i64(1, 2, 3)[1..]`) is held until the end of its block (§15.1); its slice is read-only, since nothing else names the array to see a change.
- **Constant bounds.** An index or slice bound written with integer literals and constants (§6.2, §6.3), combined only by plain `+`, `-`, `*`, `/` and `%`, has a value known at compile time, and a check that this value is certain to fail is a compile error: an index `i` with `i >= len`, or a slice bound past `len`, where `a` has a fixed length (an array or a pointer to one: `a[5]` on a `[4]i32`), and a slice whose bounds give `lo > hi` (`a[3..2]`), on any base. Only what the check would trap on is rejected: `a.get(5)` stays `null`, and any other index is checked at run time.
- `a.get(i)` on arrays and slices gives `?T` (the element value) without a check failure; `a.get_ptr(i)` gives `?^T` (or `?^const T`).

Indexing a `string` gives a `u8`.

### 7.10 Field access and method calls

`e.name` is resolved in this order:

1. If `e` has (after at most one auto-dereference of `^S`/`^const S`) a struct or tuple type with a field `name` — including a field promoted by `using` — it is that field.
2. If `e` is a slice, array, integer, float, pointer, enum, optional, result, or range value and `name` is a builtin method of that type (§21.3), it is that method.
3. Otherwise, `e.name(args)` is a **method call**: let `S` be `e`'s type with at most one pointer level removed, and `M` the module that declares `S` (for a generic instantiation, the module declaring the generic). The **method candidates** named `name` are the function `S.name` declared in `S`'s namespace (§3.4), the top-level function `name` of `M`, and each operation `name` of an effect declared in `M`, whose first run-time parameter has type `S`, `^S` or `^const S` (§12.1). If the candidate is visible at the call site, the call means calling it with `e'` first, where `e'` is `e` adjusted by the receiver rules below: `f.read(buf)` is `Fs.read(f, buf)`. Otherwise it is a compile error.
4. If no field or candidate is found and `e` is a struct embedding a slice, `name` is looked up on that slice by rules 1 and 2 (§5.10.3).

A type has at most one method candidate of each name, and a struct type may not have both a field and a method candidate with the same name: declaring a function or operation `f` in `S`'s module whose first run-time parameter has type `S`, `^S` or `^const S` is a compile error if `S` has a field `f` or already has a method candidate `f`. Finding a method is therefore a lookup, never a choice.

**Receiver rules.** The receiver fills the function's first run-time parameter; compile-time parameters before it are inferred or, if not inferable, bound by the other arguments as in any call (§11.3, §16.2). If that parameter has type `^T` or `^const T` and `e` is a place of type `T`, `&e` is passed (a mutable place is required for `^T`). If the parameter has type `T` and `e` has type `^T` or `^const T`, `e^` is passed. If `e` is not a place and the parameter is `^const T`, a temporary holding `e`'s value is created for the duration of the call and its address passed. If the parameter is `^T` (mutable), `e` must be a mutable place: calling a mutating method on a temporary is a compile error, since the mutation would be lost. No other adjustment is made.

Methods cannot be added to types declared in other modules; write a free function instead. A local type (§3.5) has no methods either: no top-level function can mention it.

### 7.11 Calls and construction

`f(args)` calls `f` if `f` is a function, function pointer, or second-class function value. If `f` denotes a **type**, `f(args)` is construction or conversion:

- A struct type: construction (§5.10.1). Struct construction takes **named** arguments and spreads only; positional arguments are not allowed, so reordering fields can never silently change meaning. `S(x)` with one positional argument is an error, never a conversion (§6.5); `S(..x)` spreads `x`.
- An enum variant `.V(args)` / `E.V(args)`: construction with the payload, which is built from `(args)`: a tuple payload's elements by position, a struct payload's fields by name, and a single payload type from its one value (§5.11).
- An array type `[N]T(e1, …, eN)`: exactly `N` elements; `[_]T(…)` infers `N`; `[N]T(..t)` spreads a tuple of `N` elements, and a tuple type spreads an array the other way: `(T, T)(..a)` for `a: [2]T`. An enum-indexed array `[E]T(V: x, …)` names every variant of `E` (§5.6.1).
- A tuple type: construction from positional arguments and spreads, one value per element; each value coerces to its element's type (§6.4). It is never a conversion, even with one argument (§6.5).
- An untagged `union` type: construction with exactly one named argument, the member that is set (§5.11.1).
- An optional type `?T(x)`: an optional holding `x` (coerced to `T`), or with `null`, the absent value of `?T`. For a simple enum `T` and an integer `x`, it is instead the variant whose tag is `x`, or `null` if there is none (§5.11). This is how inner levels of nested optionals are written: `??i32` holds `?i32(null)`.
- Any other type with exactly one argument: conversion (§6.5).

Two spreads of one value are not taken apart element by element but have a meaning of their own; each is the only argument of its construction:

- **Fill.** `A(..x)`, where `A` is a fixed-length array type `[N]T`, an enum-indexed array `[E]T`, a vector or math vector (§5.6.2, §5.6.3) or an `#soa` array, and `x` coerces to the element type `T`, gives every element the value `x`: `[256]u8(..0)`, `[Dir]u32(..0)`, `F4(..1.0)`, `[2][9]bool(..[9]bool(..false))`. A tuple or array `x` that is not an element spreads instead, element by element (§11.4): `[2]i32(..(3, 4))`. `x` is evaluated once and copied; `[_]T(..x)` is an error, since there is no length to fill. A fill reads as "spread `x` over every element".
- **Bits.** `B(..u)`, where `B` is a plain `#bits(U)` struct (§5.10.5) and `u` has type `U`, gives the struct whose bits are `u`; every bit pattern of a plain `#bits` struct is valid. It reads as spreading the bits of `u` over the fields. The other direction is the conversion `U(b)` (§6.5).

Argument binding rules are in §11.3.

### 7.12 Conditional expressions

`if` and `match` are expressions (§8.2, §8.6). Used as expressions, each branch yields its value: a block has the value of its sequence (§8.1), and a `=>` branch the value of its expression. All branches must have the same type after coercion (§6.4) to the expected type, if any. Without one, the type is that of the first branch that is not `never` and to which every other branch coerces, so `if c { str.format("{}", n)! } else { "none" }` is a `string` (`[]u8` coerces to `[]const u8`) and `if c { u8(1) } else { u32(2) }` a `u32`. If no branch type qualifies and the branches are arrays of one element type `T` (of different lengths), the type is `[]const T`, each array standing for a slice of it as at any coercion site (a temporary array is held as in §15.1): `if c { [_]i32(1) } else { [_]i32(1, 2) }`. Otherwise it is the type of the first branch that is not `never`, and the other branches must coerce to it. These are the **joins** of types that `in` (§7.7), `or` (§10.4) and `for` over a tuple (§8.4) use as well. An `if` without `else` has type `()`, and its branch must too (§8.2).

### 7.13 Function and handler literals

`fn(params) -> R needs E { body }`, `fn(params) -> R => expr`, and `handler Eff { clauses }` are expressions. The `expr` of an `=>` body extends to the next `;`, `,`, `else` or closing bracket (§7.3). Their restrictions are in §11.6 and §12.5. A function literal may omit `-> R` when its return type is known from context or can be inferred from its body (§11.1).

### 7.14 Discarded values

A value that nothing uses must have type `()` or `never`: the left operand of `;` (§8.1), the branch of an `if` without `else` (§8.2), a deferred expression (§8.8) and the body of a loop. To discard a value deliberately, assign it to `_`: `_ = f()`. Discarding a result (`E!T`) or optional this way is permitted and visible.

### 7.15 Constant expressions

A **constant expression** is an expression whose value is computed at compile time: literals, untyped and typed constants, compile-time parameters, `type` values, calls to functions with empty effect sets whose arguments are constant expressions (§17), operators on constant expressions, constructors whose arguments are constant expressions, and intrinsics marked constant in §20.

---

## 8. Sequences and control flow

### 8.1 Sequences and blocks

```
seq   = expr { ';' expr }
block = '{' [ seq ] [ ';' ] '}'
```

A function body is a **sequence** of expressions joined by `;` (§2.8). Bindings (§4), assignments (§4.7), `defer` (§8.8), `return`, `break` and `continue` (§8.5, §8.7) and `when` (§8.9) are expressions too, so every element of a sequence is one.

- **Evaluation.** `a; b` evaluates `a`, then `b`, and has the value and type of `b`. `a` must have type `()` or `never` (§7.14); if it has type `never`, `b` can never run, which is a compile error (§8.10). `;` is right-associative, so `a; b; c` is `a; (b; c)`.
- **Scope.** Names declared by `a` are in scope in `b`, the rest of the sequence (§4.6). The rest of a sequence ends at the end of the innermost block, parenthesized sequence or list item that holds it.
- **Blocks.** A block `{ s }` evaluates the sequence `s` in a new scope and has its value; `{}` has value `()`. A `;` after the last element changes nothing: `{ a; b; }` is `{ a; b }`, with the value of `b`, and a value that is not wanted is discarded with `_ = b` as anywhere (§7.14). A block takes no postfix operators (`{ … }.x` is an error); parenthesize a sequence that needs one: `(a; b).x`.
- **Parenthesized sequences.** `(s)` evaluates a sequence where an expression is expected, without braces: `print((n := next(); n * n))`. Its declarations are in scope only inside the parentheses, except in the condition of an `if` or `while` (§8.2).
- **Elements that end in a block.** An element that begins with a block-like form ends at the `}` that closes it, and the `;` after it may be left out (§2.8):

```
step :: fn(s: ^State) needs Out {
    s.ticks += 1;
    if s.ticks % 60 is 0 {
        print("minute {}\n", s.ticks / 60)
    }
    for t in s.timers[..] {
        t.left -|= 1
    }
    s.ticks
}
```

`return`, `break`, `continue` and `resume` are expressions of type `never` (§5.17), so they can appear as operands, most usefully after `or`: `n = n *? 10 or return !.TooBig`. An operand after `return` or `break` extends as a body after `=>` does (§7.3): to the next `;`, `,`, `else` or closing bracket.

### 8.2 `if`

```
if_expr = 'if' cond ( block | '=>' expr ) { 'else' 'if' cond ( block | '=>' expr ) }
          [ 'else' ( block | expr | capture ) ]
cond      = cond_part { 'and' cond_part } | '(' seq ';' cond ')'
cond_part = pattern ':=' expr | expr
capture = ident '=>' expr
```

The condition is a `bool` expression, or a **binding condition** `pattern := e`, or several of these joined by `and`, possibly after a sequence (below). A branch is a block, or `=>` and an expression: `max :: fn(a, b: i32) -> i32 => if a > b => a else b`. The expression after `=>` extends as a body after `=>` does (§7.3), to the next `;`, `,`, `else` or closing bracket; so does an `else` branch that is not a block or `if`.

- **Binding conditions.** A binding condition succeeds if `e`'s value matches `pattern` (§9), binding the pattern's names. Like every name a pattern binds, they are immutable copies (§9.2): the `:=` of a binding condition matches a pattern, which is why it does not declare a variable as the plain binding `x := e` does. The pattern must be refutable (§9.4), and the patterns made to be tested are `p?`, matching a present optional, and `p!`, matching a success (§9.3): `if user? := find(id)`, `if .Circle(r) := shape`, `if f! := Fs.open(path, opts)`. An irrefutable pattern is a compile error ("condition always succeeds"): a bare name matches the whole value, so `if user := find(id)` binds the optional itself, and the error suggests `user?`.
- **Chains.** In `c1 and c2 and …`, parts are evaluated left to right and the chain stops at the first failure. Names bound by a part are in scope in the later parts and in the `then` branch, not in `else` branches. Binding conditions may not be combined with `or` or negated with `not`.
- **Condition sequences.** A condition may be a parenthesized sequence `(s1; s2; …; c)` whose last element `c` is the condition proper. The elements before it are evaluated first, unconditionally, and the names they declare are in scope in `c` and in every branch of the `if`, `else` branches included, though not after the `if`: `if (n := parse_count(arg); n > limit) { … } else if n is 0 { … }`. This is the one place where the names declared in parentheses outlive them (§8.1).
- **Error capture.** If the condition is a single binding condition `p! := e` on a result, the final `else` may be `else err => …`, which binds the error value to `err`: `if f! := Fs.open(path, opts) { use(f) } else err => log(err)`.
- **`else`-less `if`.** An `if` without `else` runs its branch or nothing, so its branch must have type `()` or `never`, and the `if` has type `()`. A branch with another type is an error, not a discarded value: `if c => f()` with `f` returning `i32` needs `if c => _ = f()` or an `else`.
- **Braces in the head.** In the condition of an `if` or `while`, the head of a `match` or `with` and the iterated expression of a `for`, a `{` begins the body, so an expression block or case block there must be parenthesized: `if (x or { … }) > 0 { … }`.

`if` is an expression (§7.12).

### 8.3 `while`

```
while_expr = [ label ':' ] 'while' cond ( block | '=>' expr )
```

Evaluates `cond` before each iteration and runs the body while it succeeds. As for `if` (§8.2), the body is a block or `=>` and an expression, which extends as a body after `=>` does (§7.3): `while i < n => i *= 2`. The same holds for the bodies of `for` (§8.4) and `with` (§12.7): `for x in xs => total += x`, `with h => run()`. The condition is as for `if`, including binding conditions and condition sequences, whose elements run again before each test and whose names are in scope in the body: `while line? := reader.next() { … }`, `while (c := s.peek(); c is ' ') { s.skip() }`. `while true { … }` is an infinite loop; if it contains no `break` targeting it, its type is `never`. Otherwise a `while` has type `()`.

### 8.4 `for`

```
for_expr = [ label ':' ] 'for' pattern { ',' pattern } 'in' expr ( block | '=>' expr )   // its value: §13.2
```

`for` runs its body (a block, or `=>` and an expression, §8.3) once for each value **yielded** by the expression. It is defined in terms of effects in §13. The pattern must be irrefutable (§9.4) and introduces fresh names; naming an existing local is a compile error (no shadowing, §4.6). Use `_` to ignore the value.

```
for i in 0..n { … }                  // half-open; 0..=n is inclusive
for x in xs { … }                    // xs: an array place, a slice or a tuple (below)
for i, x in enumerate(xs) { … }      // tuple pattern without parentheses
```

A tuple is iterated like the array of its elements, in order. Its elements must have one type, or a join (§7.12) to which every element coerces, and are converted to it: `for s in (name, "default")` with `name: []u8` iterates `string`s, and `for xs in ([_]i32(1), [_]i32(2, 3))` slices `[]const i32`.

In a `for` head, a comma-separated list of patterns `p1, p2, …` is the tuple pattern `(p1, p2, …)`; it is the one place where a tuple pattern needs no parentheses (§4.5).

### 8.5 `break`, `continue` and labels

```
outer: for row in 0..h {
    for col in 0..w {
        if grid[row][col] is target => break outer
    }
}
```

A **label** `name:` may precede `while`, `for` and `with` (and nothing else). Labels share the namespace of local bindings (§4.6).

- `break` and `continue` without a label target the innermost enclosing `while` or `for`, or — directly inside a handler clause and not inside a loop in that clause — the `with` that installed the handler (§12.7).
- `break L` / `continue L` target the labeled construct, which must lexically enclose the expression.
- `continue` is permitted only for loops (including `for`).
- `break v` / `break L v` supply the value of a `with` expression (§12.7) or a `for` loop (§13.2). `while` loops have no value, so `break` targeting one takes no operand.

When `break` or `continue` leaves scopes, their deferred expressions run (§8.8).

### 8.6 `match`

```
match_expr = 'match' expr '{' [ arm { ',' arm } [ ',' ] ] '}'
arm        = pattern { '=>' pattern } [ 'where' expr ] '=>' seq
```

```
area :: fn(s: Shape) -> f32 => match s {
    .Circle(r) => PI * r * r,
    .Rect(w, h) where w is h => w * w,
    .Rect(w, h) => w * h,
    .Empty => 0,
}

kind :: fn(d: Day) -> string => match d {
    .Sat => .Sun => "weekend",
    _ => "weekday",
}
```

- The scrutinee is evaluated once. Arms are tried in order; the first whose pattern matches and whose guard (if any) is `true` is chosen, and its body is evaluated. There is no fallthrough.
- Arms are separated by `,` (§2.8). An arm's body is a whole sequence, ending at the `,` or `}` after it; an arm whose body begins with a block-like form may leave out its `,`.
- **Alternatives.** `p1 => p2 => body` matches if either pattern does. Every pattern before the last `=>` is an alternative; all alternatives must bind the same names with the same types. A pattern followed by `=>` is read as another alternative, and anything else as the body, so a body that is itself a pattern-shaped value followed by `=>` cannot occur: a body is an expression, and no expression is followed by `=>`.
- **Guards.** `pattern where c => body` chooses the arm only if `c`, a `bool` expression that may use the pattern's names, is `true`. With alternatives, `where` follows the last one and guards them all. `where` in this position is a contextual keyword (§2.4).
- **Exhaustiveness.** It is a compile error if some value of the scrutinee's type matches no arm, ignoring guards (an arm with a guard counts as matching nothing for exhaustiveness). It is also a compile error if an arm can never be chosen because earlier unguarded arms cover it.
- `match` is an expression (§7.12). A case block after `or` or `and` (§10.4) is a `match` on the failure or success without the head, and has the same arms.

### 8.7 `return`

`return e` ends the current function with value `e`, which is coerced to the return type. `return` alone is `return ()`, also where the return type is one `()` coerces to, such as `E!()`. Inside a function literal, `return` returns from the literal. Inside a handler literal's clause, `return` returns from the function that lexically contains the handler literal (§12.7). `return` has type `never`.

### 8.8 `defer` and `errdefer`

```
defer_expr = ( 'defer' | 'errdefer' ) expr
```

`defer e; rest` registers `e` to run when control leaves the sequence `rest` belongs to, by any means except a trap: after its last element, or when a `return`, `break`, `continue`, `try` or escape leaves it. That is the end of the scope a binding at the same place would have (§4.6): in a block, the end of the block; in a parenthesized sequence, the closing parenthesis. Deferred expressions of one sequence run in the reverse order of registration. A `defer` that was never reached is not registered. `e` is an expression of type `()`, typically a call, an assignment or a block; the operand extends as far as an operand of `return` does (§8.1).

`errdefer e` registers `e` to run only when that sequence is left **abnormally**:

- by a `return` of an error value (`return !e`, or `try` propagating an error) from the enclosing function, through this sequence; or
- by the sequence's frame being **unwound**: an `esc` exit (§12.7) or a cancellation (§14.5) that passes through the function containing it, on its way to a `with` in some *caller*.

A sequence left by its end, by `break`/`continue`, by `return` of a non-error value (including `null`), or by a `break` from a handler clause whose installing `with` is in the *same* function, does not run `errdefer` expressions.

A deferred expression:

- runs with the bindings in scope where it was written, using their values at the time it runs;
- may not contain `return`, `try`, `resume`, or a `break`/`continue` that leaves the deferred expression;
- may not perform `esc` or `ctl` operations that are not handled inside the deferred expression itself (that is, it may only *perform* `fn` operations; a `for` loop inside a `defer` is fine because the loop handles its own `Yield`).

`Alloc` is the exception: a deferred expression may allocate. It runs under an `Alloc` handler whose `current` is the current allocator where the `defer` was written and whose `exhausted` traps (§15.2), so running out of memory during cleanup cannot become a second exit.

*Rationale:* cleanup must run to completion and cannot be interrupted, suspended, or turned into a second exit.

### 8.9 `when` in a function body

`when c { … } else { … }` inside a function body is like `if` with a compile-time condition: only the taken branch is type-checked and compiled; untaken branches are parsed only. Each branch is a block with its own scope, and must have type `()`; the `when` has type `()`.

### 8.10 Unreachable code

An element of a sequence that follows an element of type `never` is a compile error ("unreachable code"). This catches code after `return`, `break`, `trap(...)`.

---

## 9. Patterns

### 9.1 Syntax

```
pattern = '_'
        | ident                                   // binding
        | pattern '?'                             // present optional
        | pattern '!'                             // success of a result
        | '!' pattern                             // error of a result
        | literal | '-' literal                   // integer, char, string, bool literal
        | qualified_const                         // a constant reached through a module: m.MAX
        | range_pattern                           // lo..hi, lo..=hi
        | 'null'
        | '.' ident [ '(' pattern_args ')' ]      // enum variant, type from scrutinee
        | type_name '.' ident [ '(' pattern_args ')' ]
        | type_name '(' field_pattern % ',' ')'   // struct
        | '(' pattern_args ')'                    // tuple or struct; one pattern alone is grouping
pattern_args  = pattern % ','  |  field_pattern % ','
field_pattern = ident ':' pattern | ident        // `x` alone means `x: x`
```

The postfix forms bind tighter than the prefix `!`, as in expressions (§7.3): `!e?` is `!(e?)`.

### 9.2 Meaning

A pattern is matched against a value of a known type, the **scrutinee type**.

| Pattern | Matches | Binds |
| --- | --- | --- |
| `_` | anything | nothing |
| `x` | anything | `x` to the value, as it is |
| `p?` | a present optional whose value matches `p` | what `p` binds |
| `p!` | a successful result whose value matches `p` | what `p` binds |
| `!p` | a result holding an error that matches `p` | what `p` binds |
| literal, constant | values `is`-equal to it | nothing |
| `lo..hi`, `lo..=hi` | integers (or chars) in the range | nothing |
| `null` | an absent optional | nothing |
| `.V` | enum value with variant `V` and no payload | nothing |
| `.V(…)` | enum value with variant `V` whose payload matches | what the sub-patterns bind |
| `S(f: p, …)`, `(f: p, …)` | struct value whose listed fields match; unlisted fields are ignored | what the sub-patterns bind |
| `(p1, p2, …)` | tuple whose elements match, or struct whose fields match by name (below) | what the sub-patterns bind |

- Literal patterns are permitted for integer, `bool`, and `string` scrutinees (strings compare by content). Float literal patterns are not permitted.
- Range patterns are permitted for integer scrutinees. Bounds must be constant, `lo <= hi` (for `..`, `lo < hi`).
- **Lists.** A parenthesized list of two or more patterns, or of one with a trailing comma, takes its scrutinee apart. Against a tuple its elements match the tuple's elements by position. Against a struct, named or anonymous, each element names a field, as `f: p` or as the shorthand `f` for `f: f`, and unlisted fields are ignored: with `divmod` returning `struct { q, r: u32 }`, `(q, r)` binds both fields and `(r: rem)` binds `r` as `rem`; a positional element that is not a bare name is an error there. `(p)` with one pattern and no comma is `p`. `S(f: p, …)` is the same as a list of fields, with the struct type written: it checks that the scrutinee is an `S`, which an anonymous list cannot, since it takes its type from the scrutinee.
- **Variant payloads.** `.V(args)` matches a value with variant `V` whose payload matches `(args)`, as a list or grouping by the rule above: `.Circle(r)` binds the `f32` of `Circle(f32)`; `.Rect(w, h)` takes the fields of `Rect(w: f32, h: f32)` by name, and `.Rect(w: a, h: b)` binds them as `a` and `b`; `.Rect(r)` binds the whole payload, `r: struct { w, h: f32 }`; `.Pair(x, 0)` matches the elements of `Pair(i32, i32)` by position. This mirrors construction (§5.11).
- In a struct pattern, the struct's fields must be visible (§3.3).
- A binding pattern binds an immutable name (a copy of the matched part). To change the value, copy it into a variable (`v := x`); assigning to the bound name would change only the copy, which reads as a change to the matched value.
- **Bare names always bind.** A pattern consisting of a bare identifier is always a binding, never a comparison. To prevent the classic mistake of a binding silently capturing everything, a bare identifier pattern that names a visible constant value (a top-level or local `::` binding of a number, string, `bool` or enum — not a function, type, module or effect) is a compile error: compare with a guard (`x where x is PAGE => …`) or, for a constant of another module, with a qualified pattern (`limits.MAX => …`).
- A qualified pattern `a.b` or `a.b(…)` is an enum variant if `a` names an enum type, and a constant if `a` names a module and `b` a constant there.

### 9.3 Optionals and results

A bare binding matches every value, and binds it as it is: against a scrutinee of type `?T` it binds a `?T`, against `E!T` an `E!T`. The **shape patterns** say what to unwrap, with the sigil of the type they unwrap (§5.12, §5.13):

- `p?` against `?T` matches a present value that matches `p` at type `T`: `x?` binds `x: T`, and `null` and `x?` are exhaustive.
- `p!` against `E!T` matches a success that matches `p` at type `T`, and `!p` an error that matches `p` at type `E`: `x!` and `!e` are exhaustive.
- `p?` against anything but an optional, and `p!` or `!p` against anything but a result, is a compile error.

Values of `?T` and `E!T` implicitly wrap (§6.4), and the patterns that test a value do not need the shape written: against `?T` or `E!T`, a literal, constant, range, variant, struct or list pattern is matched against the present or success value, so `5` matches a present 5, `.Circle(r)` against a `?Shape` a present circle. `_`, a bare binding, `null`, `!p` and the shape patterns themselves are not unwrapped; `p?` and `p!` may still be written around a pattern that would unwrap anyway, and mean the same.

Each shape pattern unwraps one level: against `??T`, `x?` binds the present `?T`, `x??` the `T`, and `null?` matches a present `null`; `null`, `null?` and `x??` are exhaustive. Against `E!?T`, `x!` binds the success value `?T`.

The rules apply at every depth of a pattern: in `.Return(x)` against a payload `?i32`, `x` binds the optional and the arm matches every `.Return`; `.Return(null)` and `.Return(x?)` split it. Within `match`, an exhaustive set for `?T` is `null` plus patterns covering `T`; for `E!T`, `!p` patterns covering `E` plus patterns covering `T`.

*Rationale:* a bare name that tested for presence made the same pattern bind a `T` in a condition and a `?T` in a destructuring, and needed a second form, `?x`, for the value as it is. With `x?`, a pattern says what it tests, and the sigil is the one in the type: `?` for optionals, `!` for results.

### 9.4 Irrefutability

A pattern is **irrefutable** for a type if it matches every value of the type. Irrefutable: `_`; a bare binding; a list or struct pattern of irrefutable sub-patterns against a tuple or struct type; a variant pattern of an enum with exactly one variant whose payload pattern is irrefutable. Every shape pattern, `null`, literal, constant and range pattern is refutable, and so is every pattern that is unwrapped against an optional or result (§9.3).

`for` patterns and declaring bindings (§4.5) must be irrefutable. A binding condition (§8.2) or the pattern of a let-else binding (§4.5) must be refutable; an irrefutable one is a compile error ("condition always succeeds", "pattern always matches").

### 9.5 Patterns in `is`

The right side of `is` may be a pattern that binds nothing (§7.6).

---

## 10. Optionals and results

The two types mirror each other; `try`, `or` and `and` work on both, and each has its own sigil.

|  | Optional `?T` | Result `E!T` |
| --- | --- | --- |
| Absent / failed value | `null` | `!e` |
| Present / success value | `x` (wraps implicitly, §6.4) | `x` (wraps implicitly) |
| Trust-me unwrap | `x?` | `x!` |
| Propagate | `try x` | `try x` |
| Fallback | `x or d` | `x or d`, `x or e => d`, `x or { cases }` |
| Chain | `x and y`, `x and v => d`, `x and { cases }` | the same |
| Checked unwrap | `if v? := x` | `if v! := x { } else e => …` |
| Pattern | `null`, `p?` | `!p`, `p!` |

### 10.1 Nesting

Wrapping is one level. For `x: ??i32`, `null` is the outer absent value, and the inner absent value is written `?i32(null)`. A value of type `T` coerces to `??T` by wrapping twice. Similarly, `E!?T` holds an error, a present `T`, or a success that is `null`.

### 10.2 Error values: `!e`

`!e` is a prefix expression that makes a result in the error state from `e`. Its type is `E!T` where `E` is `e`'s type and `T` comes from context. With an enum error type known from context, variant shorthand works: `return !.TooBig`.

`!` is never logical negation, which is the word `not` (§7.8, §C.5); where `!e` is used as a `bool`, implementations should say so.

### 10.3 Unwrap: `x?` and `x!`

`x?` on `?T` gives the present `T`, and `x!` on `E!T` the success `T`. Each is a **checked operation**: if `x` is `null` (or an error), the program traps in Debug and Checked builds, reporting the source location (and, for a result, the error value's type and variant). In Fast builds the result is an unspecified value of type `T` (§18). `x?` on a result and `x!` on an optional are compile errors that name the other form. Each unwraps one level: `x??` on `??T` gives the `T`.

`x?` and `x!` say "this cannot fail here." To handle failure, use `try`, `or`, `and` or a binding condition. The same forms are the patterns that match a present or successful value (§9.3), so `v := x?` traps where `if v? := x` tests.

*Rationale:* the sigil of an unwrap is the sigil of its type, so `?` always concerns absence and `!` always failure (§B.2), in types, patterns and expressions alike. A reader who knows the type of `x` knows which one is right, and one who sees `x?` knows `x` is an optional, even though `x?` propagates in Rust and chains in Swift: Gamma spells propagation `try` and chaining `and`.

### 10.4 Fallback and chaining: `or` and `and`

On optionals and results, `or` and `and` are the operators of §7.8, with "succeeds" meaning present or success. `x or d` gives `x`'s value unwrapped if `x` succeeds, and `d` otherwise; `x and y` gives `y` if `x` succeeds, and `x`'s failure otherwise. The right operand is evaluated only when it is the result.

**`x or d`: fallback.**

- If `x: ?T`, then `d` must have type `T`, `?T`, `E!T`, or `never`, or a type `U` that joins with `T` as the branches of an `if` do (§7.12). The result type is `T` if `d` is `T` or `never`, `?T` if `d` is `?T`, and `E!T` if `d` is `E!T`: this is how an absent value is given an error, as in `try (lookup(k) or !.Missing)`. When `d` is an error value `!e` whose error type comes from context, the context is the enclosing `try`'s function result type `F!U` (so `E` is `F`), or the expected type of the whole `or` expression.
- If `x: E!T`, `d` must have type `T`, `E2!T` (giving a result `E2!T`), `?T` (giving `?T`: the error is discarded, as in `parse(s) or null`), `never`, or a type `U` that joins with `T`. A bare `null` fallback always has this meaning, also when `T` is itself an optional `?S`: then `x or null` is a `??S` whose outer `null` stands for the error, so `x or null` means the same whatever `T` is. To stop at either an error or an absent value, take one level at a time: `got := x or break` then `v := got or break`.
- If `x: bool`, `d` must be a `bool` (§7.8); a `bool` is not a fallback for anything else.
- **Joins.** A fallback of type `U` that coerces to `T` is converted to `T`. Otherwise, when `T` coerces to `U` by a coercion that applies inside `?` and `!` (§6.4: one that only adds `const`), `x` is converted to `?U` (or `E!U`) and the result type is `U`: `str.format("{}", n) or "none"` is a `string`, and so is `x: string = lookup(k) or ""` with `lookup` giving a `?[]u8`.
- **Chains.** `a or b or c` tries each operand in turn and gives the first that succeeds, or the last; it is typed left to right, as `(a or b) or c`, and the grouping does not change its value.
- `d` may be `return …`, `break`, `continue`, `trap(…)`, all of type `never`: `n = n *? 10 or return !.TooBig`.

**`x and y`: chaining.** `x` and `y` fail in the same way: both optionals, both results, or both `bool`. The result fails as `x` did, or else is `y`:

- If `x: ?T`, `y` may be a `?U`, giving a `?U`, or a value of a type `U` that is neither an optional nor a result, which wraps, also giving `?U`. A chain through functions that return optionals is one level deep. When `y` has type `()` or `never`, the result is `()`.
- If `x: E!T`, `y` may be an `F!U` or a plain `U`. The result is `G!U`, where `G` is whichever of `E` and `F` the other is or lifts into (§10.6); if neither does, the operands are an error. A plain `y` gives `E!U`.
- An optional with a result, or either with a `bool`, is a compile error: convert one first (`r or null`, `opt or !.Missing`).

**Captures.** The value a failure or success carries can be bound for the right operand:

- `x or e => d`, with `x` a result, binds the error value to the immutable name `e` in `d`: `parse_u16(s) or e => return !.BadPort(e)`.
- `x and v => d`, with `x` an optional or a result, binds the present or success value to `v` in `d`: `find(id) and u => u.name` is the user's name, or `null`. `cfg.get("server") and s => s.get("port") and p => p.as_int()` looks up both levels and converts only if both are present.
- The body `d` extends as a body after `=>` does (§7.3): to the next `;`, `,`, `else` or closing bracket, across further `and` or `or` of the same kind, which it chains. Mixing `and` and `or` in a body without parentheses is an error, as anywhere (§7.8): `x or e => (a and b)`.

**Case blocks.** `x or { arms }`, with `x` a result, matches the error value against the arms of a `match` (§8.6); `x and { arms }`, with `x` an optional or a result, matches the present or success value. They mean `x or e => match e { arms }` and `x and v => match v { arms }`:

```
port := parse_u16(text) or {
    .Empty => DEFAULT_PORT,
    .BadDigit(i) => return !.BadPort(i),
};
```

A `{` after `or` or `and` begins a case block when its first element is a pattern followed by `=>` or `where`, and an expression block otherwise: `x or { log("using default"); 0 }` falls back to the value of the block.

`try x or d` without parentheses is a compile error (§10.5).

### 10.5 Propagation: `try`

`try x` evaluates `x`. If it is present (success), the result is the unwrapped value. Otherwise the enclosing function returns immediately:

- In a function returning `?U`, `x` must be an optional; the function returns `null`.
- In a function returning `F!U`, `x` must be a result `E!T` whose error type `E` is `F` or **lifts** into `F` (§10.6); the function returns `!lift(e)`.
- In any other function, `try` is a compile error. In particular `try` never converts between optionals and results; write `try (lookup(k) or !.Missing)` to give an absent value an error.

`try` is a prefix operator at level 2: `try a.b()` applies to `a.b()`, and `try x + 1` is `(try x) + 1`. Unparenthesized `try x or d` and `try x and y` are compile errors, because they would mean `(try x) or d`; write `try (x or d)` or `(try x) or d`.

Inside a handler clause or a function literal, `try` returns from the function that `return` would (§8.7). `errdefer` expressions run when `try` propagates an error (§8.8).

### 10.6 Error lifting

A value `e: E` lifts to an enum type `F`:

- **by payload**, if `F` has **exactly one** variant whose payload type is `E`: as that variant, `F.V(e)`;
- **by spread**, if `F` includes `E` (§5.11): variant by variant, so `E.V(p)` becomes `F.V(p)`, the variant of the same name with the same payload.

If both apply, lifting is ambiguous and a compile error. Lifting applies:

- in `try` (§10.5) and `and` (§10.4);
- in `return !e` and at any coercion site where an `E!T` is converted to `F!T` (this is a coercion, §6.4).

Lifting by payload is one level: it does not search payloads of payloads. If two variants carry payload type `E`, lifting is ambiguous and a compile error; handle the error explicitly: `x or e => return !.Which(e)`. An error type that should take the variants of several others without nesting includes them by spread.

Only an enum is a lifting target. An error type that is a struct (`CalcError :: struct { kind: ErrorKind, pos: usize }`) gets no lifting and no variant shorthand: its other fields are context that a lift would have to make up. Name the conversion in a function and call it where the context is known: `store(vars, v) or e => return !calc_error(.Memory(e), pos)` (C.8).

```
LoadError :: enum { Parse(ParseError), Io(IoError), Missing }

load_config :: fn(path: string) -> LoadError!Config needs Alloc + Fs {
    text := try read_file(path);        // IoError lifts to .Io
    port := try parse_u16(text);        // ParseError lifts to .Parse
    …
}

FlatError :: enum { ..ParseError, Io(IoError), Missing }

load_flat :: fn(path: string) -> FlatError!Config needs Alloc + Fs {
    text := try read_file(path);        // IoError lifts to .Io
    port := try parse_u16(text);        // ParseError.BadDigit(i) lifts to FlatError.BadDigit(i)
    …
}
```

### 10.7 Optional-returning arithmetic

`a +? b`, `a -? b`, `a *? b`, `a <<? b` give `?T` and accept `?T` operands, so they chain (§7.4.2). `x.checked(T)` and `a.get(i)` give optionals. These compose with `or` and `try`:

```
n = n *? 10 +? d or return !.TooBig
```

---

## 11. Functions

### 11.1 Declarations and literals

A function is a value written as a **function literal** and usually bound to a name with `::`:

```
add    :: fn(a, b: i32) -> i32 { a + b }
square :: fn(x: f32) -> f32 => x * x
divmod :: fn(n, d: u32) -> struct { q, r: u32 } => (q: n / d, r: n % d)
greet  :: fn(name: string) needs Out => print("hi {}\n", name)
```

```
fn_lit     = 'fn' '(' [ param % ',' ] ')' [ '->' type ] [ needs ] [ where_clause ] fn_body
fn_body    = block | '=>' expr
param      = [ 'const' ] ident { ',' ident } [ ':' [ '..' ] type ] [ '=' expr ]   // 'const' (§16.5); ': ..T' a rest parameter (§11.2)
needs      = 'needs' effect_set | 'needs' 'not'      // 'needs not': foreign functions only (§19.2)
effect_set = effect { '+' effect }
effect     = effect_ref                              // an effect, a named set (§12.3) or an effect-set parameter (§16.6)
```

- `a, b: i32` declares two parameters of one type.
- `-> R` may be omitted when the return type is `()`. The value of the body is returned: the value of the `=>` expression, or the value of the block (§8.1), so `return` is not needed at the end of a block. A block body whose last element is not a value of the return type must have an unreachable end, or the return type must be `()` or `E!()` and the block's value `()` (falling off the end returns `()`, which for `E!()` is a success).
- A top-level function's signature is known before any body is checked, so it is never inferred: without `-> R` its return type is `()`.
- A function literal without `-> R` and without an expected return type (from a parameter type or an annotation, §6.4) takes its return type from its body. With an `=>` body it is the type of the expression. With a block body it is the common type of the block's value and the values of its `return` expressions, joined as the branches of an `if` are (§7.12); a literal-only `return 0` takes the usual fallback (§6.1) unless another value constrains it; a block whose value is `()` and whose `return`s have no value means `()`. This applies to nested functions `name :: fn …` (§11.8) as well, except that one which refers to itself must declare `-> R`, because its own type is not yet known inside its body. A literal with an expected function type or an explicit `-> R` is checked against that type and is not inferred.
- The effect set after `needs` lists every effect the function may perform that it does not handle itself (§12.3), joined with `+`: `needs Alloc + Out`. Without `needs`, the function performs none. `needs not` is the empty set written out; it is allowed only on a foreign function, where leaving the clause out means `needs Sys` (§19.2).
- Parameter types may be omitted only in a literal whose expected type is a known function type (e.g. an argument to a parameter of function type); they are then taken from it. When the expected return type is a type parameter still to be inferred, an `=>` literal without `-> R` has the type of its body expression, which determines that parameter: `people.sort_by_key(fn(p) => (p.last, p.first))` infers the key type.

### 11.2 Parameters

Parameters are immutable bindings. Each parameter is a **distinct object** initialized from its argument: modifying the original through another path during the call is never visible through the parameter, and `&p` (which gives `^const T`) is never equal to the address of the argument's original storage.

*Implementation note:* an implementation may pass a large argument by reference instead of copying when this is unobservable. See Appendix D.

A parameter may have a default `= e`, where `e` is a constant expression (§7.15) of the parameter's type, evaluated once at compile time (§17.2): a default that traps or cannot be evaluated is a compile error at the default, whether or not any call omits the argument, and every call that omits the argument receives the same value. A default cannot refer to other parameters, which are run-time values. If the parameter's type mentions a type parameter, the default is used only when that type parameter is inferred from it (§16.5; supplying the type parameter and omitting the argument is a compile error unless the default has the supplied type), and it is checked and evaluated for each distinct type it is used at, by the first call that omits the argument. A default may also be the intrinsic `@caller_location()`, which is evaluated at each call site and gives that call's location. Parameters with defaults may be followed only by parameters with defaults. A parameter whose default is `@caller_location()` is bound only by name: positional arguments (and unnamed tuple spreads) never bind to it.

A parameter of type `type` is a **type parameter**, and a parameter declared `const name: T` is a **compile-time value parameter**; either makes the function generic (§16.1, §16.5).

**Rest parameters.** The last parameter of a function literal (other than parameters whose default is `@caller_location()`) may be declared `name: ..T`, where `T` is a tuple type or a type parameter. It takes the **rest arguments**, the positional arguments after those of the parameters before it, as one tuple of type `T`; if `T` is a type parameter, it is inferred as the tuple of the rest arguments' types (§16.2). A rest parameter cannot be named in a call and has no default: with no rest arguments it is `()`.

```
show :: fn(A: type, label: string, args: ..A) needs Out {
    print("{}: {}\n", label, args)
}

show("none");               // args is ()
show("two", 5, "x")         // args is (5, "x"): A is (i32, string)
```

Inside the function the parameter is an ordinary tuple, and a spread passes it on whole: `print(template, ..args)`. In a call of a function with a rest parameter, a spread may appear only as the whole of the rest arguments, where it passes a tuple, or an array's elements as one (§11.4), as them. Rest parameters replace C's variadic functions: the arguments are typed and counted at compile time, and nothing is allocated. `print`, `eprint`, `@write` and the formatting functions of the library take their values this way (§21.6).

### 11.3 Calls

A call `f(args)` binds arguments to parameters:

1. **Named** arguments `name: e` bind to the parameter of that name (`_` is not a name, so `_: e` is an error). They may be written anywhere in the argument list.
2. **Positional** arguments bind, in order, the **positional parameters**: every parameter except those a named argument names, inferable compile-time parameters (§16.2), which are never bound positionally, and parameters whose default is `@caller_location()`.
3. **Spread** arguments `..e` (§11.4) expand into positional or named arguments. A positional argument may not follow a spread that supplies names.
4. If the function has a rest parameter (§11.2), the positional arguments left over after the positional parameters before it are its rest arguments.
5. Each parameter must be bound exactly once, or have a default, which is used.

Each argument is coerced to its parameter's type (§6.4). Arguments are evaluated left to right in the order written, then the call is made.

The argument list is a tuple: `f(..t)` where `t: (i32, i32)` passes `t`'s elements.

### 11.4 Spread

`..e` in an argument list, constructor or tuple expression (§5.9):

- If `e` is a tuple, its elements become positional arguments.
- If `e` is an array `[N]T` or a vector `#simd [N]T` (§5.6.2), it spreads as the tuple `(T, …, T)` of its `N` elements, in index order: `(u8, u8, u8)(..[_]u8(10, 20, 30))` is `(10, 20, 30)`. `N` must be known where the spread is written, so an array whose length depends on a compile-time parameter (§16.5) cannot be spread, and neither can an enum-indexed array, whose elements have no positions (§5.6.1).
- If `e` is a struct (whose fields are all visible), its fields become named arguments.
- Several spreads may appear. A later explicit **named** argument overrides a name supplied by a spread: `Window(..w, title: "new")` is `w` with a different title. A name supplied twice by spreads, or twice explicitly, is a compile error.

The prefix `..` in an argument list or tuple expression is always spread; there are no open-ended ranges outside index brackets (§7.9). A tuple type cannot contain a spread.

### 11.5 Results of calls

A function returns one value. Several values are returned as a tuple or an anonymous struct, and destructured by the caller: `(q, r) := divmod(17, 5)` (§4.5). A function whose return type is `never` must not return; every path through its body must end in an expression of type `never`.

### 11.6 Second-class functions

A function literal that refers to a local binding of an enclosing function **captures** it by reference. Such a literal, and every value of a function type `fn(…)` (as opposed to a function pointer `^fn(…)`), is **second-class**:

- It may be bound with `::` to a local, passed as an argument, and called.
- It may not be stored in a mutable variable, a struct, tuple, array, enum, untagged union, optional, or result; returned (also from a function literal); assigned; pointed to with `&`; or captured by a function pointer or a nested named function. It may be captured by another function literal or handler literal (which is then itself second-class).

These restrictions ensure a second-class function never outlives the frame that created it, so captured locals are always valid while it can be called. Accordingly, a second-class function type `fn(…)` may be written only as the type of a parameter or of an immutable local; it may not be part of another type (a field, element, pointee, payload of `?` or `!`) or a type argument (§16.1).

A handler literal's type has no name, so handler literals cannot be passed as arguments; pass a second-class function that installs the handler instead.

**Effects of second-class functions.** A parameter `op: fn(A) -> R needs E` declares that the callee will call `op` in a context that handles `E`. An argument passed for it may perform:

- the effects in `E`, which are handled by the handlers in scope **where the callee calls `op`**; and
- any other effects, which are handled by the handlers in scope **where the argument was written** (the caller's context). These effects are part of the caller's effect requirement, not the callee's.

```
retry :: fn(times: u32, op: fn() -> IoError!()) -> IoError!() {
    for _ in 1..times { if op() is not !_ => return }
    op()                                // last attempt: its error is ours
}

try retry(3, fn() => Net.send(conn, packet))   // Net is handled by retry's caller
```

`retry` performs no effects of its own and needs no effect annotation to accept callbacks that perform any. A callee that wants to *provide* an effect lists it:

```
capture_output :: fn(body: fn() needs Out) -> []u8 needs Alloc {
    text := list(u8);
    defer text.deinit();
    lo := io.ListOut(list: &text);            // io :: import "std/io"
    with &lo { body() }                       // body's Out is handled here
    text.into_slice()
}
```

A named function passed for a second-class parameter behaves the same way as a literal: effects in the parameter's set are handled at the call inside the callee; its other effects are handled where the argument expression was written.

### 11.7 Function pointers

`^fn(A) -> R needs E` is a first-class function pointer (§5.14). A named function, an instantiation of a generic function (§16.7), or a function literal that captures nothing, converts to a function pointer type when its parameter types and return type are identical, its calling convention is the type's (§19.2), and its effect set is a subset of `E` (§12.3). Calling a function pointer performs exactly the effects in its type, handled at the call site, like a call to a named function.

Function pointers may be stored anywhere, compared with `is`, and passed to C when their signature is C-compatible and their effect set is empty or `Sys` (§19.2).

### 11.8 Nested named functions

A `name :: fn(…) { … }` binding inside a function body whose literal captures nothing declares a **nested function**: its body refers only to top-level names, to compile-time constant locals (untyped constants and `::` locals evaluated at compile time), to its own parameters and locals, and to itself by name. It is equivalent to a private top-level function and is first-class. If the literal refers to any other local of the enclosing function, the binding is instead an immutable local holding a second-class function value (§11.6), which cannot refer to itself.

A nested function may be generic (§16.1); it is then always a nested function, and its body refers only to top-level names, to its own parameters and locals, and to itself. A function literal used as a value cannot be generic, since a function value has a single type.

A `struct`, `enum` or `union` type declared in the body (§3.5) is likewise equivalent to a private top-level type; nested functions and function literals after it may use it in their signatures and bodies.

### 11.9 Recursion

Functions may call themselves and each other recursively. Second-class function literals cannot refer to themselves.

### 11.10 Function attributes

`#inline` requests inlining at every call site (a compile error if impossible, e.g. for a recursive function). `#noinline` forbids it. `#cold` marks a function unlikely to be called. `#fast_math` permits float contraction and reassociation inside the function. These never change meaning, except `#fast_math`, whose float results may differ.

---

## 12. Effects and handlers

An **effect** is an interface whose implementation is supplied by the caller's context instead of by an argument. A function lists the effects it performs after `needs`; a `with` block somewhere up the call chain must **handle** each of them by installing a **handler**.

### 12.1 Effect declarations

```
Log :: effect {
    log: fn(level: Level, msg: string),
}
Yield :: effect(T: type) { yield: esc(x: T) }
Abort :: effect { abort: esc() -> never }
Async :: effect {
    suspend: ctl(what: Waitable),
    spawn:   ctl(task: Task),
}
Screen :: effect {
    draw: fn(text: string),
    size: fn() -> ?Size = null,                 // a handler may leave it out
}
```

```
effect_lit = 'effect' [ '(' param % ',' ')' ] '{' [ op_decl { ',' op_decl } [ ',' ] ] '}'
op_decl    = ident ':' ( 'fn' | 'esc' | 'ctl' ) '(' [ param % ',' ] ')' [ '->' type ] [ '=' expr ]
```

An `effect` literal creates a nominal effect type. Its operations are separated by `,`. Its parameters, if any, are types (`effect(T: type)`) or effect sets (`effect(E: effects)`, §16.6); an effect is instantiated by applying it to arguments. Each **operation** has a name, a **kind** (`fn`, `esc` or `ctl`), parameters, and a result type (default `()`).

**Default results.** A `fn` operation may declare a **default result** `= e`, where `e` is a constant expression (§7.15) of the operation's result type, under the rules of parameter defaults (§11.2): it is evaluated once, at compile time, in the declaring module, and a default that traps or cannot be evaluated is a compile error at the default whether or not any handler uses it. A handler may leave out the clause of such an operation (§12.4); performing the operation then gives the default result, as a clause `op(…) => e` would. A default cannot refer to the operation's parameters, which are run-time values. In a generic effect, a default whose type mentions the effect's parameters (`get: fn() -> ?T = null`) is checked for each instance whose handler uses it. An `esc` or `ctl` operation has no default result: what its clause does is the point of declaring it so. Defaults let an effect offer an optional capability that most handlers do not have, such as whether output reaches a terminal (`Out.terminal`, §21.7), without every handler spelling out that it lacks it.

Each operation `op` of an effect `E` is a function in `E`'s namespace, written `E.op`, with the operation's parameters (preceded by `E`'s parameters as inferable type parameters, §16.2), its result type, and the effect set `needs E(…)`. Calling it **performs** the operation. The call always names the effect, so it shows at the call which context it reaches into: `Log.log(.Warn, msg)`, `Clock.now()`, `Out.write(bytes)`; outside the declaring module `M`, `m.E.op` (with `m` the import of `M`). Operations are not top-level names of `M`, so operations of different effects may share a name (`Out.write` and `Err.write`), and none clashes with a function of `M`. The one exception is `yield` (§13.1), which every iterator performs: it is also in the universe scope (§21.1), so iterators write `yield(x)`.

When `E` has parameters, `E.op(…)` infers them from the arguments. When exactly one instantiation of `E` is available at the call — in the enclosing function's effect set or installed by an enclosing `with` — and `E`'s parameters cannot be inferred from the arguments (for example, `yield(1)` with an untyped literal) or are inferred as an instantiation that is not available, that one instantiation is used and the arguments are coerced to its parameter types: in a function performing `Yield(string)`, `yield(buf)` with `buf: []u8` yields a `string`. Through an instantiation or an alias of one, `E(T).op` or `Ev.op` (with `Ev :: E(T)`) performs that instantiation without inference.

An operation whose first parameter has a type `S` declared in `M` (or `^S`, `^const S`) is also called as a method of `S` (§7.10): with `f: File`, `f.read(buf)` is `Fs.read(f, buf)`. Operation names within one effect are distinct.

### 12.2 Operation kinds

The kind is a promise about what a handler's clause may do, so the signature tells the caller the worst case.

| Kind | The clause may | The performer |
| --- | --- | --- |
| `fn` | only return a value | always continues after the perform, with that value |
| `esc` | return a value, or **exit** the `with` (§12.7) | continues, or is unwound and never continues |
| `ctl` | capture the continuation and switch stacks (§14) | is suspended; may continue later, or be cancelled |

An `esc` or `ctl` operation with result type `never` can never return to the performer.

### 12.3 Effect sets

An effect set `E1 + E2 + …` lists effect types, each possibly instantiated (`Yield(i32)`). Two instantiations of a generic effect with different arguments are different effects; `Yield(i32) + Yield(u8)` is a valid set. Order and duplicates are irrelevant. A term may also be a named effect set or an effect-set parameter (§16.6), which stands for its effects: the set is the union of its terms. An effect set is written after `needs` in a signature, and on its own as the argument of an effect-set parameter (§16.6) or the initializer of a named set; the empty set has no written form except `needs not` on a foreign function (§19.2), since leaving out `needs`, or an effect-set argument, already means it.

**Named effect sets.** A top-level binding whose initializer is an effect set of two or more terms names it: `Io :: Fs + Alloc + Err`. (`Log :: Out` is an alias of the effect `Out`, §3.4, which serves the same purpose for one effect.) `Io` in an effect set stands for its effects, so `needs Io + Clock` is `needs Fs + Alloc + Err + Clock`; it may be `pub`, aliased (`Console :: Io`), reached through a module (`needs m.Io`) and given as the argument of an effect-set parameter (`Sched(Io)`, §16.6). A named effect set is a compile-time name for a list of effects, nothing more: it is not a type, not a value, and it cannot mention an effect-set parameter. It exists so that the effects a family of functions performs are written once.

**Performed effects.** The effects an expression *performs* are:

- for a call to a function or function pointer with effect set `S`: `S`;
- for a call to a second-class function value `p` of type `fn(…) needs S`: `S` (the argument's other effects belong to the caller, §11.6);
- for a function literal or handler literal written as an expression: the effects its body performs that are not among the effects it is given by its expected type (the literal's "own" effects, §11.6 and §12.5); these are performed *where the literal is written*;
- for `with h { B }`: the effects `B` performs, minus those handled by `h`, plus the effects the installed handlers' clauses require (§12.6);
- for any other expression: the union over its sub-expressions.

**Checking.** For every function, the effects its body performs must be a subset of its declared effect set. A `test` body and `main` are checked against the ambient set (§3.7). A top-level constant's initializer must perform no effects.

**Subsumption.** Where a function pointer type `^fn(…) needs S` is expected, a function pointer or named function with the same calling convention (§19.2) whose effect set is a subset of `S` is accepted. There is no other subtyping on effect sets, and no effect variables in the types of values: a generic function may abstract over a set with an effect-set parameter, fixed per instantiation (§12.8, §16.6).

### 12.4 Handlers

A **handler** for effect `E` provides one **clause** for each operation of `E`, except that it may leave out the clause of an operation with a default result (§12.1); a handler missing any other clause, or with a clause for a name that is not an operation of `E`, is a compile error. Handlers come from two sources:

- a **handler literal** (§12.5), a second-class value; or
- a value of a type `T` for which a **handler declaration** `handler E for T` exists (§12.6).

### 12.5 Handler literals

```
handler_lit = 'handler' effect_ref '{' [ clause { ',' clause } [ ',' ] ] '}'
clause      = ident '(' [ ident % ',' ] ')' '=>' seq
```

```
save_quietly :: fn(doc: ^const Doc) -> (IoError!(), u32) needs Fs {
    warnings := 0u32;
    quiet :: handler Log {
        log(level, msg) => if level is .Warn => warnings += 1,
    };
    r := with quiet { save(doc) };
    (r, warnings)
}
```

- Clauses are separated by `,`, and a clause's body is a whole sequence, like the body of a match arm (§8.6); a clause whose body begins with a block-like form may leave out its `,`.
- Clause parameters are names only; their types come from the operation. A `ctl` clause has one extra, final parameter: the continuation (§14.2).
- A handler literal may capture locals of the enclosing function by reference, and is **second-class** under exactly the rules of §11.6: it may be bound with `::` to a local, used in `with`, and captured by other second-class literals; it cannot be stored, returned, or outlive its frame. A handler literal cannot be a top-level declaration; a handler that needs no frame is a handler declaration (§12.6).
- Effects performed by a clause body are handled by the handlers in scope **where the literal is written**. They count as effects performed by the enclosing function at that point.
- `break`, `continue` and `return` in clause bodies are described in §12.7.
- The values of a clause's `break`s give the installing `with` its value (§12.7.1), so they are checked against the `with`'s type: for a literal bound with `::`, that of the first `with` that installs it (names and handlers are still those where the literal is written). Every later `with` that installs it must have the same type.

### 12.6 Handler declarations

```
handler_decl = 'handler' [ '(' params ')' ] effect_ref 'for' type [ 'needs' effect_set ] '{' [ decl_clause { ',' decl_clause } [ ',' ] ] '}'
decl_clause  = ident '(' ident { ',' ident } ')' '=>' seq
```

```
FileLogger :: struct { file: fs.File, min: Level }

handler Log for ^FileLogger needs Fs {
    log(self, level, msg) => if level >= self.min => _ = fs.write_all_to(self.file, msg),
}
```

- The first clause parameter (`self`) has type `T`; the rest are the operation's parameters (and for `ctl`, the continuation).
- `needs A` declares the effects the clauses may perform; the effects performed by every clause body must be a subset of `A`, checked as for functions (§12.3). They are handled by the handlers in scope at the `with` that installs the handler, **outside** that `with` (a clause never handles its own performs). They count as effects performed by the `with` expression.
- A handler declaration must appear in the module that declares `E` or the module that declares `T` (or, if `T` is `^S`/`^const S`, the module that declares `S`). For each `E` and `T` there is at most one declaration.
- Clauses of a handler declaration have no enclosing function, so labeled `break`/`continue` and captures are not available. A clause body behaves like a function body of its own: `return v` (and `try`, §10.5) ends the clause with the value `v`, which is the clause's result exactly as if it were the body's last expression. Unlabeled `break` (for `esc` and `ctl` operations) exits the installing `with` (§12.7).
- A value of type `T` used in `with` installs a handler for every effect `E` that has a declaration `handler E for T`.
- **Generic types.** `handler(P1: K1, …) E for T { … }` declares handlers for every instance of a generic type: the parameters (type parameters `T: type` or compile-time values `N: usize`, as for generic types, §16.4) may appear in `E`, `T`, the effect set and the clause bodies, and each must appear in `T`. A value whose type matches `T` installs the declaration instantiated with the matching arguments; the clauses are checked once, like generic functions (§16.1). No type may match two declarations of one effect: a declaration for a specific type that a generic declaration of the same effect also matches is a compile error, and so are two generic declarations whose types could be the same type for some arguments (as `^Pair(T, u8)` and `^Pair(u8, T)` could). Finding a value's handlers is therefore a lookup, never a choice between candidates.

```
Collector :: struct(T: type, N: usize) { items: [N]T, len: usize = 0 }

handler(T: type, N: usize) Yield(T) for ^Collector(T, N) {
    yield(self, x) => if self.len < N { self.items[self.len] = x; self.len += 1 },
}
```

### 12.7 `with`

```
with_expr = [ label ':' ] 'with' with_item { ',' with_item } [ 'on' expr ] ( block | '=>' expr )
with_item = [ effect_set ':' ] expr
```

`with h1, h2, … { B }` evaluates `h1`, `h2`, … left to right, then runs `B` with their handlers installed; `with h => e` is `with h { e }` (§8.3). `with a, b { B }` is equivalent to `with a { with b { B } }`: a later handler is inside the earlier ones, so effects required by `b`'s clauses (§12.6) may be handled by `a`, but not the reverse. List providers first: `with trapping(heap_allocator()), logger_that_allocates() { … }`. Two handlers for the same effect in one `with` is a compile error. `on s` is required if and only if some installed handler handles a `ctl` operation (§14.1).

A handler literal written directly in the `with` head must be parenthesized, since `{` begins the body: `with (handler Log { … }) { … }`.

**Naming what a value installs.** A value `h` whose type has handler declarations (§12.6) installs one handler per declared effect. Written `E1 + E2: h`, a `with` item installs the handlers of exactly the listed effects (an effect set, §12.3, so a named set such as `SystemIo` stands for its effects); each must have a declaration for `h`'s type. The list is **required** when the type has declarations for two or more effects: `with Out + Err: &lines { … }`, `with trapping(heap_allocator()), SystemIo: system_io() { … }`. It may also name fewer than all of them, to install some of a value's handlers and leave the rest to the handlers outside. For a handler literal or a type with one declaration it is optional, and must name that one effect.

*Rationale:* a `with` that installs several effects at once should say so where it is written. Without the list, adding a `handler E for T` declaration would change, unseen, what every `with` over a `T` handles.

The handler values are evaluated once and live until the `with` completes.

**Which handler handles a perform.** Every point in a program has a **handler context**: a mapping from each effect it may perform to one installed handler. At the start of a function body, the context is the caller's context at the call (restricted to the function's effect set). Inside `with h { B }`, the context of `B` is the outer context with `h`'s effects mapped to `h`. A second-class function value carries the context of the point where it was written, except for the effects listed in its parameter type, which are taken from the point where it is called (§11.6). A clause runs in the context described in §12.5 and §12.6 — never in a context where its own handler handles its own performs.

Thus a `yield` written inside a `for` loop body goes to the handler outside the loop, not to the loop itself, and nested loops over the same `Yield(T)` work as expected (§13).

**Value.** `with` is an expression. Its value is the value of `B`, or the operand of a `break` that exits it. If some clause can `break` out with a value, the types must agree as for `if` arms (§7.12).

#### 12.7.1 Clause outcomes

When an operation is performed, its handler's clause runs with the operation's arguments. What happens next depends on the kind of operation and how the clause ends:

| Clause ends by | `fn` | `esc` | `ctl` |
| --- | --- | --- | --- |
| producing a value `v` (falling off the end, or `=> v`) | the perform returns `v` | the perform returns `v` | not allowed: a `ctl` clause has type `never` |
| `continue` (unlabeled, at clause level) | not allowed | same as producing `()`; only for `()`-returning operations | not allowed |
| `break` / `break v` (unlabeled, at clause level) | not allowed | **exit** the installing `with`, with value `v` | exit the `with` (§14.4) |
| `break L` / `continue L` / `return` (handler literals only) | not allowed | **exit** to that target, which must lexically enclose the installing `with` | as `esc` (§14.4) |
| `resume(k, v)` | — | — | §14.3 |

"At clause level" means not inside a loop or labeled `with` that is itself inside the clause body; inside such a construct, `break` and `continue` refer to it as usual.

**The `with`'s value.** A `break v` that exits a `with` (from a clause of a handler literal it installs, or to its label) gives it the value `v`, coerced to the `with`'s type as a `return` value is coerced to a function's result type (§6.4). When nothing else gives the `with` a type, its body's value does, so `break 7` from a clause of a `with` whose body is an `E!i32` call gives `7` wrapped. A `break` in a clause of a handler declaration, which many `with`s may install, must give exactly the type of each `with` that installs it.

**Exit.** An exit **unwinds** every frame between the perform and the target: innermost first, each frame's pending `defer` and `errdefer` expressions run, as if each function had returned (but with `errdefer` running, since its result will never be delivered; §8.8). Then control transfers to the target: after the `with` (for `break`), to the next iteration or after the loop (for `continue L` / `break L`), or out of the enclosing function (for `return`, which runs that function's own defers normally). Frames between the `with` and the target in the same function are left like an ordinary `break`/`return` would leave them.

*Note:* unwinding runs ordinary Gamma code (defers); it is not a stack-unwinding table mechanism. See Appendix D.

### 12.8 Effect polymorphism

Gamma is effect-polymorphic in two ways, and has no effect variables in the types of run-time values. Higher-order functions are effect-polymorphic through second-class function parameters (§11.6): their callbacks' unlisted effects are handled at the callback's definition site, so the higher-order function never mentions them. A function *pointer* type has a fixed effect set, but a generic function, type, effect or handler may abstract over one with an effect-set parameter (`E: effects`, §16.6), which is fixed per instantiation.

Generic effects (`Yield(T)`) and effect sets mentioning type parameters (`needs Yield(T)`) or effect-set parameters (`needs E`) are allowed; the set is fixed per instantiation.

### 12.9 Ambient effects

The following effects are predeclared. `main` and tests may perform any of them; the runtime installs a default handler for each before calling `main`. A freestanding program has no defaults: it handles each effect it performs itself (§3.7.1).

| Effect | Operations (summary; signatures in §21.7) | Default handler | Test handler |
| --- | --- | --- | --- |
| `Alloc` | `current: fn() -> Allocator` | the system heap | leak-checking heap; a leak fails the test |
| `Out`, `Err` | `write: fn(bytes: []const u8)`, `terminal: fn() -> ?TermSize` | stdout, stderr | captured to buffers (not terminals) |
| `In` | `read: fn(buf: []u8) -> IoError!usize`, `terminal: fn() -> ?TermSize` | stdin | empty input (not a terminal) |
| `Clock` | `now: fn() -> Instant`, `wall: fn() -> i64`, `sleep: fn(d: Duration)` | system clock | fake clock; `sleep` advances it |
| `Rand` | `fill: fn(buf: []u8)` | OS-seeded generator | fixed seed |
| `Fs` | file-system operations (§21.7) | real file system | in-memory file system |
| `Net` | socket operations (§21.7) | real sockets | loopback fake |
| `Proc` | child processes (§21.7) | real processes | none: starting one fails with `PermissionDenied` |
| `Env` | `args: fn() -> []const string`, `var: fn(name: string) -> ?string`, `exit: esc(code: u8) -> never` | process arguments and environment | no arguments and no variables; `exit` ends the test, which passes only with code 0 |
| `Sys` | none (§12.10) | — | not replaceable |

**Buffered output.** The default `Out` handler may buffer what it is given, but the bytes are handed to the system before the program waits on anything outside its thread: before reading standard input, a file, a socket or a child's output, connecting or accepting, waiting for a child or a thread, sleeping, waiting on a futex (and so on a lock, condition variable or channel), starting a child, trapping, and exiting. A program that answers requests over its standard streams therefore needs no flush: its answer is out by the time it waits for the next request. The default `Err` handler does not buffer. `Out` has no `flush` operation, since no handler other than the default one would need it.

The in-memory file system of the `Fs` test handler has no symbolic links (`symlink` and `read_link` fail with `Unsupported`); `canonical` gives the absolute path of an existing entry (every path is relative to the root `/`), and `set_mode` and `set_modified` change what `stat` reports as `mode` and `modified` (new files have mode `0o644` and directories `0o755`).

Any of these may also be handled by user handlers; only `Sys` cannot. `Test` (§3.8) is predeclared too but is not ambient: only test and benchmark bodies are given a handler for it.

### 12.10 `Sys`

`Sys` has no operations and cannot be handled. It is the effect of operations that escape Gamma's model: calling foreign functions (unless annotated otherwise, §19.2), accessing `#global` storage, volatile memory access, inline assembly, creating threads, and the low-level primitives from which the ambient effects' default handlers are built. A function whose effect set does not contain `Sys` (and calls no foreign function annotated with a smaller set) cannot observe or modify state outside its arguments, the memory they point to, and its handlers. An exported function may have `Sys` and installs handlers internally (§19.4).

### 12.11 Static guarantees

- A perform is always handled: every performed effect is in the enclosing function's declared set or handled by an enclosing `with`, and every caller in turn handles or declares it. There is no runtime "unhandled effect" condition.
- A function whose effect set contains no `esc` or `ctl` operation, and which calls no second-class function parameter, always returns to its caller (or traps, or loops forever). Its frames are never unwound.
- A function with an empty effect set (and no `Sys`) can be evaluated at compile time (§17).

---

## 13. Iteration

### 13.1 The `Yield` effect

```
Yield :: effect(T: type) { yield: esc(x: T) }
```

`Yield` is predeclared. An **iterator** is any function whose effect set contains `Yield(T)`; it produces values by performing `yield(x)`. Because `yield` is an `esc` operation, the consumer may stop the iterator early, which unwinds it (running its `defer`s).

### 13.2 `for` is a handler

```
[L:] for p in e { B }
```

is defined as follows.

1. **The source.** `e` must be one of:
   - a call `f(a1, …, an)` (including a method call, §7.10) whose callee's effect set contains exactly one instantiation `Yield(T)`;
   - a range `lo..hi` or `lo..=hi` of an integer type, or a value of type `Range(T)` or `RangeIncl(T)` with an integer `T` (§5.16), meaning `range(lo, hi)` or `range_incl(lo, hi)` (§21.4), which yield the integers in ascending order;
   - an array place, a pointer to an array, or a slice, meaning `each(e[..])`, which yields the elements' values in index order;
   - any other expression of array type, such as an array constructor or a call that returns an array (and has no `Yield` effect): the array is evaluated into a hidden variable that lives as long as the loop, which is then iterated as an array place.
   - a tuple expression or value with at least one element, all of one type (after literal inference): `for x in (1, 2, 3)`. It means the same as iterating over the array of its elements, `[_]T(t.0, t.1, …)`, evaluated once before the loop. A tuple whose elements differ in type is a compile error. (Not to be confused with `x in (1, 2, 3)`, the membership test of §7.7.)
   Any other form is a compile error. `T` is the type of the yielded values.

2. **Evaluation.** The callee and arguments `a1 … an` are evaluated first, left to right, **in the context outside the loop**. Then the call is made in a context where `Yield(T)` is handled by the loop's handler and every other effect is handled as outside the loop. Second-class arguments therefore keep their own (outer) context (§11.6).

3. **The handler.** The loop's handler is equivalent to the handler literal

   ```
   handler Yield(T) { yield(x) => { p :: x; B } }
   ```

   installed by a `with` labeled `L`. The pattern `p` must be irrefutable for `T` and binds immutable names.

4. **Control.** Inside `B` at clause level (§12.7.1):
   - reaching the end of `B`, or `continue`, returns from the clause: `yield` returns and the iterator proceeds to its next value;
   - `break` exits the loop: the iterator's frames are unwound, then execution continues after the loop;
   - `return`, labeled `break`/`continue`, and `try` propagate to their targets as described in §12.7.1.
   When the call to `f` returns, the loop ends.

5. **Effects.** Effects performed by `B` (including `yield` of any type) are handled in the context outside the loop, by the clause rule (§12.5). This is why an iterator can be written as a loop over another iterator:

   ```
   evens :: fn(xs: []const i32) needs Yield(i32) {
       for x in xs { if x % 2 is 0 => yield(x) }   // yield goes to evens's caller
   }

   for e in evens(data) {
       if e > 100 => break;
       print("{}\n", e)
   }
   ```

**Value.** A `for` is an expression whose type is the return type `R` of the source call (`()` for ranges and arrays). If the source returns normally, that is the loop's value. `break v` exits with the value `v: R`; plain `break` is allowed only when `R` is `()`. Since a non-`()` value may not be silently discarded (§7.14), an iterator's error cannot be ignored:

```
tokenize :: fn(src: string) -> LexError!() needs Yield(Token)

try for t in tokenize(src) {
    if t is .Eof => break ();        // break with a success value
    push_token(t)
}
```

### 13.3 Standard iterators

The core library (§21.4) provides at least:

| Iterator | Yields |
| --- | --- |
| `range(lo, hi)`, `range_incl(lo, hi)` | integers |
| `each(xs)` | `xs: []const T` → `T` values |
| `each_ptr(xs)` | `xs: []T` → `^T` (to modify elements) |
| `enumerate(xs)` | `(usize, T)`: each index and element |
| `reversed(xs)` | `T` values, last to first |
| `bytes(s)`, `runes(s)` | `u8`, `rune` from a string |

```
for p in each_ptr(scores) { p^ = p^ +| 10 }
for i, x in enumerate(names) { … }
```

Any user function with `Yield(T)` in its effect set is an iterator; `for` knows no other iterator protocol. (The cursors of §13.4 are ordinary methods that `while` uses through binding conditions.)

### 13.4 Lockstep iteration

Internal iteration cannot advance two iterators in lockstep without fibers. Standard containers and slices therefore also provide **cursors**: values with a `next` method returning `?T` or `?^T`, used with `while`:

```
ca := a.cursor();
cb := b.cursor();
while x? := ca.next() {
    y := cb.next() or break;
    combine(x, y)
}
```

A general iterator can be turned into a pull-style generator by running it on a fiber (§14); the standard module `std/fiber/generator` packages this (it is not part of the core library).

**Why three forms.** Continuations are one-shot and live on stacks the program provides, and nothing allocates implicitly (§14, §15.3), so an iterator cannot be paused between values for free. Each form keeps the iteration state where it is cheapest for its job: an iterator (`Yield`) keeps it on the ordinary stack and runs to completion under its consumer; a cursor keeps it in a small value the program holds, which works where the state is known (containers, slices); a generator keeps it on a fiber stack the program provides, which works for any iterator.

### 13.5 Iterators as arguments

A call of an iterator is not a value (§13.2), but an iterator can be passed to a function that runs it. An **iterator parameter** is a parameter of a second-class function type with no parameters whose effect set contains `Yield(T)`: `it: fn() needs Yield(T)` (§11.6). For such a parameter, an argument written as a call (`f(a1, …, an)`, a method call included) passes the iterator instead of running it. The callee `f` and the arguments `a1 … an` (and a method call's receiver) are evaluated once, left to right, before the call that receives the iterator and in the context outside it, as for the source of a `for` (§13.2). An operand that is a place (§7.2), such as a receiver the method takes by pointer or an array passed for a slice, is evaluated to that place: its indexes and dereferences are evaluated once, and the iterator uses the same storage each time. The function receives the function literal `fn() => f(v1, …, vn)` over those values and calls it to run the iterator, as many times as it chooses; only the call of `f` is repeated. `T` and the other type parameters in the parameter's type are inferred from the effects the call performs, as for any function literal argument (§16.2).

```
words := collect(str.fields(line));      // a List(string)
third := nth(str.split(csv, ","), 2);        // ?string
n := count(runes(text));
names.collect(m.keys())                      // List.collect appends
```

`collect`, `count` and `nth` (§21.4) take iterator parameters; a function of the program can too. Lockstep iteration over two slices is `zip` (§21.4); over two iterators it needs cursors or fibers (§13.4).

### 13.6 Performance

*Implementation note (non-normative):* when the iterator's body is visible to the compiler, `for` compiles to the same loop as hand-written index code, because the handler is known statically and the `yield` clause is inlined. The standard iterators are `#inline`. See Appendix D.

---

## 14. Fibers and continuations

`ctl` operations suspend the code that performs them. This is how Gamma expresses coroutines, async I/O and schedulers. Suspended code needs a stack of its own, so `ctl` handlers are installed together with a stack, and suspension is a stack switch. Nothing is allocated implicitly.

*Note:* this chapter defines the mechanism. Programs that want concurrent tasks on one thread usually take them from the standard library: `std/fiber` is a round-robin scheduler built on it (`scheduler()`, `with &s on stack { spawn(f, &arg, task_stack) … Sched.join() }`, `Sched.yield_now()`, sleeping), and `std/fiber/channel` a bounded channel between its tasks. §14.7 sketches such a scheduler.

### 14.1 `with … on`

```
with h on stack { B }
```

If any handler installed by a `with` handles a `ctl` operation, the `with` must have an `on` clause, and vice versa. `stack` is an expression of type `[]u8`.

- `B` runs on a new **fiber** whose stack is the memory of `stack`. The code that executes the `with` expression — on whatever stack it was already running — is the `with`'s **driver**.
- `fn` and `esc` clauses of the installed handlers run where performed, like any other handler.
- `ctl` clauses run **on the driver's stack**, as if called from the `with` expression. Their effects are handled as stated in §12.5 and §12.6.
- The stack memory must stay valid, and must not be used for anything else, until the `with` completes. Stacks never grow or move; pointers into a suspended fiber's stack remain valid while the fiber exists.
- Running out of fiber stack is a **checked** condition (§18): it traps in Debug and Checked builds. `stack` must be at least `@min_stack` bytes (checked).
- An implementation may run the fiber on memory of its own, of at least the size of `stack`, rather than on `stack` itself; Safe builds do (§18.7). The rules above hold either way.

### 14.2 Continuations

When code running on a fiber performs a `ctl` operation `op(args)` with result type `R`, the fiber is **suspended** at the perform, and the clause runs on the driver with the arguments and a **continuation** `k: cont(R)` as its final parameter. A continuation represents the suspended fiber — including any fibers of nested `with … on` blocks that are part of it — and can be **consumed** exactly once, by `resume` or `k.cancel()`.

`cont(R)` is a first-class type: a continuation can be stored in variables, structs and queues, copied, and passed around. The rules that keep this safe:

1. **One-shot.** Each suspension produces a continuation that must be consumed exactly once. Consuming one twice (through any copy) is a checked error: Debug and Checked builds trap; it is undefined behavior in Fast builds.
2. **Bounded by its `with`.** Every continuation produced under a `with` must be consumed before that `with` completes (§14.4).
3. **Same `with`.** A continuation may be consumed only by code running in a `ctl` clause of a handler installed by the same `with` that produced it.
4. **Same thread.** A continuation may be consumed only on the thread that created it (checked).

If a clause uses `k` only as the operand of `resume` or the receiver of `cancel()` — never storing, copying or passing it — the compiler verifies statically that no path consumes it twice, and that every path ending in `resume` or in a `break` to the installing `with` has consumed it (paths that exit past the `with` cancel it, §14.4); rules 1–3 then need no run-time check for it.

### 14.3 `resume`

```
resume(k, v)
```

`resume` may appear only in the body of a `ctl` clause. `k` is an expression of type `cont(R)` and `v` must have type `R`; `resume(k)` resumes with `()` when `R` is `()`. `resume` is a keyword, and its parenthesized operands are not a call, since it never returns.

`resume(k, v)` has type `never`. It ends the clause: the clause's pending `defer` expressions run, the clause's frame is discarded, and the driver switches to `k`'s fiber, where the suspended perform returns `v`. When that fiber (or any fiber of the same `with`) next performs a `ctl` operation of the `with`'s handlers, a fresh clause invocation runs on the driver.

Because `resume` is a transfer, not a call, a scheduler can switch between any number of fibers without the driver's stack growing.

A `ctl` clause has type `never`: every path through it must end in `resume`, an exit (`break`, labeled `break`/`continue`, `return`), a call to a `never`-returning function such as `trap`, or an infinite loop.

### 14.4 Completing a `with … on`

A `with … on` completes in one of two ways:

- **`B` finishes** on its fiber with value `w`. Control returns to the driver and the `with`'s value is `w`.
- **A `ctl` clause exits** with `break`/`break v` to the installing `with`. The `with` completes with that value.

A third way is an **exit that crosses the `with … on`**: an exit whose target lies outside the `with`, taken by code on one of its fibers or by one of its clauses — a labeled `break`/`continue` or `return` in a clause of a handler literal, an `esc` operation (performed on a fiber or in a clause) whose handler is installed outside the `with`, or the cancelling of a continuation that a fiber of an enclosing `with … on` is suspended in. When it starts on a fiber, the unwinding (§12.7.1) proceeds through that fiber's frames to its base. Then every unconsumed continuation produced under the `with` is cancelled (§14.5), most recently created first, and the exit continues on the driver. Exits therefore never leave suspended fibers behind.

In the first two cases, every continuation produced under this `with` must already have been consumed; otherwise the program has violated rule 2 of §14.2. This is a checked error: it traps in Debug and Checked builds ("with completed while N fibers are suspended") and is undefined behavior in Fast builds. (To shut down, cancel the suspended fibers first.)

### 14.5 `k.cancel()`

```
k.cancel()
```

`k.cancel()`, on a continuation `k`, is permitted only in a `ctl` clause, and has type `()`. It **cancels** the suspended fiber: control switches to it, and its frames are unwound from the perform outward to the base of the fiber, running their `defer` and `errdefer` expressions (§8.8) — exactly like an `esc` exit. Then control returns to the clause, which continues after the call.

*Rationale:* cancelling returns to the clause, as a call does, so it is a method; `resume` ends the clause and stays a keyword, like `return`.

Deferred expressions cannot perform `ctl` operations (§8.8), so cancellation cannot suspend. If `k` represents the fiber running `B`, discarding it unwinds `B`'s frames, including the parts of `B` that are lexically in the function containing the `with`.

### 14.6 Creating fibers

```
@fiber(f, arg, stack) -> cont(())
```

`@fiber` may be used only inside the body of a `ctl` clause. `f` is a function pointer `^fn(a: A) -> never needs S`, `arg: A`, and `stack: []u8`. `A` must be a first-class type (§16.1): a second-class value cannot be smuggled into a fiber that may outlive its frame. It creates a new fiber belonging to the clause's `with`, whose initial state is "about to call `f(arg)` on `stack`", and returns its continuation; resuming it (with `()`) starts the call.

- The new fiber runs in the handler context of the `with`'s body: the handlers installed by the `with`, plus the context outside it. The effects in `S` other than the clause's own effect are part of the effects the handler requires, since the clause cannot know which other handlers its `with` installs: for a handler literal, they must be available where it is written; for a handler declaration, `S` is determined by the operation's parameter type and the effects other than the declaration's own must be listed in its `needs A`. (A fiber that needs several `ctl` operations of its scheduler gets them from one effect, as `Async` in §14.7 does.)
- `f` returns `never`: a fiber ends by performing a `ctl` operation whose clause cancels it (a library `spawn` wraps the user's function to do this).
- The stack rules of §14.1 apply to `stack`.

### 14.7 Example: a scheduler

*Example (non-normative).* `Queue`, `Poller` and `spawn_task` are library code not shown.

```
Async :: effect {
    wait:  ctl(fd: Fd, events: Events),
    spawn: ctl(entry: ^fn(arg: rawptr) -> never needs Async, arg: rawptr, stack: []u8),
    exit:  ctl() -> never,
    join:  ctl(),                     // wait until every spawned task has exited
}

Scheduler :: struct {
    ready:   Queue(cont(())),
    waiting: Poller(cont(())),        // fds → continuations
    joiner:  ?cont(()),
    live:    usize,
}

handler Async for ^Scheduler needs Sys {
    wait(self, fd, events, k) =>
        self.waiting.add(fd, events, k);
        resume(self.next()),
    spawn(self, entry, arg, stack, k) =>
        self.ready.push(@fiber(entry, arg, stack));
        self.live += 1;
        resume(k),
    exit(self, k) =>
        k.cancel();
        self.live -= 1;
        if self.live is 0 and j? := self.joiner { self.joiner = null; resume(j) }
        resume(self.next()),
    join(self, k) =>
        if self.live is 0 => resume(k);
        self.joiner = k;
        resume(self.next()),
}

// next(): pop a ready continuation, or block in the poller (a Sys call) until one is ready.
```

```
sched := Scheduler(…);
with &sched on main_stack[..] {
    spawn_task(serve, &conn_a, stack_a);      // library wrapper around `spawn`
    spawn_task(serve, &conn_b, stack_b);
    Async.join()
}   // completes only after both tasks exit; every continuation has been consumed
```

### 14.8 Stack size analysis

`@stack_size(f)` is a compile-time `usize` constant: an upper bound on the stack bytes needed by a call to the named function `f`, including everything it calls and the space the implementation reserves on a fiber stack for its run-time support. It is at least `@min_stack`, so a stack of `@stack_size(f)` bytes is big enough for a fiber that calls `f` (a `with … on` whose body just calls `f`, or a fiber made by `@fiber(f, …)`). It is intended for sizing fiber stacks in embedded code.

The bound follows the calls that `f` can make, using what is statically known at each call:

- A call of a named function, or through a function value whose target is statically known, counts that function. A function value is statically known when it is a function name or literal, or a parameter or immutable local bound to one along the calls being followed — so `s.sort_by(fn(a, b) => …)` counts the literal where the sort calls `less`.
- A perform of a `fn` or `esc` operation counts as a call to the clause when the handler is statically known: installed by a `with` that the calls being followed pass through, with a handler literal or a value whose type has `handler … for` declarations (§12.6). The clause's own performs then use the handlers outside that `with` (§12.5).
- A perform of a `ctl` operation suspends the fiber; its clause runs on another stack (§14.1).
- A `with … on` counts its `ctl` clauses, which run on the current stack (§14.1), but not its body, which runs on the fiber's stack.

Recursion, calls through function values whose targets are not statically known, performs of operations whose handlers are not statically known (including the ambient effects of §12.9, which `f` cannot see), and foreign calls are compile errors in `@stack_size`. The bound is conservative: each frame is costed generously from the sizes of its locals and temporaries, and the implementation checks fiber stacks at run time in Debug and Checked builds (§14.1).

### 14.9 Threads

Fibers do not migrate between threads. Each thread (§19.6) has its own handlers; a `with` and all its fibers belong to the thread that executed it.

---

## 15. Memory and allocation

### 15.1 Objects and lifetimes

Storage comes from four places:

| Storage | Created by | Lives until |
| --- | --- | --- |
| static | string literals, top-level constants, `#global` | program exit |
| automatic | locals, parameters, temporaries | the end of the local's scope (§4.6), or of the function for a parameter (temporaries: the end of the full expression or call that created them, except as below) |
| fiber stack | locals of code running on a fiber | as automatic, on the fiber's stack (§14.1) |
| allocated | an allocator (§15.2) | freed through the same allocator |

**Temporary arrays used as slices.** A temporary array that is sliced (§7.9), or that stands for a `[]const T` at a coercion site (§6.4), is held in an unnamed immutable local declared just before the sequence element it is part of (§8.1), and lives as long as a local declared there would: to the end of the rest of that sequence. Where that element is the last one, which gives a block its value (§7.12), the element containing that block is used instead, and so on outward, so `xs: []const i64 = if c => [_]i64(1) else [_]i64(2, 3)` holds either array as long as `xs` is in scope. The rules below apply to it as to a named local: returning a slice of it, or storing one where it outlives its scope, is an error. A constant's initializer (§17.2) is in no block; there a temporary lives as long as the evaluation, so a constant cannot keep a slice of one, and the array is made a constant of its own (`ARR :: [_]i64(1, 2)`, then `ARR[..]`).

Using a pointer to an object after its lifetime ends is an error: the pointer is dead (§15.6). Gamma does not track lifetimes in general; it rejects only the uses that are certain, which §15.6 defines, and these direct cases. With `x` a local or parameter of the function, and *an address of `x`* meaning `&x` (or `&` of a field or element of `x`), `x[..]` or a slice of an array `x`, those are:

- returning an address of `x`, by itself or held in another value (a tuple, struct, array, variant or error);
- storing an address of `x`, by itself or held in another value, by assignment to a place that outlives `x`: one rooted at a local declared in an enclosing scope, at a local of an enclosing function (from a function literal or nested function, §11.6), or at a `#global`;
- returning a second-class value (always rejected, §11.6).

Every local lives until the end of its scope (§4.6), so these rules matter most for the bindings of a loop and of patterns: a loop variable or pattern binding is a copy of the element or payload, and its storage is gone after its scope, or reused by the next iteration. A pointer into the original is written `&xs[i]`. Storing an address through a pointer or a slice, or passing it to a function that may keep it, is not rejected, since the target may live no longer than `x`; `gamma lint` reports the likely cases (`dangling-address`).

*Note:* Debug builds poison freed allocations and dead stack frames, which detects some other dangling uses at run time (§18.3); Safe builds detect all of them (§18.7).

### 15.2 Allocators

```
Allocator :: struct {
    pub data: rawptr,
    pub vt:   ^const AllocVtable,
}
AllocVtable :: struct {
    pub alloc:  ^fn(data: rawptr, size, align: usize) -> ?[^]u8,
    pub resize: ^fn(data: rawptr, p: [^]u8, old, new, align: usize) -> bool,
    pub free:   ^fn(data: rawptr, p: [^]u8, size, align: usize),
    pub remap:  ?^fn(data: rawptr, p: [^]u8, old, new, align: usize) -> ?[^]u8 = null,
}
Alloc :: effect {
    current:   fn() -> Allocator,
    exhausted: esc(size: usize, align: usize) -> never,
}
```

`resize` changes the size of a block where it lies and says whether it could. `remap` is optional: it moves a block to one of size `new` with the same first `min(old, new)` bytes, when it can do that more cheaply than a new block and a copy (the heap allocator asks the C library's `realloc`, which can move the pages of a large block without copying them), and gives `null` otherwise, leaving the block as it was. An allocator without a cheaper way leaves it `null`.

An **`Allocator`** is a first-class handle. The **`Alloc`** effect supplies the *current* allocator, and decides what running out of memory means. Allocators serve different memory: **the effect for scoped memory, a value for owned memory.** Memory that dies inside the `with` that supplied the allocator comes from `Alloc.current()`; a structure that outlives it captures an `Allocator` and grows and frees through it.

- The core functions `new`, `make` and `free` (§21.2) perform `Alloc` and use `Alloc.current()`. They are for memory that dies inside the `with` that provided the allocator.
- **Long-lived structures capture their allocator at construction** and use that stored handle for every later operation. A `List` created under the heap allocator keeps growing on the heap even when used inside an arena's `with`.

```
names := list(string);                // captures the current allocator (the heap)
defer names.deinit();
with arena.allocator() {
    tmp := make(u8, 256);             // from the arena
    names.push("ada")                 // grows on the heap: the list kept its allocator
}
```

**Running out.** When an allocator cannot provide a block, the function that asked performs **`Alloc.exhausted(size, align)`**, whichever allocator it used: the current one, or one a structure stored. A request whose size overflows `usize` counts as `size` `@max_value(usize)`. So allocating functions return plain values (`make(u8, n)` is a `[]u8`, `names.push(x)` is `()`), and every function that may allocate performs `Alloc`, including `push` on a list that keeps its own allocator. The handler decides what happens, once, for everything under its `with`:

- **`Allocator` is itself a handler for `Alloc`**: the core library declares `handler Alloc for Allocator needs Alloc { current(self) => self, exhausted(self, size, align) => Alloc.exhausted(size, align) }` (legal because both are declared in the same core module, §12.6). `with arena.allocator() { … }` makes an arena current and leaves running out to the `Alloc` handler outside.
- **`trapping(a)`** is `a`, trapping when it runs out (`Trapping`, §21.2). Code with no `Alloc` handler outside it installs one of these: an exported function (§19.4), a thread's entry, a function that performs no effects but grows a structure it owns. The default handler of `main` is the heap, trapping (§21.2); a test that runs out of memory fails (§3.8); a deferred expression runs under a trapping handler (§8.8).
- **A handler literal recovers**: its `exhausted` clause `break`s out of its `with` (or returns from the function). The exit unwinds every frame in between and runs their `defer` and `errdefer` expressions (§12.7.1), so a structure that was half built is released as if an error had been returned. `out_of_memory(f)` (§21.2) runs `f` under such a handler and reports whether it ran out.

```
// A request handler that runs out answers 500; the server goes on.
served := with (handler Alloc {
    current() => Alloc.current(),
    exhausted(size, align) => break false,
}) {
    handle(req, &res);
    true
};
```

An allocator's `resize` and `free` receive the size and alignment that the block was allocated (or last resized) with; the core functions and library containers guarantee this. Freeing memory through an allocator other than the one that allocated it is undefined behavior. Debug builds tag every allocation with its allocator and trap on a mismatch, reporting both call sites.

A function without `Alloc` in its effect set does not allocate, unless it installs a handler for `Alloc` itself.

*Rationale:* running out of memory is an `esc` operation rather than an error result because almost no caller of an individual allocation can do anything about it but pass it up. As a result type it put a `try` on every `push`, a `Memory` variant in error unions that had nothing to do with memory, and a choice on every call site that was the same at nearly all of them. As an effect operation the choice is made once, by the `with` that knows what to do, and recovery stays precise: the frames in between unwind through their `defer`s and `errdefer`s. An `Allocator` forwards `exhausted` rather than trapping so that a library that switches allocators (`with arena.allocator()` inside `json.parse`) cannot override its caller's choice.

### 15.3 No hidden allocation

No language construct allocates heap memory. Closures capture by reference (no environment allocation); continuations live on caller-provided stacks; `for` allocates nothing; string literals are static. Only calls to functions that perform `Alloc` or receive an `Allocator` allocate.

### 15.4 Copying

Assignment, argument passing and return copy values bitwise, like C. Copying a struct that contains a pointer copies the pointer; Gamma has no move semantics, destructors or copy constructors. Freeing memory reachable from two copies twice is undefined behavior (detected in Debug builds).

*Rationale:* ownership tracking would make Gamma a different language. The explicit `deinit`/`free` + `defer` style, combined with allocators that capture themselves and Debug-build tagging, covers C's common failure modes without one.

### 15.5 Alignment

Every object is aligned to at least its type's alignment. Allocators must return memory aligned to the requested alignment (any power of two up to the page size). `make_aligned(T, n, align)` requests a larger alignment; its storage is released with `free_aligned(s, align)`.


### 15.6 Dead values

When an object's lifetime ends (§15.1), every pointer, many-pointer and slice into it is **dead**, wherever it is held. A dead value may be overwritten, and its length and address (`s.len`, `p.addr()`, `s.ptr.addr()`), which are integers, may be read. Any other use is an error: dereferencing, indexing or slicing it, passing, returning, storing or copying it, comparing it with `is`, or freeing it again. Where the rules below show that a use is of a value that is dead on every path reaching it, the use is a compile error. Any other use of a dead value that accesses memory has undefined behavior (§18.4, case 1), and traps in a Safe build (§18.7).

The rules follow one function body at a time, through the values held in its own locals, from its expressions, the signatures of the core functions named below and the contracts of the functions it calls (§15.7). What they do not see is taken to be alive: memory reached through pointers, other functions' bodies, and the paths of `try` failures and `esc` exits. So the code they reject is wrong on every path that reaches it, and it always has an accepted form: use the value before it dies, or not at all.

**Tracked locals.** A local or parameter is *tracked* if its type is a pointer of any kind, a slice or `rawptr`, or an optional of one, its address is never taken (`&x`, as for a receiver `x.f()` whose parameter is a pointer), and no function or handler literal assigns it.

**Anchors.** At each point of the body, a tracked local has a set of *anchors*: what its value is certainly derived from. An anchor is the storage of a local of the function, or one value, produced by one evaluation of an expression.

- An address of a local `x` (`&x`, `&` of a field or array element of `x`, a slice of an array `x`, including a temporary array, §15.1) has the anchor *the storage of `x`*.
- A pointer, slice or address derived from a value `q` has the anchors of `q`: `&q^`, `&q.f` and `&q[i]` through a pointer or slice `q`, `q[a..b]`, `q + n`, `q - n`, `q.cast(P)`, `q.get_ptr(i)`, `q.ptr`, `q?`, `q!`, `try q`, a value bound from `q` by a pattern's name, including inside `p?` and `p!`, and an implicit coercion of `q` (§6.4).
- A tracked local's value has the local's anchors. A tuple, struct, array, variant or error value has the anchors of all its parts.
- An `if`, `match`, `or` or `and` value has the anchors that every one of its branches or operands that can give it has.
- Any other pointer value is a new value, its own anchor: a call's result, a value loaded from memory, an untracked local's or a `#global`'s value, a parameter's value on entry.

Initializing or assigning a tracked local gives it the anchors of the value; a value with none is its own anchor, so that freeing it is seen through its copies.

**Kills.** A kill makes dead every tracked local that holds one of its anchors:

- The end of the scope of a local `x` (§4.6) kills the storage of `x`, after the deferred expressions of the scope have run: the end of the rest of the sequence that declares it, of a `match` arm, and of the branches of an `if` or one iteration of a loop for the bindings of its condition.
- A call of `free`, `free_aligned` or `destroy` (§21.2) kills the anchors of its first argument, except memory owned at an empty field path (§15.7), such as the anchor a block allocated in a `with` has from its arena: that stands for every block the place owns, and freeing one block leaves the others alive. Freeing a value anchored at the storage of a local is a compile error, since no allocator provided it.
- A call of a function declared `#invalidates` kills memory owned by its arguments (§15.7).
- An exit (`return`, `break`, `continue`, the end of a sequence) runs the deferred expressions of the scopes it leaves, innermost first, and ends their locals. An `errdefer` runs on a `return` of a value written `!e`. On a `return` from a function returning `E!T` with any other value, the tracked locals that an `errdefer` it leaves assigns lose their anchors.

**Joins.** Where paths meet (after an `if`, a `match`, an `and` or an `or`, at the start of each iteration of a loop, and after a loop or a labelled `with`), a tracked local keeps the anchors it has on every path, and is dead only if it is dead on every path. A loop is followed until its first iteration's state stops changing.

**Delivered values.** A value given by a block (§7.12), by a `break` or by a `return` must not be dead when it arrives: it is a compile error if a kill made on the way out, by the deferred expressions and the ends of the scopes it leaves, hits an anchor that the value has on that branch. Each branch of an `if` or `match` that gives the value is judged by itself.

```
shouted :: fn(name: string) -> string needs Alloc {
    buf := dupe(name);
    defer free(buf);
    buf[0] = '*';
    buf[1..]                  // error: returned, but the deferred `free` frees `buf` first
}

reuse :: fn() needs Alloc + Out {
    buf := make(u8, 16);
    free(buf);
    print("{}\n", buf.len);  // allowed: the length of a dead slice
    buf[0] = 1                // error: `buf` is used after it was freed
}
```

*Rationale:* C makes a pointer to an ended object indeterminate, which is why using one is undefined rather than checked; Gamma keeps the rule and rejects the uses that are certain. The analysis is defined here, and not left to implementations, so that every implementation rejects the same programs (§23.2). It follows no other function's body, so it sees across a call only what the callee's contract says (§15.7); Safe builds catch everything else at run time (§18.7), and `gamma lint` reports likely cases (`dangling-address`, `stale-element-pointer`).

### 15.7 Contracts

Two attributes (§20.2) on a function state what a call does to the memory its arguments reach. They are part of the function's signature: the rules of §15.6 apply them at each direct call of the function by name (including a method call), and never look at its body.

- **`#tied(p)`**: the result points into memory reached through the argument for `p`. A function has at most one `#tied` parameter, and its result type must be able to hold a pointer.
- **`#invalidates(p, …)`**: a call may free or move the memory that the argument for each named parameter owns: the memory reached through the pointers stored in what the argument points to (or, for a struct passed by value, in the struct). What the argument itself points to stays valid.

Each argument of either attribute names a parameter of the function, neither generic nor a rest parameter, or a **field path** below it, `p.f.g`: the fields of the struct `p` points to (or of `p`, a struct passed by value), and of the struct fields after it. What it names must have a type that holds a pointer (a pointer, slice or `rawptr`, or an optional, array, tuple, struct or union holding one). A path narrows the contract to that field: `#tied(r.cur)` ties the result to the memory owned at field `cur` of the argument's place, and `#invalidates(r.cur)` kills only what is owned below it, so a reader that reuses one buffer for each record and keeps another for its header says which results the next call ends:

```
#tied(r.fields)
#invalidates(r.buf, r.ends, r.fields)
pub next :: fn(r: ^Reader) -> Error!?[]const string needs Alloc     // std/csv
```
 Neither attribute is checked against the function's body: like a type, it is a promise to callers. Calls through a `^fn` value or a function value carry no contract.

```
#tied(m)
pub get_ptr :: fn(K, V: type, m: ^HashMap(K, V), k: K) -> ?^V

#invalidates(l)
pub push :: fn(T: type, l: ^List(T), x: T) needs Alloc
```

**Whole values.** Some anchors of a value (§15.6) are *whole*: the value points at the whole object the anchor stands for, not into the middle of it. `&x` of a local is whole at the storage of `x`; a new value is whole at itself; a value derived without moving or narrowing (a tracked local's value, a copy, `q.cast(P)`, `q!`, `try q`, a pattern's binding, a coercion) keeps the whole anchors of `q`. `&q.f`, `&q[i]`, slices, `q + n`, `q - n`, `q.get_ptr(i)`, the result of a `#tied` call and the parts of a tuple, struct, array or variant have none. At a join, an anchor stays whole only if it is whole on every path.

**Owned memory.** A place (§7.2) has a *root* and a *field path* when it is a local `x` (root the storage of `x`, empty path), a field `e.f` of a place with a root (the path of `e` followed by `f`), or `q^` for a value `q` with exactly one whole anchor (root that anchor, empty path). Other places, such as `e[i]`, have none. A place with root `r` and path `P` *owns* the memory reached through the pointers stored in it, an anchor of its own: *the memory owned at `P` of `r`*. Memory owned at `P` is *below* a place with path `Q` of the same root when `Q` is a prefix of `P`.

- A pointer read from a field of a place with a root (`l.items`, `q.data`) has, besides being a new value, the anchor of the memory owned at that field.
- The *place of an argument* is `e` for an argument `&e`; `q^` for a pointer value `q`; and the argument itself for a struct value that is a place.
- The result of a call of a function declared `#tied(p)` has the anchor of the memory owned at the place of the argument for `p`; for `#tied(p.f)`, owned at that place's path followed by `f`. If the contract names the parameter itself and the parameter is a pointer, many-pointer or slice to a type that holds no pointer, so that it owns nothing the result could point into instead, the result also has the argument's anchors that are not whole.
- A call of a function declared `#invalidates(p)` kills the memory owned below the place of the argument for `p`, after the arguments are evaluated; for `#invalidates(p.f)`, the memory owned below that place's path followed by `f`.
- Assigning to a place, and passing a pointer to a non-`const` place to a call whose contract does not name that parameter, may replace the pointers stored at or below it without freeing what they pointed to: the live tracked locals holding the memory owned below the place lose those anchors, and stay alive. (A dead one stays dead, whatever becomes of the memory it pointed into.)
- A call of `new`, `make`, `make_fill`, `make_aligned` or `dupe` (§21.2) written directly in the body of a `with` that installs an `Allocator` value (not inside a function literal) also has the anchors of the memory owned that the allocator value has: memory from an arena's allocator dies when the arena releases its memory.

```
grow :: fn() needs Alloc + Out {
    l := list(i32);
    defer l.deinit();
    l.push(1);
    p := &l[0];
    l.push(2);
    print("{}\n", p^);        // error: `p` is used after a call of `push`, which may move it
    p = &l[0];
    print("{}\n", p^)         // allowed: taken again after the call
}

scratch :: fn() needs Alloc + Out {
    a := arena.new();
    s: []u8 = empty_slice(u8);
    with a.allocator() { s = make_fill(4, u8(1)) }
    a.deinit();
    print("{}\n", s[0])       // error: `s` is used after a call of `deinit`, which may free it
}
```

The contracts of the core library: `List`'s `reserve`, `push`, `extend`, `insert`, `write`, `collect`, `into_slice` and `deinit`, and `HashMap`'s `put`, `remove`, `remove_entry`, `entry` and `deinit`, are `#invalidates` of the list or map; `HashMap`'s `get_ptr` and `entry` are `#tied` to the map. `clear`, `truncate`, `pop`, `remove` and `swap_remove` of a list keep its storage, and are not.

*Rationale:* the rules of §15.6 see one body at a time, and the commonest mistakes cross a call: a pointer into a list kept across a `push`, a slice of a container used after `deinit`. A contract states what the function promises callers, so code that relies on more than the promise (that `push` did not reallocate this time) is rejected, as C++ makes iterator invalidation undefined even when the capacity sufficed. Contracts are optional: without them a call kills and ties nothing, so user code needs none, and adding one only rejects programs that break the promise it states. Ownership is not tracked (§15.4): "owned" names only where a pointer was read from.

---

## 16. Generics

Gamma has one generics mechanism: parameters whose values are known at compile time, most often types.

### 16.1 Generic functions

A function with one or more parameters of type `type`, or one or more compile-time value parameters (§16.5), is generic. It is checked as follows:

```
max :: fn(T: type, xs: []const T) -> ?T where Ord(T) {
    best := try xs.get(0);
    for x in xs { if x > best => best = x }
    best
}
```

- **Checked once.** The body is type-checked once, where it is written, treating each type parameter as an opaque type that supports only what its constraints grant (§16.3). An error in a generic body is reported there, whether or not the function is ever called.
- **Monomorphized.** Each distinct set of type arguments produces a separate compiled function. Instantiation never fails type-checking, with two exceptions, both reported at the instantiating call: an untyped literal used at type `T` is checked against each instantiation (`T(300)` where `T` is `u8`), and an `@write` template is checked against its arguments (§21.6.1). `T(c)` for an untyped constant `c` types `c` at `T`, exactly as `x: T = c` does (it needs `Num(T)`, or `Float(T)` for a float constant); `T(x)` for a typed `x` is not available, since no conversion to every type `T` is lossless: use `x.to(T)`, `x.wrap(T)`, `x.sat(T)` or `x.checked(T)`.
- Type parameters, effect-set parameters (`E: effects`, §16.6) and `const` parameters are compile-time; any other parameter is an ordinary run-time parameter.
- **Type arguments must be first-class run-time types.** A second-class function type `fn(…)`, `type`, an effect type, or any type containing one is not a valid argument for a type parameter (of a function or of a generic type). This is checked at each instantiation. Without it, `Box(fn() -> i32)` could store a second-class value and let it outlive its frame.

### 16.2 Inference of type arguments

At a call, type parameters may be omitted when they can be **inferred** from the value arguments:

- A compile-time parameter (a type parameter, an effect-set parameter or a compile-time value parameter) is **inferable** if the type of another parameter mentions it (other than inside a computed array length, §16.5). An inferable parameter is **never bound positionally**: it is inferred from the run-time arguments, or written by name when the arguments do not determine it or determine another type than wanted: `make_fill(T: u8, 64, 0)`. Positional arguments bind the remaining parameters in order (§11.3), so `max(scores)` passes `scores` and `max(i32, scores)` is an error. A compile-time parameter that is not inferable, such as `T` in `list(T: type) -> List(T)`, is an ordinary positional parameter: `list(string)`.
- Inference matches each value argument's type against its parameter's type structurally (`[]const T` against `[]u8` gives `T = u8`, using the coercion `[]T → []const T` where necessary). A parameter type `?P` matched against an argument whose type is not optional matches `P` against it, since the argument coerces to `?P` (§6.4): `first(b)` with `first :: fn(T: type, b: ?Box(T))` and `b: Box(i64)` has `T = i64`, and an argument of type `?i32` for `x: ??T` gives `T = i32`. Each type parameter must be determined by at least one argument, and all determinations must agree **exactly** — no widening is applied during inference. `f(1u8, 300u16)` against `fn(T: type, a, b: T)` is a compile error; write `f(T: u16, 1, 300)` or convert. The arguments are matched in an order that does not depend on how they are written: a function literal is matched after the other run-time arguments, so its parameter types can come from them (`apply_n(fn(w) => w + 1, 3, v)` takes `w`'s type from `v`).
- In a method call (§7.10), the receiver is matched first, and the type parameters it determines are fixed: an argument whose parameter type mentions no other type parameter is coerced to that type (§6.4) instead of taking part in inference. With `names: List(string)`, `names.push(buf[..])` pushes a `string` even though `buf[..]` is a `[]u8`.
- Untyped literal arguments do not determine a type parameter; they take the inferred type. A type parameter that nothing but untyped literals could determine takes their fallback types (§6.1): with `log :: fn(A: type, const template: string, args: ..A)`, `log("{}", 5)` has `A = i32` and `log("{} {}", 5, 1.5)` has `A = (i32, f64)`.
- Writing an inferable parameter by name fixes it: the run-time arguments are then coerced to the types it gives, as at any coercion site (§6.4).
- A named function, or a function literal, written as an argument whose parameter type is still to be inferred determines nothing and is a compile error: it converts to either kind of function type (§5.14), so it has no type of its own. Passed to `args: ..A`, it would be formatted as its address, which is almost never what was meant. Give it a function pointer type first (`p: ^fn() -> i32 = f`) to pass its address, or call it.

```
biggest := max(scores) or 0;        // T = i32, from scores: []i32 (coerced to []const T)
names   := list(string);             // T is not inferable: a positional parameter
bytes   := make_fill(T: u8, 64, 0);  // T by name: the literals alone would make it i32
names.push("ada")                    // push(string, &names, "ada"): T inferred, & inserted (§7.10)
```

### 16.3 Constraints

```
where_clause = 'where' constraint % ','
constraint   = ident '(' type ')'
```

The constraints are a closed set of predicates on types. A generic body may use exactly the operations its constraints grant:

| Constraint | Satisfied by | Grants |
| --- | --- | --- |
| `Eq(T)` | every type for which `is` is defined (§7.6) | `is`, `is not`, `in` over `T`, literal patterns of `T`, `@hash` (§16.8) |
| `Ord(T)` | `bool`, integer, float and simple enum types; tuples, arrays (other than math vectors) and slices of `Ord` types (§7.5) | `Eq`, plus `< <= > >=` |
| `Num(T)` | integer and float types | `Ord`, plus `+ - * /`, untyped literals at `T` |
| `Int(T)` | integer types | `Num`, plus `%`, the overflow flavors, shifts, bitwise ops, and the integer methods of §21.3 (`.to`, `.wrap`, `.checked`, `.sat`, `min`, `abs_diff`, …) |
| `Neg(T)` | signed integer and float types | `Num`, plus unary `-` |
| `Float(T)` | float types | `Neg`, plus float methods (§21.3) |
| `Plain(T)` | plain-data types (§5.19) | `---` at `T`, `.bits` to and from `T` |

Without any constraint, a type parameter `T` still supports: declaring variables and parameters of type `T`, copying, taking addresses, forming `^T`, `[]T`, `?T`, `E!T`, `[N]T`, passing `T` to other generics whose constraints it satisfies, `@size_of(T)` and `@align_of(T)`.

Operations beyond these come in as function parameters (`less: fn(a, b: ^const T) -> bool`) or as compile-time parameters (§16.4, §16.5). Gamma has **no user-defined traits, interfaces, typeclasses or overloading**; §16.9 explains how the jobs they usually do are done instead.

### 16.4 Generic types

The parameters of a `struct`, `enum`, `union` or `effect` are always compile-time, because they are part of the type. Those of a `struct`, `enum` or `union` may be types or values of the types allowed for compile-time value parameters (§16.5), including function values; an effect's are types or effect sets (§12.1). The standard library's hash map (`std/collections/hash_map`) is declared:

```
HashMap :: struct(K, V: type,
                  hash: ?^fn(key: ^const K, seed: u64) -> u64 = null,
                  eq:   ?^fn(a, b: ^const K) -> bool = null) {
    …
}

ids := hm.hash_map(string, u32);                            // @hash and `is`
ids.put("ada", 1);

names := hm.hash_map_with(K: string, u32, hash: ascii_fold_hash, eq: ascii_fold_eq)   // case-insensitive keys
```

- Parameters may have defaults, which must be constant expressions; arguments may be named.
- A function-pointer parameter of a generic type must be given a **named function** (or a constant bound to one, or `null`) with an empty effect set. It is baked in at monomorphization, so calls to it are direct.
- *Note:* `Eq` is `is`, so a map keyed by floats cannot find NaN keys; such maps should key by `x.bits(u64)`.
- Two instantiations `G(a1, …)` and `G(b1, …)` are the same type iff each pair of arguments is the same: types are identical, values are `is`-equal, functions are the same declaration (§5.18). Since `-0.0 is 0.0`, `G(-0.0)` is `G(0.0)`, and its body sees `0.0`; every NaN argument is one value. A type name shows a value argument as a constant expression that gives it: `Clamped(0.0, 1.0)`, `At(Pt(x: 1, y: -2))`, `Run(.Fast)`.
- `where` clauses on a generic type constrain its type parameters; they are checked at each instantiation (a compile error at the instantiation if violated) and assumed inside the type's declaration and its methods.
- A generic type is written applied: `List(T)`. Inside its own module, methods take it as `^List(T)`, with the type's parameters as their leading compile-time parameters.

**Type functions.** A function whose parameters are all compile-time, whose result type is `type` and whose body is `=>` and a type expression is a **type function**:

```
Pair :: fn(T: type) -> type => struct { first, second: T }
Grid :: fn(T: type, W, H: usize) -> type => [H][W]T
Opt  :: fn(T: type) -> type => ?T
```

- Its parameters are compile-time without `const`, as a generic type's are, and may have defaults. Its body is a single type expression, never a block: a type function cannot branch on its parameters (§16.7) or inspect them, so whatever it is applied to, it builds the same shape.
- When the body is a `struct`, `enum` or `union` literal, which is then nominal (§3.4), the type function declares a generic type: `Pair` above is the same declaration as `Pair :: struct(T: type) { first, second: T }`, which is the short form of it, and it has a namespace, methods and handler declarations as that would. Each distinct argument list gives one type, so `Pair(i32)` is the same type wherever it is written (§5.18).
- Any other body declares a **generic alias**: `Grid(u8, 4, 4)` is `[4][4]u8` and `Opt(T)` is `?T`, expanded where they are written, before inference, so a parameter of type `Opt(T)` infers `T` from a `?u8` argument.
- A type function is applied only to compile-time arguments, where a type is expected or as the argument of a `type` parameter; it is not a run-time value and cannot be passed to a parameter of function type.

### 16.5 Compile-time value parameters

A function parameter declared with `const` before its names is a **compile-time value parameter**, a constant of its type that each call supplies:

```
rotate :: fn(const N: usize, T: type, a: [N]T, by: usize) -> [N]T { … }
print  :: fn(A: type, const template: string, args: ..A) needs Out
```

- `const` applies to every name of its group (`const R, C: usize`). It is not written on a type or effect-set parameter, which is compile-time already, nor on a rest parameter, in a function type (§5.14), or in a type's parameters (§16.4), which are all compile-time: each is a compile error.
- *Rationale:* the declaration is written `N: usize`, as every parameter and a generic type's parameters are, because it gives `N` a type; `x :: e` would read as binding `N` to the type `usize`. `const` names what differs: the value is a constant, known when the call is compiled.
- Its argument must be a constant expression (§7.15). Each distinct argument value produces a separate instantiation, as for type parameters, so inside the body the parameter is a constant: it may size arrays and be passed to other compile-time parameters.
- The body is still checked once, treating the parameter as an unknown constant of its type. `when` conditions may not depend on it (§16.7).
- Its type must be one whose values can be compared with `is` at compile time: an integer, float, `bool` or simple enum type (§5.11), or an array, tuple or struct (other than a `#bits` struct) whose elements and fields have such types; or, as the whole type, `string` (compared by contents) or a function pointer type `^fn(…)` or `?^fn(…)` (compared by declaration, §16.4). Any other type, such as a pointer, a slice, an optional of a value or a struct with a `string` field, is a compile error at the declaration (or, for a type parameter, at the instantiation). Two arguments give the same instantiation iff they are `is`-equal. A `#bits` struct is passed as its underlying integer.
- Inside the body (and in the fields of a generic type, §16.4), an array length may depend on compile-time `usize` parameters: it is either such a parameter (`[N]T`) or a **computed length**, an expression over them, integer constants and the plain operators `+ - * / % << >> & | ~` (`[N + 1]T`, `[R * C]T`, `[N / 2]T`). The body is checked once, so array types are compared symbolically: two computed lengths are the same when they are the same expression after folding constant subexpressions, and otherwise different (`[A + B]T` and `[B + A]T` are different types, as are `[2 * N]T` and `[N + N]T`). Lengths that must agree are written the same way. Each instantiation evaluates the computed lengths it uses; one that overflows or divides by zero for the arguments given is a compile error at the instantiation. A length computed from a type (`[@size_of(T)]u8` for a type parameter `T`), with another operator or from a parameter of a type other than `usize`, is a compile error. An array whose length depends on a parameter is constructed with a fill `[N]T(..x)` (§7.11) or `---` (positional elements cannot be counted against an unknown length), and `a.len` is its length.
- A compile-time value parameter that appears in the type of another parameter, other than inside a computed length, is inferable (`N` above, from `a: [N]T`; not `N` from `a: [N + 1]T`) and is omitted or supplied together with the type parameters (§16.2). Any other compile-time value parameter (such as `template`) is bound like an ordinary parameter.
- A type parameter used only by an omitted defaulted parameter takes the default's type: with `f :: fn(A: type, x: A = ())`, `f()` has `A = ()`.

### 16.6 Generic effects and effect-set parameters

Effects may have parameters (`Yield(T)`). An effect set may mention type parameters of the enclosing generic function: `needs Yield(T)`.

**Effect-set parameters.** A parameter declared `E: effects` stands for a set of effects. Functions, generic types, effects and handler declarations may have them, and they are compile-time like type parameters: each distinct set produces its own instantiation.

```
apply :: fn(E: effects, f: ^fn(x: i32) needs E, x: i32) needs E {
    f(x)
}

Sched :: effect(E: effects) {
    spawn_raw: ctl(entry: ^fn(arg: rawptr) -> never needs Sched(E) + E, arg: rawptr, stack: []u8),
    …
}
```

- In an effect set, `E` stands for the effects of `E`; after instantiation it is replaced by them (duplicates merge). `E` is not a type, an effect or a value: it may appear only as a term of an effect set or as the argument of another effect-set parameter (`Sched(E)`, `Scheduler(E)`).
- An argument for an effect-set parameter is an effect set (§12.3) without `needs`: `Sched(Out + Clock)`, `fiber.scheduler(Out + Clock)`. It may be a single effect (`Sched(Out)`), a named effect set, or another effect-set parameter. Like any compile-time parameter, a function's effect-set parameter is positional unless it is inferable (§16.2), and an inferable one may always be written by name. It is inferable in two cases, each with one rule:
  - when the type of another parameter mentions it, it is inferred from that argument, as a type parameter is: from the effect set of the argument's function type (`f: ^fn() needs E` against an argument that `needs Out`), or from the arguments of an effect named once on each side (`Sched(E)` against `Sched(Out)`); a lone term `E` beside named effects takes the argument's effects that the parameter type does not name;
  - when it occurs only in the arguments of an effect in the function's own effect set (`helper :: fn(E: effects) needs Sched(E)`), it is inferred the way an operation call picks its instantiation (§12.1): from the one instantiation of that effect available at the call. `helper()` in a function that `needs Sched(Out + Clock)` is `helper(E: Out + Clock)`. The rule is local: it reads only the caller's own effect set and enclosing `with`s, exactly as performing `Sched.join()` there does.
  One that is neither given nor inferred, and one left out at the end of an effect's or type's arguments, is the empty set (`Sched` is `Sched` of the empty set).
- The body is checked once, with `E` as an opaque member of the sets that mention it: `apply` may call `f` because its own set includes `E`. Since `E` might include any effect, a `with` may not handle anything around code that performs `E` (the next paragraph's rule, for effect sets).

This is how a stored function pointer can be polymorphic in its effects without effect variables in the types of values: `std/fiber`'s `Sched(E)` lets tasks perform the effects `E`, which the scheduler's handler, `handler(E: effects) Sched(E) for ^Scheduler(E) needs E`, requires where it is installed (§14.6).

**Distinctness.** Because generic bodies are checked once, handler resolution must not depend on the instantiation. Two instantiations of the same generic effect are **provably distinct** if they differ in some argument position where both are concrete and unequal (`Yield(i32)` and `Yield(u8)`), or where one is concrete and the other is a different type constructor applied (`Yield(i32)` and `Yield(^T)`). Inside a generic function or type, two instantiations that are neither identical nor provably distinct may not meet in either of these ways:

- both in the declared effect set: `needs Yield(T) + Yield(U)` and `needs Yield(T) + Yield(i32)` are compile errors, since `T` might be `U` or `i32`. (A second-class parameter's effects are performed where it is called, which the next rule covers: `map :: fn(A, B: type, src: fn() needs Yield(A), f: fn(a: A) -> B) needs Yield(B)` may loop `for a in src() { yield(f(a)) }`, since the loop's handler takes exactly the calls of `src`.)
- one performed inside a `with` that handles the other: `with (handler Yield(u32) { … }) { yield(x) }` with `x: T` is a compile error, since whether the handler catches the `yield` would depend on `T`. The implicit `with` of a `for` loop handles only the loop's source call (§13.2); performs in the loop body are handled outside the loop and are not affected by it.

### 16.7 Restrictions

- `when` conditions may not depend on type parameters or compile-time value parameters of an enclosing generic function or type (that would make "checked once" impossible). Use separate functions.
- A generic function named without arguments is not a value. Applied to *only* its compile-time arguments (types and `const` values, every one given, positionally or by name as §11.3 binds them, and at least one run-time parameter without a default left out) it denotes that instantiation as a function pointer (§11.7): `p: ^fn(s: string) -> ?u8 = parse_int(u8)` (`T` is not inferable there, so it is positional), `q: ^fn(x: u8) -> u8 = double(T: u8)` for `double :: fn(T: type, x: T) -> T`. A function without required run-time parameters is always called. When a function pointer type is expected, a bare generic function name takes its type arguments from it by matching its run-time parameter and result types (`p: ^fn(x: u8) -> u8 = double` for `double :: fn(T: type, x: T) -> T`); this needs every compile-time argument to be a type that the match determines. There is no other partial application of type arguments; write a wrapper function.
- Recursion between generic instantiations must terminate: an instantiation that (transitively) requires an instantiation with a strictly larger type argument is a compile error after an implementation-defined depth (at least 64).

### 16.8 Structural hashing

`@hash(x, seed)` (§20.3) is defined for every type that satisfies `Eq`, and only those. It is derived from the structure of the type exactly as `is` is (§7.6): integers, `bool` and simple enums by value; floats by value with `-0.0` hashed as `0.0`; pointers by address; arrays, vectors, tuples and structs by their elements, lanes and fields in order (padding ignored); slices by length and content; other enums by tag and payload; optionals and results by state and value. The guarantee is:

> if `a is b`, then `@hash(a, s) is @hash(b, s)` for every seed `s`.

The algorithm is implementation-defined, need not be stable across builds or targets, and must give good distribution (it is meant for hash tables, not for persistence or security). It is constant-evaluable for values that contain no pointers or function pointers (a null optional pointer contains none), and a hash computed at compile time is the one the program computes for the same value and seed when it runs, so a table built at compile time can be searched at run time; hashing a value that holds a pointer at compile time is an error. Because it is defined by the compiler from the type's structure, it never needs to be written by hand and cannot be overridden; a container that needs a different notion of equality takes its own `hash` and `eq` functions (§16.4).

### 16.9 No user-defined traits

Gamma has no user-defined traits, interfaces or typeclasses: no declaration that lets a type promise to provide named operations, and no mechanism that finds an implementation implicitly. The closed constraints of §16.3 are fixed by the language.

*Rationale.* Traits combine five jobs. Four are already done by other features, each with its cost visible at the use site; the fifth — implicit, compositional resolution of implementations — is what Gamma deliberately omits, because its rules (coherence, orphan rules, overlap, associated types, effect sets on trait methods) would be the largest and least predictable part of the language, and because a reader could not tell from a call which code runs. Handler declarations (§12.6) are the one, confined, place where a type supplies an implementation. See Appendix C.6.

The idiomatic replacements:

| Need | Gamma idiom |
| --- | --- |
| Bound a generic body to operations on `T` | a closed constraint (`where Ord(T)`), or a function parameter |
| An algorithm that needs per-call behavior | a second-class function parameter: `xs.sort_by(fn(a, b) => a.score > b.score)` |
| Order structs | order a tuple of keys: `people.sort_by_key(fn(p) => (p.last, p.first))` |
| Hash or compare keys | nothing to write: `@hash` and `is` are structural; custom ones are parameters of the hash map type (§16.4) |
| A data structure with fixed, consistent behavior | a compile-time parameter of the type: `BTree(K, V, less: by_name)` |
| Print or log any value | `print("{} at {}", name, pos)`, which formats every type structurally (§21.6); custom display is an ordinary function returning a string |
| Run-time dispatch over a closed set of cases | an enum and `match` |
| Run-time dispatch over an open set (plugins, drivers) | a struct holding a data pointer and a `^const` vtable of `^fn`s, as `Allocator` does (§15.2) |
| An implementation supplied by the caller's context | an effect and a handler (§12) |
| Generic arithmetic over user-defined number types | pass the operations as a constant struct: `dot(FIXED_RING, xs, ys)` with `Ring :: struct(T: type) { zero: T, add, mul: ^fn(a, b: T) -> T }` |
| Methods on a type | functions in the type's module, called with method syntax (§7.10) |
| Extend another module's type | a free function |

---

## 17. Compile-time evaluation

Gamma has no macro language and no separate compile-time sublanguage. Ordinary functions run at compile time when their effect set proves they cannot touch the outside world.

### 17.1 What can run at compile time

A call can be evaluated at compile time if:

- the callee is a Gamma function (not `foreign`) whose effect set is empty. Its body may still perform effects that it handles itself (an iterator consumed by a `for`, an `Alloc` served by a fixed-buffer allocator over a local array), because those never leave the evaluation. An empty set excludes `Sys`, and therefore foreign calls and `#global` access; and
- every argument is a constant expression (§7.15).

The compile-time evaluator implements the language exactly as the target would, including the target's integer sizes, layout and float semantics, with every checked operation checked (regardless of build mode) and every form of undefined behavior detected. A failing check, detected UB, a `trap`, or exceeding the step budget is a **compile error** that reports the compile-time call stack.

```
CRC32 :: crc_table(0xEDB88320)        // crc_table :: fn(poly: u32) -> [256]u32
```

### 17.2 Where compile-time evaluation happens

**Required.** Compile-time evaluation is required — and failure to evaluate is a compile error — for: top-level `::` initializers; array lengths; `when` conditions; arguments for compile-time parameters (type parameters and compile-time value parameters of functions, all parameters of generic types); default values of parameters and fields (each evaluated once, where it is declared, except that a default of a parameter whose type mentions a type parameter is evaluated for each type it is used at, and `@caller_location()` is evaluated at each call); `@static_assert`; and `#global` initializers.

**Opportunistic.** An immutable local `x :: e` whose initializer is a constant expression is evaluated at compile time if evaluation succeeds within the step budget; if it runs out of steps, it is evaluated at run time instead (no error). Any other failure (a failing check, UB, `trap`) is still a compile error, since the same call would fail at run time. In a generic function, so is a local whose initializer depends on the function's type or value parameters (`B :: @size_of(T)`), in each instance; one that does not (`F :: "{} = {}\n"`) is evaluated once, as in any other function.

### 17.3 Step budget

Each required evaluation has a budget of evaluation steps (implementation-defined, at least 10⁷ per top-level declaration). `#fuel(n)` on a declaration raises its budget to `n`. Exceeding the budget in a required evaluation is a compile error naming the call. Calls also nest only to an implementation-defined depth (recursion at least 10⁴ calls deep is supported); going deeper is a stack overflow, a compile error in every evaluation, opportunistic ones included.

### 17.4 What a constant may contain

A compile-time value that becomes part of the program (a top-level constant, a `#global` initializer, an opportunistically-evaluated local) is placed in static memory. Its type and value are restricted:

- It may contain pointers only of `const` kinds (`^const T`, `[^]const T`, `[]const T`, `cstring`, `?` of these) and function pointers. A mutable pointer, `rawptr`, `cont`, `Allocator`, or second-class value in a constant is a compile error — except in a `#global` initializer, where `null` is allowed for optional pointers.
- Every pointer in it must point into static data: a string literal or another top-level constant (or into the constant itself). A pointer into memory that existed only during the evaluation — its stack frames or buffers it allocated from — is a compile error.

So a table built at compile time is returned by value (`[N]Entry`), and other constants may refer to it with `const` slices.

### 17.5 Compile-time-only values

Values of type `type`, effect types, modules, and untyped constants exist only at compile time. They may be bound with `::`, passed to compile-time parameters, compared with `is` (types), and used in `when`, but cannot be stored in run-time variables.

### 17.6 Foreign code

`foreign` functions are never evaluated at compile time, whatever their effect annotation (§19.2). A function that calls one is not compile-time evaluable.

### 17.7 Static assertions

`@static_assert(cond, "message")` may appear as a top-level declaration or in a sequence. `cond` must be a compile-time `bool`; if it is `false`, compilation fails with the message. In a generic body, a condition that depends on the body's parameters (`@size_of(T) <= 8`) is checked for each instantiation.

```
@static_assert(@size_of(Header) is 16, "Header must match the on-disk format")
```

---

## 18. Safety, checks and undefined behavior

### 18.1 The one rule

Every run-time check in Gamma follows one rule: **it traps in Debug, Checked and Safe builds and is removed in Fast builds.** There is no syntax to disable a check locally. Implementations remove checks they can prove cannot fail, in every mode. Two checks are exceptions and are never removed: integer division by zero and signed division overflow (§7.4.5).

### 18.2 Checked operations

| Operation | Condition checked | In Fast builds, on failure |
| --- | --- | --- |
| `+ - * <<` and unary `-` on integers (plain flavor) | no overflow | unspecified value |
| shift by ≥ the width (any flavor) | amount < width | unspecified value |
| `x.to(T)` integer → integer | the value fits `T` | unspecified value |
| `x.trunc(T)`, `.round`, `.floor`, `.ceil` float → integer | in range, not NaN | unspecified value |
| `x!` | not `null`, not an error | unspecified value |
| `a[i]` on arrays and slices | `i < len` | undefined behavior |
| slicing `a[lo..hi]` | `lo <= hi <= len` | undefined behavior |
| `p.cast(P)` | address aligned for `P` | undefined behavior on use |
| `@min_stack` and fiber stack overflow | enough stack | undefined behavior |
| `@unreachable()` | never evaluated | undefined behavior |
| consuming a continuation twice; `with` completing with unconsumed continuations; consuming on the wrong `with` or thread | §14.2 rules | undefined behavior |
| `assert` (§21.6) | condition is true | removed |
| integer `/`, `%` | divisor ≠ 0; not `MIN / -1` | **always traps** |

An *unspecified value* is a valid value of the result type (§1.3): using it cannot by itself cause UB. However, an unspecified *pointer* (from `x!` on a null `?^T` in Fast builds) may be dereferenced only at the risk of UB, as with any invalid pointer.

### 18.3 Debug build extras

In addition to performing all checks, a Debug build must:

- fill `---` storage, freed allocations and dead stack frames with recognizable patterns (`0xAA`, `0xDD`);
- tag each allocation with its allocator and trap when it is freed through a different one, reporting both sites;
- place guard pages (or equivalent probes) on fiber stacks;
- use the leak-checking allocator for tests;
- report, with a trap's location, the calls that led to it: each call's location and the function it lies in, innermost first. Implementations may leave out frames of the core library. A report of more than 20 calls consists of its first 10 and its last 10 calls, with the line `  ... more calls` between them, which does not state how many calls were left out; so a stack overflow, whose depth differs between implementations, reports identically.

Debug builds may skip optimizations, including handler specialization; this never changes meaning.

### 18.4 Undefined behavior

The following, and only the following, have undefined behavior in Checked and Fast builds (Debug builds catch some of them, §18.3; Safe builds turn most of them into traps, §18.7):

1. Accessing an object outside its lifetime: use after `free`, use of a dangling pointer to a dead local or fiber stack. (The uses of a dead value that are certain are compile errors, §15.6.)
2. Accessing memory through a pointer `^T` that is misaligned for `T`, or that does not point to `@size_of(T)` bytes of one object (for example a `^u64` to the last four bytes of an array, or a `downcast_unchecked` to an `Outer` that the object is not the start of, when the access runs past the object). Accessing in-bounds, aligned bytes as another type is defined (below).
3. Indexing or slicing out of bounds in Fast builds (§18.2), and any access through a many-pointer outside its allocation; pointer arithmetic that leaves an allocation (other than one-past-the-end); subtracting or comparing many-pointers into different allocations.
4. Writing to an object through a pointer derived (by `cast`) from a `const` pointer when the object is a constant, string literal, or otherwise in read-only static memory.
5. Reading a `bool`, enum, optional, result, pointer, or function pointer whose bytes are not a valid value of its type (reachable only through an untagged `union`, foreign code, or `cast`).
6. Freeing memory through the wrong allocator, or twice.
7. A data race (§19.6).
8. The Fast-build cases marked "undefined behavior" in §18.2.
9. Violating the contract of a foreign function, or a foreign function's own undefined behavior.
10. Volatile, atomic, or assembly operations used against their stated requirements (§19).
11. Calling a function through a function pointer of a type that `cast` could not give it from the function's own type (§6.6, reachable only through an untagged `union` or foreign code), or through one `cast` gave it with arguments the callee misuses. An implementation may document what such a call does on a target; the C back end does not promise it, since the C compiler may compile the call by the callee's own signature when it can see the callee.

Everything else is defined. In particular, integer overflow, reading `---` storage, NaN handling, and shift amounts never cause UB.

Memory has no declared type. An access through a `^T` whose address is aligned for `T` and covers `@size_of(T)` bytes of one live object reads or writes those bytes as a `T`, whatever type the object was created with or last written as: reading reinterprets the bytes as `bits` does (§6.6), and is undefined only when they are not a valid value of `T` (case 5). So a `^u32` into a `[4]u8`, a `^f64` over a `u64`, or a `^Header` over the start of a byte buffer are all defined when aligned and in bounds, and an implementation may not assume that pointers to different types do not alias (C's strict aliasing does not apply).

*Rationale:* a systems language reinterprets memory constantly (allocators, I/O buffers, serialization). Type-based alias analysis would make such code subtly undefined for a small speed gain, and byte-addressed memory makes interpreted, native and Safe builds agree (Safe builds keep one exception: a pointer must have been stored as a pointer, §18.7).

### 18.5 Traps

A trap terminates the process immediately (Debug, Checked and Safe builds report the reason, and Debug and Checked builds the location, to standard error first); on a freestanding target it calls the program's `#trap_hook` instead (§3.7.1). It does not unwind, run `defer` expressions, or return to any handler. `trap(msg)` (§21.6) traps unconditionally in every build mode.

### 18.6 What Checked mode does not check

Checked mode checks local facts: arithmetic, bounds, unwraps and the continuation rules. It does not check use-after-free, dangling pointers, accesses through many-pointers or data races; those need a pointer to know what it points to, which costs more than a release build should pay by default. Safe builds (§18.7) pay it.

### 18.7 Safe builds

A Safe build performs every check of a Checked build and also checks every memory access. Each pointer carries, invisibly, the **allocation** it was derived from: a global, a local, a `#thread_local`, or a block obtained from the system by an allocator. An access through a pointer traps unless it lies within that allocation, the allocation is still live, and the access is otherwise permitted. A trap reports its reason; it need not report the source location. Safe builds are optional (§1.4); where `@target.mode` can be `.Safe`, they behave as follows.

The cases of §18.4 become:

1. Accessing an object outside its lifetime traps: use after `free`, use of a pointer to a dead local or to the stack of a fiber that has completed.
2. Accessing memory as a type other than the one stored there reinterprets the bytes, as `bits` would, for data other than pointers. A pointer read from memory that does not hold that pointer (written as bytes, or partly overwritten) grants access to nothing, and accessing through it traps.
3. Out-of-bounds indexing in Fast builds is not possible (Safe builds check it), and any access through a many-pointer outside its allocation traps. Pointer arithmetic is defined whatever the result; only the access is checked. Subtracting or comparing many-pointers into different allocations gives an unspecified value.
4. Writing to read-only memory traps.
5. Reading a value whose bytes are not valid for its type gives unspecified results, which may differ between reads, but cannot access memory outside what the program's pointers permit.
6. Freeing memory twice, or freeing a pointer that is not the start of a live allocation, traps. Freeing through the wrong allocator traps or frees the allocation, depending on how the allocators obtain memory.
7. A data race gives unspecified values to the racing reads, but a pointer read in a race is one of the pointers written to that location, with its access intact; a race cannot corrupt memory.
8. Fast-build cases do not arise.
9. Foreign code must itself be compiled for Safe builds (§19.2), and is then held to the same checks; its own errors trap.
10. `@asm` is limited to what the implementation can check (§19.5); assembly it cannot check traps or is rejected.

Running out of stack, on a thread or a fiber, traps. Frames may be larger than in other builds, so a deep recursion that fits in a Checked build's stack can trap in a Safe build's.

Safe builds protect allocations, not what a program does inside them: an allocator that hands out pieces of one large block protects only the block, so an access past the end of one piece into the next is not caught. The library's allocators (§15.2) give each allocation its own block in Safe builds so that the checks reach every object; an allocator written in Gamma can do the same by testing `@target.mode`.

*Rationale:* Safe builds follow the model of Fil-C (a memory-safe implementation of C), which a C-generating implementation can use directly. Because the checks are on accesses, not on the source program, code written for other builds needs no change, and code that is memory-safe behaves the same in all builds.

---

## 19. Interoperability and low-level facilities

### 19.1 C-compatible types

A type is **C-compatible** if it is one of:

| Gamma | C |
| --- | --- |
| `u8 u16 u32 u64`, `i8 i16 i32 i64` | `uint8_t` … `int64_t` |
| `u128`, `i128` | `unsigned __int128`, `__int128` (where the C ABI has them) |
| `usize`, `isize` | `size_t`, `ptrdiff_t` |
| `f32`, `f64` | `float`, `double` |
| `bool` | `_Bool` |
| `^T`, `^const T`, `[^]T`, `[^]const T`, `rawptr`, `cstring`, and `?` of each | `T *`, `const T *`, `void *`, `const char *` (nullable only when `?`) |
| `^fn(…) -> R` with C-compatible parameters and result, empty effect set or `Sys` | function pointer |
| `[N]T` and `#vec [N]T` of a C-compatible `T` (as a struct field) | `T[N]` |
| `std/complex`'s `Complex(f32)`, `Complex(f64)` (on x86-64 System V and AArch64, also as parameters and results) | `float _Complex`, `double _Complex`: a struct of two floats has their layout and is classified like them there |
| `struct` whose fields are all C-compatible (including `#packed`, `#align`) | `struct` with the same layout |
| untagged `union` whose fields are all C-compatible | `union` |
| `#bits(U)` struct | `U` (C bitfields have implementation-defined layout, so Gamma exposes the underlying integer instead) |
| `()` as a return type | `void` |

The module `std/c` provides aliases for C's platform-dependent types: `c_char`, `c_schar`, `c_uchar`, `c_short`, `c_ushort`, `c_int`, `c_uint`, `c_long`, `c_ulong`, `c_longlong`, `c_size_t`, and so on.

Enums, optionals of non-pointers, results, slices, tuples, arrays as parameters, second-class functions and `cont` are not C-compatible.

### 19.2 Foreign functions

```
c    :: import "std/c"               // C's platform-dependent types (§19.1)
libc :: foreign "c" {
    puts   :: fn(s: cstring) -> c.c_int
    qsort  :: fn(base: rawptr, n, size: usize, cmp: ^fn(a, b: rawptr) -> c.c_int)
    printf :: fn(fmt: cstring, ...) -> c.c_int
    strlen :: fn(s: cstring) -> usize needs not     // trusted: performs no effects
    #global errno: c.c_int                            // a foreign variable
}
```

- `foreign "lib" { … }` declares functions (and `#global` variables) provided by the named library ("c" is the C standard library; other names are passed to the linker). The block is bound to a name like a module. `#link_name("sym")` on a member overrides the symbol name. Since both reach the linker, a library name consists of letters, digits and `_ . + -` and does not begin with `-`, and a symbol name of letters, digits and `_ $ . @`. In a Safe build (§18.7) every foreign library, the C library included, must be built for Safe builds as well.
- Parameter and result types must be C-compatible.
- A foreign function needs `Sys` unless annotated. An annotation with a smaller set — usually `needs not`, the empty set, which ends the signature and is allowed only here — is a **trusted assertion** by the programmer that the C function touches nothing but its arguments; it is not verified. (`needs not Alloc` is a syntax error: Gamma has no way to exclude an effect, and `not` never means "everything but".) Foreign functions are never evaluated at compile time regardless (§17.6).
- **Variadic** functions are declared with a final `...`. Arguments passed in the variadic position must have C-compatible scalar types of at least C `int` width for integers and `f64` for floats (C's default argument promotions are not applied implicitly; convert explicitly, e.g. `c.c_int(x)`, `f64(y)`). Gamma functions use rest parameters (§11.2) instead.
- Narrowing at the boundary (`usize` lengths to `c.c_uint`, and so on) is never implicit: write `n.to(c.c_uint)` or `n.checked(c.c_uint) or …`. `T(x)` checks the *type's* range, never a proven value range, so that legality never depends on how clever the compiler's analysis is.
- An interpreter may call foreign functions itself, with the semantics of a native call: C sees the memory the pointers it is given point to, and what C writes there is visible afterwards. Where it cannot give a call those semantics (a library it cannot load, a signature it cannot pass), it must run the program natively instead.
- **Calling convention**: the target's C ABI by default. `#callconv(.X)` selects another: `.C` (the target's C ABI, the default, so it only states the default), `.SysV` (the System V AMD64 ABI) and `.Win64` (the Microsoft x64 ABI). `.SysV` and `.Win64` exist only where `@target.arch` is `.X86_64`; naming them on another architecture, or naming any other convention, is an error. On the supported x86-64 targets the C ABI is System V, so `.SysV` means exactly `.C`; only `.Win64` differs.
  - The attribute applies to a top-level function declaration, to a foreign member (it describes the C function being called), and to a `^fn` type: `#callconv(.Win64) ^fn(a: i32) -> i32`. Anywhere else it is an error.
  - A function or function pointer type with a convention other than `.C` has the plain calling convention (§19.1): its effect set must be empty or `Sys`, and a function must be top-level, non-generic and capture nothing. A function literal that captures nothing and is written where such a pointer type is expected has that convention.
  - The convention is part of a function pointer type: `#callconv(.Win64) ^fn(i32) -> i32` and `^fn(i32) -> i32` are different types and no coercion converts between them, including the effect-widening coercion of §12.3. A function with a convention other than `.C` used as a value is a `^fn` carrying its convention; it cannot become a second-class `fn` value, which always uses the language's own convention. `@fiber` (§14.6) and thread entry points (§19.6) take `.C` pointers only.
  - Calls, direct or through a pointer of the right type, use the function's convention. An `#export`ed function (§19.4) is exported with its convention. The convention changes no Gamma semantics: the interpreter and compile-time evaluation ignore it.

### 19.3 Global variables

```
#global last_error: i32 = 0
```

`#global name: T = e` declares a mutable variable with static storage. `e` must be a compile-time constant (§17.4). Every read or write of a `#global`, and taking its address, performs `Sys`; accesses through a pointer obtained that way do not (they are ordinary memory accesses, §19.6). `#global` inside a `foreign` block declares a variable defined by foreign code (no initializer).

`#thread_local` may be added to make one instance per thread. On a foreign `#global` it declares a variable the foreign code defines as thread-local (C's `_Thread_local`): each thread reaches its own instance, the one the foreign code of that thread uses. (`errno` is reached as `#global errno: c.c_int` without it: the implementation knows the C library's definition.)

*Rationale:* requiring `Sys` keeps functions without `Sys` free of hidden state, which is what makes compile-time evaluation and test handlers sound.

### 19.4 Exported functions

```
#export("gm_checksum")
checksum :: fn(data: [^]const u8, len: usize) -> u32 { … }

#export("gm_load")
load :: fn(path: cstring) -> c.c_int needs Sys {
    with trapping(heap_allocator()), SystemIo: system_io(), Out + Err: system_output() {
        cfg := load_config(path_from(path)) or e => { last_error = code(e); return -1 };
        …
    }
}
```

`#export("sym")` gives a top-level function external linkage under `sym` with the C ABI, or with the function's `#callconv` (§19.2). `sym` must be a C identifier other than `main`, and no two functions may be exported under one name. An implementation's runtime may use some symbol names itself; it documents them, and they are unavailable to `#export` and foreign members, a limitation of the implementation (§23.5). On a WebAssembly target the function is also an export of the module under `sym`, which the host may call whether or not `main` has run. Its signature must be C-compatible and its effect set must be empty or `Sys`, because C callers cannot supply handlers; it installs whatever handlers it needs, using the default handlers of the core library (`heap_allocator()`, `system_io()`, `system_output()`, §21.1). The same restriction applies to any function pointer passed to C, which is enforced by the C-compatibility of `^fn` types (§19.1).

A trap inside an exported function terminates the process; it does not return to C.

### 19.5 Low-level memory access

All of these perform `Sys`.

| Intrinsic | Meaning |
| --- | --- |
| `@volatile_load(p)` | load `p^` (`p: ^const T`, `T` integer, float, pointer or `#bits`), never elided, merged or reordered with other volatile accesses |
| `@volatile_store(p, v)` | store `v` to `p^` likewise |
| `@asm(template, outputs, inputs, clobbers)` | inline assembly (below) |

`@asm(template, outputs, inputs, clobbers)` is an expression of type `()` that executes inline assembly:

- `template` is a compile-time string in the syntax of the target's GCC-compatible assembler, with operands referred to as `%0`, `%1`, … (outputs first, then inputs) as in GNU C.
- `outputs` is a list of pairs `(constraint, p)`, where `constraint` is a compile-time string such as `"=r"` or `"+r"` and `p: ^T` points to the place the operand is written to (and read from, for `+`).
- `inputs` is a list of pairs `(constraint, v)` with values `v`.
- `clobbers` is a list of compile-time strings naming registers, `"cc"` or `"memory"`.
- A list is written `()` when empty, as its single entry, or as a tuple of entries: `("=r", &x)` is one output, `(("=r", &x), ("=r", &y))` two.
- Operand types are integers of 8 to 64 bits, `usize`, `isize`, `f32`, `f64`, `bool` and pointers (`T` for outputs).
- In Safe builds (§18.7), `@asm` is limited to what the implementation can check: operands that are pointers, and templates that access memory, may trap or be rejected.
- The assembly is never removed, duplicated or reordered with other `@asm` or volatile accesses. Its meaning, and any misuse of constraints, registers or memory, is up to the target: violating the compiler's assumptions is undefined behavior. It is never evaluated at compile time.

### 19.6 Threads and atomics

Gamma adopts the C11 memory model.

- **Threads** are created by the library (`std/thread`), which requires `Sys`. A thread starts by calling a function pointer `^fn(arg: rawptr) needs Sys` (or with an empty set); it begins with no handlers installed and installs its own (`thread.defaults` installs those of the ambient effects, including `Env`, whose `exit` ends the process once the thread body has unwound). Second-class values, handlers and continuations cannot cross threads, because only function pointers and data can be passed.
- A **data race** — two accesses to the same memory location from different threads, at least one a write, at least one non-atomic, not ordered by happens-before — is undefined behavior.
- **Atomics** are intrinsics on integer, `bool` and pointer places, with an explicit memory order — a value of the core type `MemoryOrder`: `.Relaxed`, `.Acquire`, `.Release`, `.AcqRel` or `.SeqCst` — as in C11:

| Intrinsic | Result |
| --- | --- |
| `@atomic_load(p, order)` | `T` |
| `@atomic_store(p, v, order)` | `()` |
| `@atomic_swap(p, v, order)` | old value |
| `@atomic_cas(p, expected, new, success, failure)` | `?T`: `null` on success, the observed value on failure |
| `@atomic_add(p, v, order)`, `_sub`, `_and`, `_or`, `_xor`, `_max`, `_min` | old value (wrapping arithmetic) |
| `@fence(order)` | `()` |

`p` is a `^T`. Atomic intrinsics do not require `Sys`: they are memory operations on memory the function can already reach. As in C11, a load may not use `.Release` or `.AcqRel`, a store may not use `.Acquire` or `.AcqRel`, and the failure order of `@atomic_cas` may not be `.Release` or `.AcqRel`: written as a constant, such an order is a compile error; computed at run time, it acts as `.SeqCst`.

*Rationale:* a C replacement must be able to write a thread pool and a lock-free queue. Adopting C11's model means existing knowledge and tools (ThreadSanitizer) apply unchanged. Effects provide the structure on top: a thread's handlers are its own, so handler literals capturing locals are never shared.

### 19.7 Layout guarantees summary

| Type | Guaranteed layout |
| --- | --- |
| integers, floats, `bool` | §5.2–5.4 |
| pointers, `?` pointers | one address; null is 0 |
| arrays | §5.6 |
| slices | `(ptr, len)` |
| structs | C layout in declaration order (§5.10.4) |
| enums | `{ tag, payload }` (§5.11) |
| untagged `union`, `#bits` | C union; underlying integer |
| tuples | as a struct of the same fields |
| `?T` (non-pointer), `E!T`, `cont`, second-class values | unspecified |

---

## 20. Attributes and intrinsics

### 20.1 Syntax

```
attribute = attribute_name [ '(' [ expr % ',' ] ')' ]     // attribute_name is the token `#name` (§2.7)
intrinsic = intrinsic_name [ '(' [ arg % ',' ] ')' ]     // intrinsic_name is the token `@name` (§2.7)
```

Attributes precede the declaration, field, or type literal they modify. Intrinsics are expressions. Both sets are closed; an unknown name is a compile error. The exception is the implementation's own libraries: the core and standard libraries (§21, §22) may use further intrinsics that reach the runtime (opening a file, copying elements). They are not part of the language, and naming one anywhere else is a compile error.

### 20.2 Attributes

| Attribute | Applies to | Meaning | § |
| --- | --- | --- | --- |
| `#packed` | struct literal | no padding, alignment 1 | 5.10.4 |
| `#align(n)` | struct literal, field, `#global` | raise alignment to `n` | 5.10.4 |
| `#bits(U)` | struct literal | bit-packed into `U` | 5.10.5 |
| `#simd` | array type `[N]T` | a vector of `N` lanes | 5.6.2 |
| `#vec` | array type `[N]T` | a math vector of `N` elements | 5.6.3 |
| `#soa` | array type `[N]S`, slice type `[]S` | stored by field: one array per field of the struct `S` | 5.6.4 |
| `#export("sym")` | top-level function | external C-ABI symbol | 19.4 |
| `#trap_hook` | top-level function | called by every trap on a freestanding target | 3.7.1 |
| `#link_name("sym")` | foreign member | symbol name | 19.2 |
| `#callconv(.X)` | top-level function, foreign member, `^fn` type | calling convention: `.C` (default), `.SysV`, `.Win64` (x86-64 only); part of a `^fn` type; plain functions only, never second-class | 19.2 |
| `#global` | binding | mutable static storage | 19.3 |
| `#thread_local` | `#global` | per-thread storage | 19.3 |
| `#inline`, `#noinline`, `#cold` | function | inlining hints/requirements | 11.10 |
| `#fast_math` | function | relaxed float semantics | 5.3 |
| `#fuel(n)` | top-level declaration | compile-time step budget | 17.3 |
| `#tied(p)` | function | the result points into memory reached through the argument for `p` | 15.7 |
| `#invalidates(p, …)` | function | a call may free or move the memory the arguments for the named parameters own | 15.7 |
| `#deprecated`, `#deprecated("msg")` | declaration | a warning at each use, quoting the message | — |
| `#allow("rule", …)` | top-level declaration | no meaning for the program; tools that report on code (the `gamma` tool's `lint` command) report none of the named rules inside the declaration. The arguments are string literals; whether they name rules is for those tools to check, not for compiling (§23.2) | — |

### 20.3 Intrinsics

| Intrinsic | Result | Compile-time | § |
| --- | --- | --- | --- |
| `@size_of(T)`, `@align_of(T)` | `usize`, the size or alignment of type `T` in bytes | yes | 5 |
| `@min_value(T)`, `@max_value(T)` | `T`, the smallest or largest value of integer type `T` (a type parameter needs `Int(T)`); for a fixed-width type, `T.min` and `T.max` say the same | yes | 5.2 |
| `@target` | the compile-time constant struct describing the target: `os`, `arch`, `endian`, `ptr_bits`, `mode` | yes | 3.6 |
| `@offset_of(S, field)` | `usize`, the offset of the field in bytes | yes | 5.10.4 |
| `@type_of(e)` | `type` (`e` is not evaluated) | yes | — |
| `@type_name(T)` | `string` | yes | — |
| `@variants(T)` | `[N]T`; every variant of the simple enum `T` in declaration order | yes | 5.11 |
| `@variant_name(x)` | `string`; the name of the active variant of the enum value `x` | yes, if `x` is | 5.11 |
| `@location()` | `SourceLocation` (file, line, column, function) of the call | yes | — |
| `@caller_location()` | as above, of the caller (only as a parameter default) | yes | — |
| `@static_assert(c, msg)` | `()` | yes | 17.7 |
| `@compile_error(msg)` | `never`; a compile error if the call is in a taken `when` branch or compiled code | yes | — |
| `@hash(x, seed: u64)` | `u64`; structural hash, for `Eq` types | yes | 16.8 |
| `@write(sink, template, values…)` | `()`; structural formatting into a sink | yes, if `sink` is | 21.6 |
| `@stack_size(f)` | `usize` | yes | 14.8 |
| `@min_stack` | `usize` | yes | 14.1 |
| `@fiber(f, arg, stack)` | `cont(())` | no | 14.6 |
| `@volatile_load`, `@volatile_store`, `@asm` | | no | 19.5 |
| `@atomic_*`, `@fence` | | no | 19.6 |
| `@unreachable()` | `never`; checked: traps in Debug/Checked, UB in Fast | no | 18 |
| `@black_box(x)` | `x`'s type; the value of `x`, which the optimizer must assume is read and changed arbitrarily (for benchmarks) | no | 3.9 |
| `@expect_true(b)`, `@expect_false(b)` | `bool`; branch-probability hint | yes | — |
| `@prefetch(p)` | `()`; hint | no | — |
| `@clz(x)`, `@ctz(x)`, `@popcount(x)` | `u32` (`@clz(0)` and `@ctz(0)` are the bit width) | yes | — |
| `@bswap(x)` (whole bytes only), `@bitreverse(x)` | `x`'s type | yes | — |
| `@rotl(x, n)`, `@rotr(x, n)` (`n: u32`, taken modulo the width; rotates the bit pattern, also of signed `x`) | `x`'s type | yes | — |
| `@sqrt(x)`, `@fma(a, b, c)` and the IEEE operations of `std/math` | float | yes | — |

---

## 21. The core library

The core library is the part of the standard library that the language definition depends on. The contents of the other standard modules (file and network helpers, further collections, text processing, …) are outside the scope of this specification; §22 defines what may be among them.

### 21.1 The universe scope

These names are predeclared in every module, without import. The type names in the first row are reserved: no top-level declaration may use them, so in every module they denote the built-in types. Locals and parameters may not be named like any type visible where they are declared (§4.6): the reserved names above, `string`, `cstring`, `rune`, and every other type of the universe scope (`List`, `Duration`, `IoError`, …). Every other name may be hidden: a top-level declaration, a local binding or a parameter of the same name hides it for its scope (§4.6), and the rest of the program is unaffected, because the core library refers to its own names.

The universe holds the **effects** but not their **operations**, with one exception: `yield`, which every iterator performs. An operation is always reached through its effect (§12.1), so a call shows what it asks of the context: `Clock.now()`, `Alloc.current()`, `Env.args()`, `Fs.open(path, opts)`, `Out.write(bytes)`. Operations whose first parameter is a `File`, `Dir`, `Socket`, `Listener` or `Child` are also called as methods (`f.read(buf)`, `sock.close()`, §21.7). The universe also leaves out the types of `Fs`, `Net` and `Proc`, which the standard modules `std/fs`, `std/net` and `std/process` export (`fs.File`, `net.Socket`, `process.Child`), and the functions that are methods of `Instant` and `Duration` (`i.since(t0)`). A program may therefore use any of these names for its own declarations without hiding anything.

| Category | Names |
| --- | --- |
| reserved type names | `u1`…`u128`, `i1`…`i128`, `usize`, `isize`, `f16`, `f32`, `f64`, `bool`, `never`, `type`, `rawptr`, `cont` |
| types | `string`, `cstring`, `rune`, `Range`, `RangeIncl`, `Allocator`, `AllocVtable`, `Trapping`, `IoError`, `Instant`, `Duration`, `SourceLocation`, `TermSize`, `MemoryOrder`, `List` |
| effects | `Yield`, `Alloc`, `Out`, `Err`, `In`, `Clock`, `Rand`, `Fs`, `Net`, `Proc`, `Env`, `Sys`, `Test` |
| operations | `yield` only; the others are reached through their effects |
| functions | `range`, `range_incl`, `each`, `each_ptr`, `enumerate`, `reversed`, `zip`, `collect`, `count`, `nth`, `bytes`, `runes`, `empty_slice`, `new`, `make`, `make_fill`, `make_aligned`, `dupe`, `free`, `free_aligned`, `destroy`, `list`, `print`, `eprint`, `trap`, `assert`, `expect`, `expect_eq`, `ok`, and the default handlers `heap_allocator`, `system_io` and `system_output` (§19.4) |

### 21.2 Allocation

```
new          :: fn(T: type, init: T) -> ^T needs Alloc
make         :: fn(T: type, n: usize) -> []T needs Alloc where Plain(T)
make_fill    :: fn(T: type, n: usize, x: T) -> []T needs Alloc
make_aligned :: fn(T: type, n: usize, align: usize) -> []T needs Alloc where Plain(T)
free         :: fn(T: type, s: []const T) needs Alloc
free_aligned :: fn(T: type, s: []const T, align: usize) needs Alloc
destroy      :: fn(T: type, p: ^const T) needs Alloc
dupe         :: fn(T: type, s: []const T) -> []T needs Alloc
```

These functions return what they allocated: when the current allocator cannot provide it, they perform `Alloc.exhausted` (§15.2), and so does a size that overflows `usize`.

```
Trapping      :: struct { a: Allocator }                // handler Alloc for Trapping: running out traps
trapping      :: fn(a: Allocator) -> Trapping
out_of_memory :: fn(f: fn() needs Alloc) -> bool needs Alloc
```

`trapping(a)` is the handler for code with no `Alloc` handler outside it: memory comes from `a`, and running out traps (§15.2). The default handler of `main` (§19.4) is `trapping(heap_allocator())`. `out_of_memory(f)` runs `f`, with the current allocator, under a handler that ends it if it runs out: its pending `defer` and `errdefer` expressions run (§12.7.1), and the result is `true`; otherwise `false`.

`make` returns uninitialized storage (filled with `0xAA` in Debug builds), so it requires a plain-data element type; `make_fill` works for any type. `new(T: X, ---)` is allowed when `X` is plain-data (§4.4).

`free(s)` and `destroy(p)` release storage obtained from the current allocator; the slice or pointer must be exactly what was returned (§15.2). Freeing an empty slice is a no-op. Storage from `make_aligned(T, n, align)` is released with `free_aligned(s, align)`, passing the same `align`, so that the allocator gets back the alignment it allocated with.

Each of these functions also has a final parameter `site: SourceLocation = @caller_location()` (bound only by name, §11.3). Debug builds use the sites to report where a block freed through the wrong allocator was allocated and freed (§18.3).

### 21.3 Builtin methods

Builtin methods are resolved by §7.10 rule 2. `T` is a type argument.

**All integers:** `to(T)` (to an integer type: checked; to a float type: rounded), `wrap(T)`, `checked(T)`, `sat(T)`, `bits(T)`, `min(y)`, `max(y)`, `clamp(lo, hi)`, `abs()` (signed; checked like `-`), `unsigned_abs()` (the magnitude in the unsigned type of the same width; never traps), `abs_diff(y)` (unsigned result), `pow(n: u32)` (checked), and the overflow-flavored `pow_wrap`, `pow_sat`, `pow_checked`.

**All floats:** `trunc(T)`, `round(T)`, `floor(T)`, `ceil(T)`, `checked(T)`, `sat(T)` (to integer); `to(F)` (to any float type); `bits(T)`; `is_nan()`, `is_inf()`, `is_finite()`, `sign_bit()`; `min(y)`, `max(y)` (IEEE `minimumNumber`/`maximumNumber`); `abs()`, `sqrt()`.

**Pointers:** `cast(P)`, `addr()`; on `^S` and `^const S` with `using`, `downcast_unchecked(Outer)`.

**`usize`:** `to_ptr(P)`.

**Arrays and slices** (`a` of element type `T`): `len` (field-like, no parentheses), `ptr` (slices), `get(i) -> ?T`, `get_ptr(i) -> ?^T`, `first() -> ?T`, `last() -> ?T`, `cursor()`, `copy_from(src: []const T)` (lengths must be equal: checked; overlap allowed), `fill(x: T)`, `starts_with(p)`, `ends_with(p)`, `index_of(x) -> ?usize` (`Eq`), `swap(i, j)`, `sort()` (`Ord` elements), `sort_by(less: fn(a, b: ^const T) -> bool)`, `sort_by_key(key: fn(x: ^const T) -> K)` (`Ord(K)`), `min()`, `max()` (`Ord`; `?T`), `binary_search(x) -> struct { found: bool, at: usize }` (`Ord`; `at` is the first index whose element is not less than `x`), `upper_bound(x) -> usize` (`Ord`; the first index whose element is greater than `x`), `is_sorted()` (`Ord`), `is_sorted_by(less)`, `reverse()`, `rotate_left(k)` and `rotate_right(k)` (`k` at most `len`: checked), `dedup() -> usize` (`Eq`; moves the first element of each run of equal adjacent elements to the front and returns how many there are; the other elements follow, in an unspecified order), `partition(pred: fn(x: ^const T) -> bool) -> usize` (moves the elements satisfying `pred` to the front, not stably, and returns how many there are), `select_nth(n)` (`Ord`) and `select_nth_by(n, less)` (put at index `n` the element a sort would put there, no greater element before it and no smaller one after it; `n` less than `len`: checked). `stable_sort()`, `stable_sort_by(less)` and `stable_sort_by_key(key)` are the stable variants. All sorts and reorderings are in place and allocate nothing; each one leaves a permutation of the elements. If `<` (or `less`) is not a strict weak ordering on the elements — for example, floats including NaN — the result is an unspecified permutation of the input: never a trap or undefined behavior. `min`, `max`, `binary_search`, `upper_bound` and `is_sorted` likewise give an unspecified element, index or answer in that case.

**Vectors** (§5.6.2) have none of the array methods; they have `reduce_sum()`, `reduce_min()`, `reduce_max()` (in lane order, with the scalar `+`, `min` and `max`), `min(w)`, `max(w)`, `abs()`, `sqrt()`, `trunc(I)`, `round(I)`, `floor(I)`, `ceil(I)` (float lanes), `wrap(I)` (integer lanes), `sat(I)` (lane by lane, as the scalar methods), `to(F)`, `shuffle(i0, …)`, `shuffle(w, i0, …)`, on `u8` and `i8` lanes `swizzle(idx: #simd [N]u8)`, `store(dst: []T)` (checked: long enough), and on the type `load(xs: []const T)` (checked). Masks have `all()`, `any()`, `count() -> usize`, `first() -> ?usize` and `select(a, b)`.

**Math vectors** (§5.6.3) have none of the array methods; they have `dot(w)`, `cross(w)` (three elements), `norm()` (float elements), and element by element `min(w)`, `max(w)` and `abs()` (as the scalar methods).

**Strings** additionally: `cstr_len()` on `cstring`, `utf8_valid()`.

**Enums:** none; the tag is the conversion `T(e)` (§6.5) and a simple enum is made from an integer by `?E(x)` (§5.11).

**Optionals and results:** none beyond the operators of §10.

**Ranges:** `lo`, `hi` (fields), `len()`.

### 21.4 Iterators

```
range      :: fn(T: type, lo, hi: T) needs Yield(T) where Int(T)
range_incl :: fn(T: type, lo, hi: T) needs Yield(T) where Int(T)
each       :: fn(T: type, xs: []const T) needs Yield(T)
each_ptr   :: fn(T: type, xs: []T) needs Yield(^T)
enumerate  :: fn(T: type, xs: []const T) needs Yield((usize, T))
reversed   :: fn(T: type, xs: []const T) needs Yield(T)
bytes      :: fn(s: string) needs Yield(u8)
runes      :: fn(s: string) needs Yield(rune)
zip        :: fn(A, B: type, xs: []const A, ys: []const B) needs Yield((A, B))

collect    :: fn(T: type, it: fn() needs Yield(T)) -> List(T) needs Alloc
count      :: fn(T: type, it: fn() needs Yield(T)) -> usize
nth        :: fn(T: type, it: fn() needs Yield(T), n: usize) -> ?T
```

`range_incl(lo, hi)` yields `hi` without overflowing, and yields nothing if `lo > hi`. `zip` yields pairs up to the shorter length. The iterators are `#inline`. `collect`, `count` and `nth` run the iterator they are given (§13.5): `collect` gathers its values in a new list, `count` counts them, and `nth` returns the value at index `n` (from 0) and stops the iterator there, or `null`.

### 21.5 Lists

`List(T)`, the growable array, is the one container in the core library, because the language definition and the core library's conventions refer to it: `collect` returns a `List(T)` (§21.4), and every library operation that produces text or bytes of unknown length appends them to a `List(u8)` (`l.write(template, args)` formats into one, §21.6.1; §22.5). It is the type through which independent code hands over a growing sequence. Every other container — hash maps, ordered maps, queues, heaps, bit sets — is a module of the standard library (`std/collections/…`), which needs nothing from the language that a program does not have.

`List` is declared, with its functions, in the core module `core/list`. Only `List` and `list` are re-exported to the universe scope; the other functions are reached as methods, and method calls on a list resolve in that module (§7.10). Its required interface:

```
// core/list
List   :: struct(T: type) { pub using items: []T, cap: usize, alloc: Allocator }    // l.len is the length
list   :: fn(T: type) -> List(T) needs Alloc                        // captures Alloc.current()
push   :: fn(T: type, l: ^List(T), x: T) needs Alloc
extend :: fn(T: type, l: ^List(T), xs: []const T) needs Alloc
insert :: fn(T: type, l: ^List(T), i: usize, x: T) needs Alloc       // traps if i > len
reserve :: fn(T: type, l: ^List(T), extra: usize) needs Alloc         // room for `extra` more
pop    :: fn(T: type, l: ^List(T)) -> ?T
remove :: fn(T: type, l: ^List(T), i: usize) -> T                  // keeps the order
swap_remove :: fn(T: type, l: ^List(T), i: usize) -> T             // moves the last element into i
truncate :: fn(T: type, l: ^List(T), n: usize)                      // keeps the first n
clear  :: fn(T: type, l: ^List(T))
deinit :: fn(T: type, l: ^List(T))                                 // frees through l.alloc
into_slice :: fn(T: type, l: ^List(T)) -> []T needs Alloc          // hands over the storage, sized exactly
collect :: fn(T: type, l: ^List(T), it: fn() needs Yield(T)) needs Alloc   // appends what `it` yields
write  :: fn(A: type, l: ^List(u8), const template: string, args: ..A) needs Alloc  // @write into the list
allocator :: fn(T: type, l: ^const List(T)) -> Allocator           // the allocator it captured
```

The list captures `Alloc.current()` at construction and allocates from it afterwards; the functions that grow it perform `Alloc` only for `Alloc.exhausted`, when that allocator runs out (§15.2). To grow, it first asks that allocator to `resize` its block in place, then to `remap` it, and allocates a larger one and copies only if both fail. It embeds its `items` (§5.10.3): `l[i]`, `l.len`, `l[a..b]` and `for x in l` are those of the slice, and a list passes where a slice is expected. `into_slice` leaves the list empty; the slice is released with `free` under the allocator the list captured.

### 21.6 Diagnostics and output

```
trap   :: fn(msg: string = "trap", loc: SourceLocation = @caller_location()) -> never
assert :: fn(cond: bool, msg: string = "assertion failed", loc: SourceLocation = @caller_location())
expect :: fn(cond: bool, msg: string = "expectation failed", loc: SourceLocation = @caller_location()) needs Test
expect_eq :: fn(T: type, actual: T, expected: T) needs Test
ok     :: fn(E, T: type, x: E!T, loc: SourceLocation = @caller_location()) -> T needs Test
print  :: fn(A: type, const template: string, args: ..A) needs Out
eprint :: fn(A: type, const template: string, args: ..A) needs Err
```

- `trap` traps in every build mode (§18.5).
- `assert` is a checked operation: it traps on `false` in Debug and Checked builds and is removed (its argument not evaluated) in Fast builds.
- `expect(cond, msg)` performs `Test.fail` (§3.8) when `cond` is `false`, reporting `msg` (prefixed `expectation failed: ` unless it is the default) and its caller's location.
- `expect_eq(actual, expected)`, unless `actual is expected` (§7.6; `T` needs `Eq`, and `expected` is checked against `actual`'s type), writes `expected: ` and `actual: ` lines with both values through `Test.note`, then performs `Test.fail` with `expectation failed: the values differ` and its own location.
- `ok(x)` is the success value of `x`; if `x` is an error, it writes `error: ` and the error value through `Test.note` and performs `Test.fail` with its caller's location.
- `print(t, args…)` is `@write(fn(b) => Out.write(b), t, args…)`, and `eprint` likewise with `Err.write`.

#### 21.6.1 Formatting: `@write`

```
@write(sink, template, values…)
```

`sink` is a second-class function `fn(bytes: []const u8)`; `template` is a compile-time `string`: a literal, a constant, or a `string` compile-time parameter of the enclosing generic function, so that functions like `log(const template: string, args: ..A)` can forward to `print` or `@write`. After the template come the **values**, one for each placeholder, as the rest arguments of a rest parameter do (§11.2): written out, or as a single spread of a tuple or array holding them (`@write(sink, template, ..args)`). `@write` calls `sink` zero or more times with consecutive, non-empty pieces of output, allocating nothing; how the output is divided into pieces is unspecified. Effects performed by `sink` are the effects of the `@write` expression.

**Template.**

```
placeholder = '{' [index] [':' spec] '}'
index       = '0' | digit19 {digit}          (a decimal number, at most 65536, without sign or leading zeros)
```

`{}` and `{:spec}` are placeholders; `{{` and `}}` write `{` and `}`; any other use of braces is a compile error. Without indices, there must be exactly as many values as placeholders, and the *n*th placeholder writes the *n*th value: `print("{} and {}", a, b)`. A placeholder with an **index** writes the value at that zero-based position, so a value can be written several times or out of order: `print("{1}: {0} ({0:x})", n, name)`. A template numbers all its placeholders or none (mixing `{}` and `{0}` is a compile error), every index must be less than the number of values, and every value must be written by at least one placeholder (an unused value is an error, as a missing one is). Whatever the numbering, the values are evaluated exactly once, left to right, before anything is written, and each is then written as often as the template says. A tuple given as one value is written as one tuple: `print("{}", (a, b))` writes `(a, b)`. Since the template is a compile-time parameter, a mismatch is reported at the instantiating call (§16.1).

**Display rules.** Each argument is written according to its type:

| Type | Written as |
| --- | --- |
| `string` or `[]u8` as an argument itself | its bytes, unchanged (`{:d}` writes them as numbers, below) |
| integers | decimal |
| floats | the shortest decimal that reads back as the same value at the argument's type (among equally short candidates, the one nearest the exact value of the float, and on an exact tie the one whose last digit is even), without a trailing `.0`: positional notation when 10⁻⁶ ≤ \|x\| < 10²¹ (`1.5`, `-2`, `0.001`), otherwise `<digits>e<exponent>` (`1e21`, `2.5e-7`); `-0.0` is `-0`; `nan`, `inf`, `-inf` |
| `bool` | `true`, `false` |
| enums | `.Name` |
| enums with payloads | `.Name(payload)`; a tuple or struct payload's elements are written directly: `.Rect(w: 2, h: 3)` |
| structs | `Name(field: value, …)`, all fields (including private ones) in declaration order; an anonymous struct `(field: value, …)` |
| tuples | `(a, b)`; a one-element tuple `(a,)` |
| arrays, slices | `[a, b, …]`; a `string` or `[]u8` anywhere other than as an argument itself (inside an aggregate, optional or result) is written quoted with escapes |
| `?T` | the value, or `null` |
| `E!T` | the value, or `!` followed by the error |
| pointers of every kind (including `cstring`), function pointers | `0x` and the address in hexadecimal; to print a C string, slice it: `s[0..s.cstr_len()]`. A named function written as a value is a compile error (as for inference, §16.2): give it a function pointer type first |
| untagged `union`s, `cont`, `Allocator` internals | `<TypeName>` |

A string or byte slice **quoted with escapes** is written between `"` characters. `"` and `\` are written `\"` and `\\`, a newline, carriage return, tab and NUL are written `\n`, `\r`, `\t` and `\0`, and printable ASCII characters (U+0020 to U+007E) and well-formed UTF-8 sequences are written as themselves. Every other byte, including each byte of an ill-formed sequence, is written `\x` and two lowercase hexadecimal digits: the bytes `61 ff c3 a9 e2 82 0a` are written `"a\xffé\xe2\x82\n"`.

The rules are fixed and not extensible: there is no way for a type to customize its formatting. A type that wants a particular presentation provides a function that produces it (`date.iso(d, &buf)`), and the caller passes the result as a `string`.

**Format specs.** A placeholder `{:spec}` writes its argument by the display rules, changed by the spec:

```
spec  = [[fill] align] ['+'] ['#'] ['0'] [width] ['.' precision] [kind]
align = '<' | '>' | '^'          (left, right, centered: an odd leftover fill unit goes on the right)
kind  = 'd' | 'x' | 'X' | 'o' | 'b' | 'e' | 'q'
```

`fill` is one printable ASCII character other than a brace (default a space); `width` and `precision` are decimal numbers up to 65536. `{:}` is `{}`.

| Part | Applies to | Effect |
| --- | --- | --- |
| `width` | any type | pads the text to at least `width` Unicode scalar values with `fill`; numbers are aligned right and other values left unless `align` says otherwise |
| `+` | integers, floats | writes `+` before a non-negative number (not before `nan`) |
| `0` | integers, floats | pads with zeros between the sign (and base prefix) and the digits instead of `fill`; not combined with `align`; ignored for `inf` and `nan`, which are padded with spaces |
| `d` | integers | decimal, as the display form |
| `x`, `X`, `o`, `b` | integers | base 16 (lowercase or uppercase digits), 8 or 2: a `-` and the magnitude, never two's complement |
| `#` | with `x`, `X`, `o`, `b` | writes the prefix `0x`, `0o` or `0b` after the sign |
| `.precision` | floats | exactly `precision` digits after the point, correctly rounded from the exact value (ties to even): `{:.2}` of `0.125` is `0.12` |
| `q` | `string`, `[]u8`, `[]const u8` | writes the bytes quoted with escapes, as such a value is written inside an aggregate (`"a\tb\n"`, `"\x01"`); `width` and `align` apply to the quoted text; no other part but those applies |
| `e` | floats | scientific notation, `d.ddde<exponent>`: the shortest digits that read back as the value, or `precision` digits after the point when given (`{:.2e}` of `1234.5` is `1.23e3`) |

**Lists of integers.** A spec with one of the integer kinds `d`, `x`, `X`, `o` and `b` also applies to an array or slice (of any kind, §5.6) of integers: the value is written `[a, b, …]` as usual, and every part of the spec, the width and alignment included, applies to each element. This is how bytes are written as numbers, since `{}` writes a byte slice as its bytes: with `b: []u8` holding `de ad 41 42`, `{:d}` writes `[222, 173, 65, 66]`, `{:02x}` writes `[de, ad, 41, 42]` and `{:#04x}` writes `[0xde, 0xad, 0x41, 0x42]`.

A spec that does not apply to its argument's type is a compile error at the placeholder; for an argument whose type is a type parameter, and for a template given as a compile-time parameter, it is reported at the instantiating call (§16.1). An untyped integer literal formatted with a precision or `e` has type `f64`.

```
print("{:<10}|{:>6}|{:6.2}\n", name, count, ratio);        // Ada       |    12|  0.83
print("{:08.3} {:+} {:#06x} {:b}\n", -3.14159, 5, 255, 5)  // -003.142 +5 0x00ff 101
```

```
print("hello, world\n");
print("{} scored {} ({})\n", player.name, score, rank);    // Ada scored 1200 (.Gold)
print("{}\n", pos)                                           // Vec2(x: 1.5, y: -2)
```

### 21.7 Core types and ambient effect signatures

```
IoError :: enum {
    NotFound, PermissionDenied, AlreadyExists, WouldBlock, Interrupted,
    BrokenPipe, ConnectionReset, InvalidInput, UnexpectedEof, NoSpace, ConnectionRefused,
    TimedOut,                                   // a send or receive outlived its timeout
    Unsupported,                                // the system does not offer the operation (§3.7.2)
    Other(i32),                                 // OS error code
}
Instant  :: struct { pub ns: u64 }              // monotonic, since an unspecified epoch
Duration :: struct { pub ns: u64 }
// methods: i.since(earlier) -> Duration (checked: not earlier than `earlier`), i.after(d) -> Instant,
// d.plus(d2), d.minus(d2) (checked), d.to_ms() -> u64 (whole milliseconds);
// std/time constructs them: time.ns(n), time.us(n), time.ms(n), time.secs(n) -> Duration (n: u64; checked)
SourceLocation :: struct { pub file: string, pub line, column: u32, pub function: string }
TermSize :: struct { pub columns, rows: u32 }    // character cells; both 0 if the terminal does not say

Out   :: effect { write: fn(bytes: []const u8), terminal: fn() -> ?TermSize = null }
Err   :: effect { write: fn(bytes: []const u8), terminal: fn() -> ?TermSize = null }
In    :: effect { read: fn(buf: []u8) -> IoError!usize, terminal: fn() -> ?TermSize = null }  // read: 0 at end of input
Clock :: effect { now: fn() -> Instant, wall: fn() -> i64, sleep: fn(d: Duration) }
Rand  :: effect { fill: fn(buf: []u8) }
Env   :: effect {
    args: fn() -> []const string,
    var:  fn(name: string) -> ?string,
    exit: esc(code: u8) -> never,
}
```

`terminal` tells whether a standard stream is an interactive terminal, and its size: the default handlers give `null` for a stream redirected to a file, a pipe or nothing, and a handler that captures or redirects a stream (a test handler, a `std/io` buffer or file) leaves the clause out, so that output to it is never taken for a terminal. A program uses it to choose plain output for other programs and files (no colors, no progress bars, no prompts) and to fit lines to the terminal's width. On Windows, the default `Out` and `Err` handlers also turn on the console's processing of escape sequences (ECMA-48) when `terminal` first finds a console.

`Clock.wall` gives Unix time in nanoseconds. `Fs`, `Net` and `Proc` are declared by the core library with operations for files, directories, sockets and child processes whose exact set is outside the scope of this specification; the language requires only that they exist, report failures as `IoError`, and have the default and test handlers of §12.9. The reference core library's `Fs` is:

```
File :: struct { pub handle: i64 }               // handles: a number whose meaning is the issuing handler's
Dir  :: struct { pub handle: i64 }
OpenOptions :: struct { pub read: bool = true, pub write, append, create, truncate, exclusive: bool = false }
FileKind :: enum { File, Dir, Symlink, Other }
FileInfo :: struct { pub size: u64, pub kind: FileKind, pub modified: i64, pub mode: u32 }   // Unix nanoseconds; POSIX permission bits
DirEntry :: struct { pub len: usize, pub kind: FileKind }                    // a name's length, and what it is
SeekFrom :: enum { Start, Current, End }
Fs :: effect {
    open: fn(path: string, opts: OpenOptions) -> IoError!File,
    close: fn(f: File),
    read: fn(f: File, buf: []u8) -> IoError!usize,              // 0 at the end of the file
    write: fn(f: File, bytes: []const u8) -> IoError!usize,     // may write fewer bytes
    seek: fn(f: File, offset: i64, from: SeekFrom) -> IoError!u64,
    stat: fn(path: string) -> IoError!FileInfo,
    remove, make_dir, remove_dir: fn(path: string) -> IoError!(),
    rename: fn(from, to: string) -> IoError!(),
    open_dir: fn(path: string) -> IoError!Dir,
    next_entry: fn(d: Dir, buf: []u8) -> IoError!?DirEntry,    // a name into buf (never . or ..); null after the last
    close_dir: fn(d: Dir),
    lstat: fn(path: string) -> IoError!FileInfo,                // does not follow a final symlink
    truncate: fn(f: File, size: u64) -> IoError!(),
    sync: fn(f: File) -> IoError!(),                            // flushes the file to the device
    cwd: fn(buf: []u8) -> IoError!usize,                        // the working directory into buf; InvalidInput if too small
    canonical: fn(path: string, buf: []u8) -> IoError!usize,    // the absolute path, symlinks, `.` and `..` resolved, into buf; InvalidInput if too small
    read_link: fn(path: string, buf: []u8) -> IoError!usize,    // a symlink's target into buf; InvalidInput if too small or not a link
    symlink: fn(target, path: string) -> IoError!(),            // creates `path`, a symlink to `target`
    set_mode: fn(path: string, mode: u32) -> IoError!(),        // the permission bits (chmod)
    set_modified: fn(path: string, ns: i64) -> IoError!(),      // the modification time, in Unix nanoseconds
}
```

and its `Net` (TCP) is:

```
Socket   :: struct { pub handle: i64 }          // handles
Listener :: struct { pub handle: i64 }
Shutdown :: enum { Read, Write, Both }
Net :: effect {
    connect: fn(host: string, port: u16) -> IoError!Socket,
    listen: fn(host: string, port: u16) -> IoError!Listener,    // port 0: any free port
    local_port: fn(l: Listener) -> IoError!u16,
    accept: fn(l: Listener) -> IoError!Socket,
    send: fn(s: Socket, bytes: []const u8) -> IoError!usize,      // may send fewer bytes
    recv: fn(s: Socket, buf: []u8) -> IoError!usize,              // 0 once the peer has closed
    close: fn(s: Socket),
    close_listener: fn(l: Listener),
    shutdown: fn(s: Socket, how: Shutdown) -> IoError!(),
    set_timeouts: fn(s: Socket, recv, send: ?Duration) -> IoError!(),  // null: wait forever; a call that times out gives TimedOut
    peer: fn(s: Socket, buf: []u8) -> IoError!usize,                   // "host:port" into buf; InvalidInput if too small
}
```

and its `Proc` (child processes) is:

```
Child :: struct { pub handle: i64 }              // a started child process
Stdio :: enum { Inherit, Null, Pipe }          // what a child's standard stream is connected to
Stream :: enum { Stdout, Stderr }
SpawnOptions :: struct {
    pub stdin, stdout, stderr: Stdio = .Inherit,
    pub dir: ?string = null,                    // the child's working directory; null: ours
    pub env: []const string = empty_slice(string),  // changes to the environment, in order: "NAME=value" sets, "NAME" removes
    pub clear_env: bool = false,                // the changes apply to an empty environment instead of ours
    pub group: bool = false,                    // the child leads a process group of its own (a job object on Windows)
    pub program: ?string = null,                // the file to run; null: argv[0]. Then argv[0] is only the name the child sees
}
Chunk :: struct { pub from: Stream, pub len: usize }
ExitStatus :: enum { Exited(u32), Signaled(i32) }   // its exit code, or the signal that ended it
Proc :: effect {
    spawn: fn(argv: []const string, opts: SpawnOptions) -> IoError!Child,  // the program (`program`, else argv[0]) without a separator is looked up in PATH
    write: fn(c: Child, bytes: []const u8) -> IoError!usize,    // to a piped stdin; may write fewer bytes
    close_in: fn(c: Child),                                      // the child sees the end of its input
    read: fn(c: Child, buf: []u8) -> IoError!?Chunk,             // from whichever piped output has data; null once all have ended
    wait: fn(c: Child) -> IoError!ExitStatus,                    // closes our ends of its pipes, waits, releases the child
    try_wait: fn(c: Child) -> IoError!?ExitStatus,               // null while the child runs; a status releases it as `wait` does
    kill: fn(c: Child) -> IoError!(),                            // ends it at once; it must still be waited for
}
```

A `File`, `Dir`, `Socket`, `Listener` or `Child` is a number: its meaning belongs to the handler that issued it, so a handler written in Gamma (a virtual file system, a fake network) creates handles with `File(handle: 7)` and reads them back with `f.handle`. The system handlers' handles are operating-system descriptors or table indexes, so building one by hand and passing it to the system handler is like passing an arbitrary integer to C.

`FileInfo.mode` holds the POSIX permission bits (`0o755`); on Windows it is `0o444` for a file with the read-only attribute and `0o666` otherwise. `canonical` fails like `stat` for a path that does not exist. `read_link` gives the target as stored, so it may be relative; on Windows it reads symbolic links and junctions, and `symlink` makes a link to a directory when `target` (relative to the link) is one, with separators turned into backslashes. `set_mode` on Windows looks only at the owner-write bit (`0o200`), which clears or sets the read-only attribute. `set_modified` follows a final symlink, like `stat`, and leaves the access time alone. On WASI `canonical`, `read_link`, `symlink` and `set_mode` and `set_modified` fail with `Unsupported`.

`Proc.try_wait` returns `null` while the child runs and its status once it has ended, releasing it as `wait` does (a child that returned a status cannot be waited for again). With `program` set, `spawn` runs that file (searched for in `PATH` when it has no separator) and `argv[0]` is only the name the child sees, as the first argument of `execv(path, argv)`.

`Proc.kill` ends a child started with `group` together with every process it started that is still in its group, such as a program that a build tool runs; otherwise it ends the child alone.

`Proc.read` waits on the child's piped output streams together, so a child that fills one while the parent reads the other cannot deadlock them. A program that never imports `std/process` and never performs `Proc` pays nothing for it.

Operations whose first parameter is a `File`, `Dir`, `Socket`, `Listener` or `Child` are called as methods (`f.read(buf)`, `sock.close()`, `child.write(bytes)`), by §7.10 rule 3. Where one effect has an operation of the same job for two handle types, the second carries the type in its name (`close_dir`, `close_listener`), since operation names within an effect are distinct (§12.1). `Env.args()` is the program's command line, starting with the name the program was started by (C's `argv[0]`; the source path when an implementation runs a source file directly), so the first argument after it is `Env.args()[1]`; the test handler gives an empty slice. `Env.exit`'s default handler unwinds to `main` (running `defer`s) and exits with the code. A thread started with `std/thread` gets `Env` from `thread.defaults` too: `args` and `var` answer as in `main`, and `exit` ends the thread body (running its `defer`s) and then the whole process with the code, without unwinding the frames of other threads.

---

## 22. The standard library: scope and admission

The core library (§21) is what the language needs. The rest of the standard library is the set of `std/…` modules shipped with every implementation. Its purpose is that a newcomer can **build a first real program in any of a fixed set of domains with nothing but the standard library**: a command-line tool, a data converter, a small web service, a simulation, a rendered image. This section says what may be in it. Generosity is bounded by construction: the library serves a closed list of domains (§22.2), each with a fixed set of *starter programs* that say how deep it goes, and a domain stops growing once its starter programs can be written (§22.3). The section is normative for the reference library and for anything proposed to join it; the contents of the modules themselves are documented with the library, not here.

### 22.1 Two tiers

| Tier | Where | Admission |
| --- | --- | --- |
| **Core** | the universe scope (§21.1), and builtin methods (§21.3) | Only what the language definition refers to (ambient effects, allocation, `for` sources, `print`, the test runner), and methods of builtin types, which can live nowhere else (§7.10 rule 3). Adding to the core needs a change to this specification. |
| **Standard** | `std/<area>` modules, imported by path | The rules of §22.2–§22.6. |

Everything else belongs in packages (§3.1). A package can depend on the standard library; the standard library never depends on a package.

### 22.2 The domains

Every standard module belongs to exactly one of the domains below. Each domain has a **scope** (what its modules are about), **starter programs** (the programs a newcomer must be able to write with the standard library alone; they fix the domain's depth) and a **ceiling** (where packages take over, however popular the request). The modules listed are those of the reference library; *planned* marks areas the domain's starter programs need and the reference library does not have yet.

| Domain | Scope and areas | Starter programs | Ceiling |
| --- | --- | --- | --- |
| **1. Text** | strings, Unicode, formatting, patterns: `str`, `ascii`, `text`, `fmt`, `regex` | a word-frequency counter over files; a search tool that finds and highlights the matches of a regular expression; a report that prints aligned, padded columns | regular expressions with guaranteed linear-time matching (no backreferences or lookaround); no locale-dependent collation or formatting, templating engines or full-text search |
| **2. Data formats** | reading and writing data with a published definition: `json`, `csv`, `toml`, `encoding`, `bytes`, `hash`, `uuid`, `compress` | a converter from CSV to JSON; a program configured by a TOML file with defaults; a tool that computes and verifies file checksums; a reader of a gzip-compressed log | one named standard per format: JSON (RFC 8259), CSV (RFC 4180), TOML 1.0, RFC 4648 encodings, DEFLATE, zlib and gzip (RFC 1950–1952); no YAML, XML, schema validation, binary serialization frameworks or archive formats |
| **3. Numbers** | numerics beyond the core: `math`, `complex`, `random`, `stats`, `big` | summary statistics (mean, median, deviation, percentiles) of a column of numbers; a Monte Carlo estimate with its confidence interval; exact arithmetic on integers too large for `u128` (the factorial of 1000) | no matrices or linear algebra beyond math vectors (§5.6.3), FFT, symbolic algebra, arbitrary-precision floats or units of measure |
| **4. Collections and memory** | containers and allocators: `collections`, `arena`, `fixed_buffer` | shortest paths in a weighted graph; a task scheduler driven by a priority queue; an in-memory index answering ordered range queries | one implementation per abstract structure; no concurrent or lock-free containers, persistent collections or caches with eviction policies |
| **5. System** | the operating system and the machine: `fs`, `path`, `io`, `process`, `time`, `log`, `glob`, `c` | a tool that finds the files matching a glob pattern and totals their sizes; a program that runs a command, captures its output and reports its exit status; a timestamped log of events and their durations | no file-system watching, service management, user and group databases or memory-mapped files |
| **6. Command-line tools** | the terminal user's side of a program: `cli`, `term` | a tool with subcommands, flags and a generated `--help`; output with colors and emphasis that turns itself off when it should (a pipe, `NO_COLOR`); an interactive program that asks questions and validates the answers | text styles (ANSI SGR) and basic cursor and screen control only; no line editing or history, full-screen widgets, layout or mouse input |
| **7. Network and web** | sockets and the web's plain-text protocols: `net`, `url`, `http` | a JSON API server; a client that fetches a resource over HTTP and decodes its JSON; a line-based TCP chat server | URLs (RFC 3986) and HTTP/1.1 (RFC 9110, RFC 9112) over TCP, without TLS (§22.6); no HTTP/2 or HTTP/3, WebSocket, routing or middleware frameworks, cookies and sessions, or mail |
| **8. Concurrency** | running work at the same time: `thread`, `fiber` | a program that processes files in parallel on worker threads; a producer-consumer pipeline over channels; a generator that streams values lazily | no runtime beyond `std/fiber`'s scheduler, actor frameworks or distributed computing |
| **9. Images** | pixels in memory and on disk: `image` | a renderer of a fractal to an image file; a plotter that draws a data series as a line chart; a tool that loads an image, converts it (grayscale, scaling) and saves it | one RGBA pixel buffer with filled and outlined lines, rectangles and circles; the PNG and Netpbm formats; no text rendering, windows, GPU access, other formats (JPEG, GIF, WebP), vector graphics or color management |

**Bounds.** The list of domains, each domain's starter programs and its ceiling change only through a change to this specification, which must argue the addition against §22.6 and the rationale below. A domain holds at most ten areas (top-level `std/<area>` names; an area's submodules count with it). A starter program is described in a sentence, is a program a newcomer writes in their first week, and its reference implementation (§22.3) fits in about two hundred lines.

### 22.3 Completeness

Each starter program has a **reference implementation** among the example programs shipped with the library, written with the standard library alone and built and run by the implementation's test suite. A domain is **complete** when all its starter programs have one.

- While a domain is incomplete, its modules may be admitted on either route of §22.4. Once it is complete, only the foundation route remains open to it: the domain is finished, and further growth needs the evidence that route asks for.
- A module admitted on the starter route must be used by at least one reference implementation. If a revision of the starter programs leaves it unused and it meets no foundation reason, it is deprecated (§22.5, *Stability*).
- The reference implementations double as the library's tutorial: they are what a newcomer reads first.

### 22.4 What earns a place

A module, or a function or type added to one, enters by **one of two routes** and meets **every requirement**.

**The foundation route** admits what any domain needs, at any time. It needs at least one reason:

1. **Common need.** Programs in several unrelated domains need it, and each would otherwise write the same code. The evidence is real programs: the same helper written independently in at least two programs from different domains, not a guess about what might be useful.
2. **Hard to get right.** A short, natural implementation is subtly wrong: correctly rounded float parsing, unbiased random ranges, calendar arithmetic, UTF-8 and Unicode segmentation, endian codecs, path joining. One tested implementation beats many plausible ones.
3. **Shared vocabulary.** Independent libraries must agree on the type to interoperate: `Duration`, a date, an error type, a byte reader. Only the type and the operations needed to use it are admitted on this ground.
4. **The platform boundary.** It reaches the operating system (files, sockets, processes, threads, time, the environment). Such code goes through the ambient effects (§12.9), so programs stay portable and testable with the test handlers; only modules whose purpose is to cross the boundary (`std/thread`, `std/c`) may require `Sys`.

**The starter route** admits what a starter program of an incomplete domain needs (§22.3), within that domain's ceiling. The need is concrete: without it, the starter program's reference implementation would be longer than a page of its own code for the missing part, or would have to get right something §22.4 reason 2 names as hard. A module admitted this way serves the common case of its subject completely rather than all of it: what it leaves out is documented, and input beyond it is an error, never a wrong answer.

Requirements:

1. **Settled design.** The interface follows the external standard where there is one (an RFC, ISO 8601, a Unicode annex, a FIPS publication, the PNG specification), else the dominant convention, chosen once and documented. A format with dialects is supported in one named dialect, with options only for what its standard leaves open (CSV's delimiter). A policy that reasonable programs choose differently (an output style, when to use color) is the caller's: the module offers the mechanism and, at most, one documented default that the caller can bypass.
2. **The language's rules, unbent.** No hidden allocation: a function that allocates performs `Alloc` or takes an `Allocator`, and text or bytes are produced into a caller-supplied buffer or a `List` (§22.5). I/O goes through effects. Failure is a result, never a trap, unless the caller broke a documented precondition. Nothing requires a mechanism the language deliberately lacks (traits, run-time reflection, macros, overloading; the compile-time introspection of a type's shape, such as `@variants`, is part of the language); a module that would need one is not admitted until the language has it.
3. **Not a second way.** It does not duplicate a core facility or another module, and it is not an alias that only saves keystrokes. A function that is a composition of two or three existing calls is admitted only on reason 1 with strong evidence (it appears in most programs of its domain) or on reason 2.
4. **Bounded size and cost.** A module has one concern and a surface that its reference documentation can describe in a page. Nothing is paid by programs that do not import it: no global state, no initialization at start-up, no effect on the core.
5. **Quality.** It is written in Gamma (foreign code only behind `std/c`-style boundaries), documented in the library reference, covered by tests that run in the interpreter and through the C back end, and conforms to its external standard where it has one.

### 22.5 Conventions

Modules follow the core library's conventions, so that learning one teaches the rest:

- **Names.** A module is named by its subject as a noun (`std/time`, `std/path`), never `util` or `misc`. Functions are named by what they produce or do; a function and its allocating variant differ by a documented suffix or module, not by overloading.
- **Text and bytes out.** An operation that produces text or bytes has a form writing into a caller-supplied buffer (returning the used part, trapping only on a documented size precondition) or appending to a `List(u8)`; a form that allocates its result performs `Alloc` and returns a `[]u8`, released with `free`. Running out of memory is `Alloc.exhausted` (§15.2), never a variant of a module's error union.
- **Text in.** Parsers take a `string` and return `E!T` with an error enum whose variants carry the position of the problem.
- **Containers** capture the current allocator at construction and allocate from it afterwards, as `List` does (§21.5); their growing functions perform `Alloc` for `Alloc.exhausted`. A function that grows a container it owns without performing `Alloc` installs `trapping(c.allocator())` around the growth.
- **Sequences** are produced by iterators (`Yield`, §13) rather than by returning allocated arrays, unless the caller asks for a collection.
- **Effects.** A replaceable service (logging, randomness, time) is an effect or a handler of an ambient effect, so callers and tests can substitute it with `with`. A module that talks to the world (a client or a server) does so through the ambient effects, so its programs run against the test handlers too.
- **Stability.** A released public name changes only through `#deprecated` (§20.2) for at least one release before removal.

### 22.6 Outside the standard library

These belong in packages, whatever their popularity: cryptography and TLS, databases (engines and drivers), graphical user interfaces and windowing, audio and video, application protocols other than HTTP/1.1, image formats other than those of domain 9, serialization and compression formats other than those of domain 2, bindings to particular C libraries, and frameworks (web, test, logging, game) beyond the minimal service of §22.5. Each domain's ceiling (§22.2) draws the same line within its subject.

*Cryptography* here means whatever needs dedicated security maintenance: ciphers, message authentication codes and other keyed constructions, signatures, key exchange, key derivation, password hashing, and the protocols built on them (TLS). Fixed, unkeyed digests and checksums of published standards, used to detect corruption and to identify content (CRC-32, Adler-32, SHA-256), are not excluded: they have one settled definition, no parameters to choose wrongly, and a test-vector suite that leaves nothing to interpretation, so they are admitted on reason 2 (§22.4). A digest in the library carries no promise beyond its standard; whether it suits a security purpose is the caller's decision.

*Rationale.* A standard library has two failure modes. Kept to the minimum, it leaves every newcomer to find, judge and combine packages before their first useful program, and the ecosystem grows several incompatible answers to each beginner's question. Grown by request, it becomes a second language to learn and a maintenance burden that slows the first. Gamma takes the generous side, and bounds it with a measure that is finite and checkable rather than a judgment that erodes: the domains say where the library goes, the starter programs say how far, the reference implementations show when it has arrived, and the ceilings name the areas that grow without bound. After that the library grows only on the foundation route's evidence. The requirements keep everything that is admitted consistent with the language.

---

## 23. Errors and diagnostics

§22 says what earns a place in the standard library; this chapter says what earns being an error, and what the report of one must do. It is normative for rules added to this specification and for the diagnostics of every implementation.

### 23.1 Three kinds of error

| Kind | Used when | Who must act |
| --- | --- | --- |
| **Compile error** (§1.3) | the program text breaks a rule of this specification | the programmer, before the program runs |
| **Trap** (§18.5) | the program breaks a precondition it was responsible for: a checked operation fails (§18.2), or `trap` is called | the programmer: a trap is a bug, and is not handled |
| **Error value** (§10) | an operation fails for a reason the program cannot rule out beforehand: input, the environment, resources | the caller, through the result's type |

A mistake is classified by the earliest point at which it can be known. If the text alone shows it, it is a compile error; if it depends on values the program controls, it is a precondition, checked at run time and trapping; if it depends on the world outside the program, it is an error value. So a library function returns an error value for bad input, and traps only when a caller broke a documented precondition (§22.4).

### 23.2 What is a compile error

Every compile error is stated by a rule of this specification. A rule makes text a compile error only when all of these hold:

1. **The text has no meaning, or more than one.** It breaks the grammar, a typing, effect or scoping rule, or it could be read two ways that readers confuse (mixing `and` with `or`, chained comparisons, §7.3). Gamma rejects what it would otherwise have to guess at (§C.5).
2. **It is decided locally.** The rule is checked from the declaration and the signatures it uses (§C.6), without whole-program analysis, heuristics or a limit an implementation picks, so every implementation rejects the same programs. Where a bound is unavoidable, this specification states it (§23.5).
3. **It rejects only what it is meant to.** No correct program falls under the rule by accident, and every program it rejects has a form the rules accept that says what was meant.

Code that is well-formed but suspicious — a variable that is never read, a comparison whose result is always the same, an unneeded import, a construct that has a simpler form — is not an error. Rejecting it would reject correct programs (code being written, generated code, a deliberate choice), and where suspicious ends depends on taste. Such findings are warnings of tools that report on code on request (`#allow`, §20.2), which a project may enforce or not.

An implementation adds no compile errors of its own and makes none optional: a program this specification accepts compiles in every conforming implementation, on every target that supports the facilities it uses and within the limits of §23.5, and a program it rejects compiles in none. Compiling a program reports errors, and warnings only for uses of `#deprecated` declarations (§20.2). A limitation of the implementation or the host (a facility the target lacks, a resource exhausted) is reported as such, not as a mistake in the program.

### 23.3 What a diagnostic reports

A compile error is reported by a diagnostic, written for the programmer in the terms of the program:

1. **Where.** Its location is the smallest piece of text that breaks the rule: the operator, the argument, the name, not the whole expression. Further locations the explanation needs (the parameter an argument does not fit, the earlier declaration of a name) are attached to it.
2. **What.** One sentence naming the rule broken, in terms of the program: the names, types and effects involved, and what was expected where it differs from what was found. A rule that a reader may not know is cited by its section.
3. **How to fix it, when the rule decides.** When the rule leaves one way to write what was meant (`is` for `==`, `Fs.open` for a bare `open`, `_ = f()` for an ignored result), the diagnostic says it, and tools may apply it. When there are several, it may name each. When the intent cannot be known, it says nothing rather than guess.
4. **Each mistake once.** An implementation continues after an error so that independent errors are reported together, but does not report what follows only from an earlier error (uses of a declaration that failed, a type unknown because of an error), and reports a mistake in a generic body once, not per instantiation.
5. **The same every time.** The same program gives the same diagnostics, in the same order, on every run and host.

### 23.4 What a diagnostic does not do

A diagnostic explains the program in terms of Gamma. Its suggestions come from the program (its declarations, the names in scope, the expected type, the import that would make a name resolve) and from this specification (the rule broken and the alternative it states). Nothing else is consulted:

- **Other languages.** Their notation is recognized only where this specification replaced a widespread notation and names the replacement: `==`, `!=`, `&&` and `||` (§2.6), `!` as negation (§10.2), `=` as a comparison (§C.5), octal by leading zero (§2.5.1), integer limits written in another case (`u8.MAX`) or as members of a type that has none (`usize.max`, §5.2), and a postfix `?` on a result (§10.3). Any other foreign syntax gets the diagnostic the text earns as Gamma.
- **Characters.** A character that is not part of the language is reported by its code point (§2.1). A diagnostic does not say what it looks like (a Greek question mark for `;`, a typographic quote, a non-breaking space): the code point identifies it, and what it resembles depends on the font.

*Rationale.* Guesses from outside the language need tables that are never complete (every look-alike character, every other language's syntax), must be maintained forever, and mislead when they guess wrong. The rules of this specification are finite, and a diagnostic that rests on one can be checked against it.

### 23.5 Limits

Compiling needs memory and time, so some sizes have bounds. Each is a minimum that every implementation supports; a program beyond one may be rejected, and the diagnostic then says which limit it exceeds, not that the program is wrong.

| Quantity | At least |
| --- | --- |
| Nesting of brackets, blocks, sequences and other syntax | 64 levels |
| Postfix operations applied in a row to one operand (`a.b.c(…)[i]!…`) | 100 000 |
| Magnitude of the exponent of a float literal (§2.5.2) | 100 000 |
| Steps of one compile-time evaluation (§17.3) | 10⁷, or `#fuel(n)` |
| Depth of generic instantiations requesting each other (§16.7) | 64 |
| Generic instantiations in one program | 100 000 |

Symbol names that an implementation's runtime uses are also a limit of the implementation (§19.4); the reference implementation's all begin with `gm_` followed by a lowercase letter.

One bound is a rule rather than a limit, since the target's address space decides it: the size of a type is at most the largest value of `isize` (§5.1), and a type larger than that is a compile error.

---

## Appendix A. Grammar

This grammar is normative. Notation is that of §1.2. Terminals in `'quotes'`. Newlines are whitespace (§2.8): every separator appears in the grammar as `';'` or `','`. Lexical productions are in §2. The quoted words `'needs'`, `'handler'`, `'foreign'`, `'where'`, `'on'`, `'const'`, `'test'` and `'bench'` are contextual keywords (§2.4): identifiers except where the grammar uses them. `ATTR` is an attribute name and `INTRINSIC` an intrinsic name (§2.7); each is one token, `#` or `@` and the identifier together, so `'#global'` is the attribute name `global`. Where the grammar is ambiguous, the disambiguation rules listed in §A.7 apply. Every comma-separated list in braces or parentheses may end with a `,`, and the `;` or `,` after an element that begins with a block-like form may be left out (§A.7, rule 8), so short bodies fit on one line: `handler Log { log(l, m) => {} }`.

### A.1 Files and declarations

```
file          = { top_decl }                                    // no separators (§2.8)

top_decl      = { attribute } [ visibility ] binding
              | 'when' expr top_block { 'else' 'when' expr top_block } [ 'else' top_block ]
              | handler_decl
              | 'test' STRING block
              | 'bench' STRING block
              | intrinsic_call                                  // @static_assert(...)
top_block     = '{' { top_decl } '}'

binding       = IDENT '::' expr                                 // immutable
              | IDENT ':' type ':' expr                         // immutable, typed
              | IDENT '.' IDENT '::' fn_lit                     // top level only: §3.4
              | IDENT ':' type '=' expr                         // mutable: only inside functions, or with #global
              | IDENT ':=' expr                                 // mutable: only inside functions
              | pattern ( '::' | ':=' ) expr                    // destructuring (§4.5) or a binding condition (§8.2)
              | pattern ':' type ( ':' | '=' ) expr
              | pattern ':=' expr 'else' expr                   // §4.5; the pattern is refutable
visibility    = 'pub' [ '(' 'package' ')' ]                    // `package` is an identifier here

attribute     = ATTR [ '(' [ expr % ',' ] ')' ]
```

The `expr` of a binding extends over level 10 and tighter (§7.3): a binding stops at `;`, `,`, a closing bracket, and, for a binding condition, the `and` that joins condition parts (§A.7, rule 2).

### A.2 Types

Types are expressions (§5); this production lists the type-forming syntax.

```
type          = prefix_type [ '!' type ]                        // E!T, right-assoc; E not '?' prefix_type (§5.13)
prefix_type   = '?' prefix_type
              | '^' [ 'const' ] prefix_type
              | '[' ']' [ 'const' ] prefix_type
              | '[' '^' ']' [ 'const' ] prefix_type
              | '[' expr ']' prefix_type                        // [N]T; [E]T when expr names a simple enum (§5.6.1)
              | '#simd' '[' expr ']' prefix_type                // a vector (§5.6.2)
              | '#vec' '[' expr ']' prefix_type                 // a math vector (§5.6.3)
              | '#soa' '[' [ expr ] ']' [ 'const' ] prefix_type   // stored by field (§5.6.4)
              | '[' '_' ']' prefix_type                         // only in array constructors
              | { attribute } '^' fn_type                       // #callconv (§19.2)
              | fn_type
              | tuple_type
              | struct_lit | enum_lit | union_lit | effect_lit
              | 'cont' '(' type ')'
              | postfix_expr                                    // names, m.T, G(args)
fn_type       = 'fn' '(' [ fn_type_param % ',' ] ')' [ '->' type ] [ needs ]
fn_type_param = [ IDENT { ',' IDENT } ':' ] type | '...'                       // '...' only in foreign
tuple_type    = '(' ')' | '(' type ',' ')' | '(' type ',' type { ',' type } [ ',' ] ')'
needs         = 'needs' effect_set | 'needs' 'not'               // 'needs not': foreign functions only (§19.2)
effect_set    = effect_ref { '+' effect_ref }                   // also an effect-set argument (§16.6)
effect_ref    = postfix_expr                                    // Log, Yield(T), m.Net, Sched(Out), Io, E

struct_lit    = { attribute } 'struct' [ '(' param_list ')' ] [ where_clause ] '{' [ field % ',' [ ',' ] ] '}'
union_lit     = { attribute } 'union' [ '(' param_list ')' ] '{' [ field % ',' [ ',' ] ] '}'   // untagged (§5.11.1)
field         = { attribute } [ visibility ] [ 'using' ] IDENT { ',' IDENT } ':' type [ '=' expr ]
              | 'when' expr '{' [ field % ',' [ ',' ] ] '}' [ 'else' '{' [ field % ',' [ ',' ] ] '}' ]
enum_lit      = { attribute } 'enum' [ '(' param_list ')' ] [ type ] [ where_clause ]
                '{' [ variant % ',' [ ',' ] ] '}'                // [ type ]: the tag type (§5.11)
variant       = IDENT [ '(' payload ')' ] [ '=' expr ]
              | '..' type
              | 'when' expr '{' [ variant % ',' [ ',' ] ] '}' [ 'else' '{' [ variant % ',' [ ',' ] ] '}' ]
payload       = type % ','                                      // one type, or a tuple of them
              | ( IDENT { ',' IDENT } ':' type ) % ','            // an anonymous struct
effect_lit    = 'effect' [ '(' param_list ')' ] '{' [ op_decl % ',' [ ',' ] ] '}'
op_decl       = IDENT ':' ( 'fn' | 'esc' | 'ctl' ) '(' [ param_list ] ')' [ '->' type ] [ '=' expr ]
where_clause  = 'where' ( IDENT '(' type ')' ) % ','
```

In the parameter lists of `struct`, `enum`, `union` and `effect` literals and of generic handler declarations every parameter is compile-time, so parameters are declared with `:` alone; `const` is not allowed there. A field or payload group `a, b: T` declares several names of one type: the names of a group end at its `:`.

### A.3 Functions and handlers

```
fn_lit        = 'fn' '(' [ param_list ] ')' [ '->' type ] [ needs ] [ where_clause ] fn_body
fn_body       = block | '=>' expr
param_list    = param % ','
param         = [ 'const' ] IDENT { ',' IDENT } [ ':' [ '..' ] type ] [ '=' expr ]  // 'const' compile-time (§16.5); ': ..' rest (§11.2)

handler_lit   = 'handler' effect_ref '{' [ clause % ',' [ ',' ] ] '}'
handler_decl  = 'handler' [ '(' param_list ')' ] effect_ref 'for' type [ 'needs' effect_set ] '{' [ clause % ',' [ ',' ] ] '}'
clause        = IDENT '(' [ IDENT % ',' ] ')' '=>' seq

foreign_block = 'foreign' STRING '{' { foreign_member } '}'       // no separators (§2.8)
foreign_member= { attribute } IDENT '::' fn_type
              | { attribute } '#global' IDENT ':' type
import_expr   = 'import' STRING
```

### A.4 Sequences and blocks

```
seq           = expr { ';' expr }                               // right-assoc (§8.1)
block         = '{' [ seq [ ';' ] ] '}'
expr          = { attribute } binding                           // §20.2 rejects attributes that do not apply
              | logic_expr assign_op logic_expr                 // left: a place, a parenthesized list of places, or `_` (§4.7)
              | ( 'defer' | 'errdefer' ) expr
              | when_expr
              | logic_expr
when_expr     = 'when' expr block [ 'else' ( block | when_expr ) ]
assign_op     = '=' | '+=' | '-=' | '*=' | '/=' | '%=' | '<<=' | '>>=' | '&=' | '|=' | '~='
              | '+%=' | '-%=' | '*%=' | '<<%=' | '+|=' | '-|=' | '*|=' | '<<|='
label         = IDENT ':'
while_expr    = 'while' cond body
for_expr      = 'for' pattern { ',' pattern } 'in' expr body
body          = block | '=>' expr                              // §8.3
cond          = cond_part { 'and' cond_part }
              | '(' seq ';' cond_part { 'and' cond_part } ')'    // a condition sequence (§8.2)
cond_part     = pattern ':=' logic_expr | logic_expr
```

`expr` is level 11 of §7.3 and `seq` level 12. The elements a sequence may hold are expressions of every kind; bindings, assignments, `defer` and `when` have type `()` (§8.1).

### A.5 Expressions

Precedence levels are those of §7.3 / Appendix B; the productions from `logic_expr` down to `postfix_expr` correspond to levels 10 down to 1.

```
logic_expr    = not_expr { 'and' logic_rhs }
              | not_expr 'or' logic_rhs { 'or' logic_rhs }      // one kind per chain, through capture bodies (§7.8)
logic_rhs     = not_expr
              | IDENT '=>' expr                                  // a capture (§10.4)
              | case_block | block                              // (§10.4)
case_block    = '{' arm % ',' [ ',' ] '}'
not_expr      = 'not' not_expr | cmp_expr
cmp_expr      = range_expr [ cmp_op ( range_expr | is_pattern ) ]
cmp_op        = 'is' [ 'not' ] | [ 'not' ] 'in' | '<' | '<=' | '>' | '>='
range_expr    = bit_expr [ ( '..' | '..=' ) bit_expr ]
bit_expr      = shift_expr { '&' shift_expr } | shift_expr '|' shift_expr { '|' shift_expr }
              | shift_expr '~' shift_expr { '~' shift_expr }
shift_expr    = add_expr [ shift_op add_expr ]                    // operands may not be unparenthesized level 3/4
add_expr      = mul_expr { add_op mul_expr }
mul_expr      = prefix_expr { mul_op prefix_expr }
shift_op      = '<<' | '>>' | '<<%' | '<<|' | '<<?'
add_op        = '+' | '-' | '+%' | '-%' | '+|' | '-|' | '+?' | '-?'
mul_op        = '*' | '/' | '%' | '*%' | '*|' | '*?'
prefix_expr   = ( '-' | '~' | '&' | '!' | 'try' ) prefix_expr
              | postfix_expr
postfix_expr  = primary { postfix }                               // no postfix after a block-like primary (rule 8)
postfix       = '?' | '!' | '^'
              | '(' [ arg % ',' [ ',' ] ] ')'
              | '[' expr ']'
              | '[' [ expr ] ( '..' | '..=' ) [ expr ] ']'
              | '.' IDENT | '.' INT
arg           = seq | IDENT ':' seq | '..' expr                   // a name is never `_` (§11.3)
primary       = literal | IDENT | '_' | '---' | 'null' | 'true' | 'false'
              | '(' seq ')' | tuple_expr
              | '.' IDENT                                         // variant, type from context
              | type_only                                          // ?T, ^T, []T, [N]T, fn types, struct/enum/union/effect literals
              | fn_lit | handler_lit | import_expr | foreign_block
              | if_expr | match_expr | block
              | [ label ] ( while_expr | for_expr | with_expr )    // for is an expression, §13.2
              | intrinsic_call
              | jump_expr
jump_expr     = 'return' [ expr ] | 'break' [ IDENT ] [ expr ] | 'continue' [ IDENT ]
              | 'resume' '(' expr [ ',' expr ] ')'                // all have type never
tuple_expr    = '(' ')' | '(' arg ',' ')' | '(' arg ',' arg { ',' arg } [ ',' ] ')'
              | '(' IDENT ':' seq ')'                             // all named or all unnamed after spreads (§5.9)
if_expr       = 'if' cond body { 'else' 'if' cond body } [ 'else' ( block | IDENT '=>' expr | expr ) ]
match_expr    = 'match' expr '{' [ arm % ',' [ ',' ] ] '}'
arm           = pattern { '=>' pattern } [ 'where' expr ] '=>' seq
with_expr     = 'with' with_item { ',' with_item } [ 'on' expr ] body
with_item     = [ effect_set ':' ] expr
intrinsic_call= INTRINSIC [ '(' [ arg % ',' [ ',' ] ] ')' ]
is_pattern    = pattern                                            // binding-free; §7.6
```

### A.6 Patterns

```
pattern       = pattern_atom { '?' | '!' }                       // p? present, p! success (§9.3)
pattern_atom  = '_' | IDENT | 'null'
              | [ '-' ] literal
              | literal_bound ( '..' | '..=' ) literal_bound
              | '!' pattern
              | '.' IDENT [ '(' pattern_args ')' ]
              | postfix_expr '.' IDENT [ '(' pattern_args ')' ]    // Shape.Circle(r), m.CONST (§9.2)
              | postfix_expr '(' field_pat % ',' ')'               // struct pattern
              | '(' pattern_args ')'                               // one pattern without ',' is grouping
pattern_args  = pattern % ',' [ ',' ] | field_pat % ',' [ ',' ]
field_pat     = IDENT ':' pattern | IDENT
literal_bound = [ '-' ] literal | postfix_expr '.' IDENT           // qualified constant
```

### A.7 Disambiguation rules

1. **Elements beginning with an identifier.** `IDENT ':'` followed by `for`, `while` or `with` is a label, in a sequence element and in an item of a parenthesized list alike: `(l: for x in xs { … })` is a labeled loop, not a named element. `IDENT ':'` followed by anything else begins a typed binding. Otherwise an element is parsed as an expression, and if `:=`, `::`, `:` or an assignment operator follows it at the same bracket depth, what was parsed is reinterpreted as a pattern (for a binding) or a place (for an assignment); a parenthesized list before `=` is a list of places, before `:=` or `::` a list pattern (§4.5, §4.7).
2. **Conditions.** In `cond_part`, the parser first tries `pattern ':='`; if no `:=` follows at the same nesting depth, the part is an expression. In a condition, an `and` at the condition's own depth always joins two parts, so the initializer of a binding condition that uses `and` is parenthesized: `if v? := (a and b) { … }`.
3. **`!` after an operand.** In a type position (after `:` in a binding, parameter or field, after `->`, inside a function type, after `needs`), `!` is always the error-union operator. In an expression position, a `!` directly after an operand is ambiguous between the postfix unwrap `x!` and the error-union type `E!T`. If the token after the `!` can begin a type, the parser attempts to parse a type there; if that succeeds, it produces a single node `Bang(lhs, rhs)`, and otherwise the postfix unwrap `lhs!`. Name resolution decides a `Bang`: if `lhs` denotes a type it is `E!T`; otherwise it is `lhs!` followed by the postfix operators of `rhs`, whose leading parenthesized part is reinterpreted as an argument list (so `x!(a)` calls the unwrapped value). An attempted type parse fails on `x![i]` and `x!.f`, so those simply unwrap and continue. When the rhs is a type but `lhs` is a value (`x!?u8`), resolution reports an error. A `?` after an operand is always the postfix unwrap, since `?` begins a type only as a prefix.
4. **`{` after a head.** In the heads of `if`, `while`, `for … in`, `match`, `with` and `when`, the first `{` at the head's own bracket depth always begins the body. Any construct containing a `{` — a struct, enum, union, effect or handler literal, a function literal with a block body, a block, a case block, or an `if`, `match`, `with` or `for` expression — must be parenthesized when it appears in such a head. (Construction uses `( )`, so this rarely matters.) Likewise, in such a head `IDENT '=>'` after `or` or `and` is not a capture: the `=>` begins the body, so `while a or b => step()` repeats `step()`, and a capture there is parenthesized: `if (x or e => d) > 0 { … }`.
5. **`fn` types vs literals.** In an expression position, `fn(...)` followed by `{`, `=>`, or `-> T {` / `-> T =>` (after an optional effect set and `where` clause) is a literal; otherwise it is a type.
6. **After `or`, `and` and `else`.** See §7.3. In particular, a `{` after `or` or `and` begins a case block if its first element is a pattern followed by `=>` or `where`, and a block otherwise.
7. **`..` in arguments** is spread (§11.4). Ranges with missing bounds exist only inside index brackets.
8. **Block-like elements.** An element of a sequence, or an item of a comma-separated list, that begins with `if`, `match`, `while`, `for` or `with` (or a label before one), with `when`, with `defer` or `errdefer` directly followed by `{`, or with a block `{`, ends at the `}` that closes that form; the `;` or `,` after it may be left out, and no operator or postfix continues it. So may the `,` after a match arm, case or handler clause whose body is such an element. Elsewhere, a block, an `if`, `match`, `while`, `for` or `with` used as an operand takes no postfix operators: `{ … }.x` is an error, and `(if c => a else b).x` is written with parentheses (§2.8, §8.1). So it is with a `struct`, `enum` or `union` literal in an expression, which ends at its `}` too: a conversion, construction or variant of one is written `(struct { a: i32 })(a: 1)`, `[2](struct { a: i32 })(…)` and `(enum { A, B }).A`, never `struct { a: i32 }(a: 1)`.
9. **`is` right operand.** The right operand of `is`/`is not` is parsed as an expression; if it contains `_` or a variant name without its required payload, it is reinterpreted as a binding-free pattern (§7.6).
10. **Arms.** In a match arm or a case, after each `=>` the parser tries a pattern followed by `=>` or `where`; if one is found, it is another alternative of the arm, and otherwise what follows is the arm's body (§8.6).
11. **Labels in `break` and `continue`.** In `break IDENT …` and `continue IDENT`, the identifier is a label if a `while`, `for` or `with` carrying that label lexically encloses the expression (labels are visible inside handler literal clauses written within the labeled construct, but not inside function literals or nested functions). Otherwise, for `break`, the identifier begins the value operand. `break` and `return` take an operand exactly when the next token can begin an expression.
12. **Type prefixes before a call.** A prefix type operator (`?`, `^`, `^const`, `[]`, `[N]`, `[_]`, `[^]`, with or without `const`) applies to the postfix expression that follows it, including calls: `?List(u8)` is `?(List(u8))`. If name resolution finds that the final call of that operand is not the application of a generic type (it is a construction or conversion, so it produces a value, not a type), the call is instead applied to the whole prefixed type: `?i32(5)` is `(?i32)(5)` and `[3]u8(1, 2, 3)` is `([3]u8)(1, 2, 3)`. Postfix operations after such a construction apply to the constructed value: `[3]u8(1, 2, 3)[0]` is `(([3]u8)(1, 2, 3))[0]`.
13. **Top-level declarations** follow one another without separators. A declaration ends where its initializer cannot continue: no declaration begins with a token that can continue an expression (an identifier, `#`, `@`, `pub`, `when`, `handler`, `test` and `bench` cannot follow an operand).

---

## Appendix B. Reference tables

### B.1 Operator precedence, tightest first

| Level | Operators | Associativity | Notes |
| --- | --- | --- | --- |
| 1 | `x?` `x!` `x^` `f(…)` `a[i]` `a[i..j]` `.name` `.0` | left | postfix; `x?` unwraps an optional, `x!` a result |
| 2 | `-x` `~x` `&x` `!e` `try x` | prefix | `!e` makes an error value |
| 3 | `*` `/` `%` `*%` `*\|` `*?` | left | `/` and `%` have no flavors |
| 4 | `+` `-` `+%` `+\|` `+?` `-%` `-\|` `-?` | left | |
| 5 | `<<` `>>` `<<%` `<<\|` `<<?` | none | not mixable with levels 3–4 without parentheses |
| 6 | `&` `\|` `~` | left | one operator kind per chain; binary `~` is XOR |
| 7 | `..` `..=` | none | |
| 8 | `is` `is not` `in` `not in` `<` `<=` `>` `>=` | none | never chain |
| 9 | `not` | prefix | |
| 10 | `and` `or`, with captures `x or e => y`, `x and v => y` and case blocks | left | one operator kind per chain: mixing requires parentheses; `try x or y` unparenthesized is an error |
| 11 | `p := e`, `p :: e`, `p: T = e`, `p: T : e`, `p := e else d`, `=` and compound assignment | none | type `()` |
| 12 | `a; b` | right | sequence |

`,` separates list items and is not an operator. A body after `=>` and the operand of `return` or `break` extend to the next `;`, `,`, `else` or closing bracket.

Type operators: prefix `?`, `^`, `^const`, `[]`, `[]const`, `[N]`, `[^]`, `[^]const` apply to the whole type that follows; infix `!` is right-associative and looser than all of them.

### B.2 Sigils

| Sigil | Story | Forms |
| --- | --- | --- |
| `?` | maybe absent; insists it is not | `?T`, `x?`, the pattern `p?`, `+?` |
| `!` | may have failed; insists it did not | `E!T`, `!e`, `x!`, the patterns `p!` and `!p` |
| `^` | pointer | `^T`, `^const T`, `[^]T`, `^fn`, `x^` |
| `:` | naming | `x: T`, `x := e`, `x :: e`, `x: T : e`, `label:` |
| `=>` | maps to | expression bodies, `if c =>`, match arms and their alternatives, handler clauses, captures `or e =>` and `and v =>` |
| `;` / `,` | then / and also | the sequence `a; b`; the items of a list |
| `..` | span, splice | ranges `a..b`, slicing `a[i..]`, spread `f(..t)`, rest parameters `args: ..A` |
| `@` / `#` | intrinsic / attribute | `@size_of(T)`, `#packed` |
| `---` | don't care | uninitialized plain data |

### B.3 Keywords

**Reserved (32):** `and` `break` `continue` `ctl` `defer` `effect` `else` `enum` `errdefer` `esc` `false` `fn` `for` `if` `import` `in` `is` `match` `not` `null` `or` `pub` `resume` `return` `struct` `true` `try` `union` `using` `when` `while` `with`.

**Contextual:** `const` (after `^`, `[]`, `[^]`), `on` (in `with`), `where` (after a signature or type parameters, and after a match arm's pattern), `needs` (after a signature's parameters or result type), `handler` (before an effect reference), `foreign` (before a string literal), `test` and `bench` (top-level). `type` and `cont` are predeclared, reserved type names.

### B.4 Build modes

| Build | Optimized | Checks | Extras |
| --- | --- | --- | --- |
| Debug | no | all | poisoning, allocation tags, fiber guard pages, leak-checking tests |
| Checked (the usual release mode) | yes | all | — |
| Safe (optional) | yes | all, and every memory access | traps on use after free, out-of-bounds and invalid pointers (§18.7) |
| Fast | yes | none (except integer division) | — |

---

## Appendix C. Design rationale

This appendix is non-normative. It derives the design from the thesis and the principles of §1 — **P1** data is bytes you can lay out, **P2** cost is visible where it is paid, **P3** context is an effect, **P4** mistakes are rejected, not interpreted, **P5** every rule is local, and the tie-breaker *one feature per job* — and lists, under the principle they would violate, the main alternatives Gamma rejects.

### C.1 The thesis: everything a function depends on is in its signature

A Gamma signature `fn(path: string) -> LoadError!Config needs Alloc + Fs` says what the function takes, how it can fail, and what it asks of its context. C says the first and leaves the rest to globals, `errno`, conventions and comments. Each part of the signature has one job:

| What a function depends on | Where it is written | In C |
| --- | --- | --- |
| its inputs | parameters, copied as values (§11.2) | parameters |
| whether a result may be absent | `?T` (§10) | a null pointer, a sentinel |
| how it can fail, for its caller to decide | `E!T` (§10) | a return code and `errno` |
| the context it uses | the effect set `needs …` (§12) | globals, callbacks with `void *`, `setjmp` |

**Results versus effects.** Failure could be an effect too, and Gamma deliberately does not make it one. The rule is: *if the nearest caller is the right one to decide, return a result; if whoever installed the context is, perform an `esc` operation.* A parse error or a missing file is the caller's business, so it is data (P1) in the return type (P2) and costs a branch, as an error code does in C. Abort this request, exit the process (`Env.exit`), fail this test (`Test.fail`, §3.8), stop this iteration (`yield`, §13) are decisions made far up the stack, so they are `esc` operations, whose cost — the exit-flag protocol of Appendix D — the signature shows. `try` and lifting (§10.5, §10.6) make results cheap to propagate, so neither mechanism is stretched to do the other's job.

### C.2 P1 — Data is bytes you can lay out

- **C layout by default** for structs, unions and pointers; `?^T` is a nullable C pointer (§5.10.4, §5.12). Enums, optionals of non-pointers, slices and tuples stay out of foreign signatures, where their layouts would be a promise to C (§19.1).
- **Values copy bitwise and own nothing.** There are no destructors, move semantics or copy constructors (§15.4); cleanup is explicit, structured by `defer` and `errdefer` (§8.8). Ownership tracking would make Gamma a different language; Debug builds tag allocations, poison freed memory and detect leaks instead (§18.3).
- **Vectors are arrays with lane-wise operators** (§5.6.2). Their layout is fixed (the array of the lanes, aligned to its size), so they are plain data like any array. They are the way to apply an operator to many values in one instruction; ordinary arrays have no arithmetic, since `+` on an array of any length would be a loop (P2). Lane comparisons are methods that give masks, so `is` keeps its one meaning (C.5).
- **Math vectors are arrays with element-wise operators** (§5.6.3): the layout of `[N]T`, so they belong in C structs and buffers, and at most four elements, so an operator is at most four scalar operations. They differ from vectors in what they promise: a vector promises one instruction and an alignment, a math vector a C layout. Both follow the same operator rules.
- **Structure-of-arrays is a layout of arrays and slices** (§5.6.4): one array per field, the layout of the parallel arrays a C program would declare. Indexing gives the element by value and fields of elements as places, so no element needs an address it does not have.
- **Arbitrary-width integers** (`u1` … `u128`, as C23's `_BitInt` up to the widths machines compute with) make protocol fields and bit manipulation exact, with storage rules that keep them addressable; packing is opt-in through `#bits` structs, whose layout is fully specified, unlike C bitfields (§5.2, §5.10.5).
- **`---` only for plain data.** Reading uninitialized integers gives an unspecified value, never UB; types with invariants (`bool`, enums, pointers) must be initialized, so forgetting to cannot create an invalid value (§4.4, §5.19).
- **One-shot continuations on caller-provided stacks.** Multi-shot continuations would copy stacks and break pointers into them. One-shot ones allocate nothing and keep every pointer valid (§14). This is also where the effects of Gamma stop: it covers exactly the one-shot uses of algebraic effects — generators, async I/O and schedulers, early exit, dependency injection — and leaves out the multi-shot ones, such as backtracking by re-running a continuation.
- **Threads follow the C11 memory model**, with atomics as intrinsics (§19.6). Existing knowledge and tools apply unchanged.

### C.3 P2 — Cost is visible where it is paid

- **No hidden allocation.** No construct allocates (§15.3). The current allocator comes from the `Alloc` effect; long-lived structures capture their allocator when constructed, so memory is freed through the allocator that produced it (§15.2).
- **No hidden calls.** An operator never calls user code, so `a + b` costs what it looks like it costs; there is no operator overloading. `is` and `in` are the operators whose cost grows with the data: `is` compares slices by content, so that `name is "admin"` means what it says (§7.6), and `x in xs` scans an array or slice (§7.7). Both are loops over values, never user code, and both are words, which mark logic rather than a machine operation (C.5). No sigil operator hides a loop: arithmetic applies to scalars, vectors and math vectors, each a fixed number of operations, never to arrays (§7.4.6, §7.4.7).
- **The kind of an effect operation is its cost** (§12.2): `fn` operations always return (a call), `esc` operations may exit (a return-flag check), `ctl` operations may suspend (a stack switch). Programs pay only for the kind they use, and `with … on stack` makes the program provide the stack a suspension needs (§14.1).
- **No hidden conversions.** Lossless widening happens only at coercion sites and on the right of a compound assignment; `T(x)` converts only when lossless for every value of the source *type*; lossy conversions are named methods (`to`, `wrap`, `trunc`, `round`, `checked`, `sat`, `bits`, §6). The one implicit conversion between two distinct nominal types is error lifting (§10.6): a `try` or `return` wraps an error in the one variant of the function's error union that carries it. It is allowed because it is decided at the site, by one unambiguous variant, and is a compile error when ambiguous.
- **Second-class closures.** `fn(…)` values capture by reference, cost no allocation, and can be passed down but never stored or returned; `^fn(…)` is a plain code pointer, first-class and C-compatible (§11.6, §11.7). Between them they cover callbacks and stored function pointers without closures that allocate or dangle.
- **Mutation of an argument is visible at the call** (§7.2). A read-only argument may be a temporary, or an array passed for a `[]const T` — the compiler adapts it, since nothing can change — but a mutable one must be a named mutable place written explicitly (`a[..]`, `&x`). The array rule is not special to calls: an array stands for a `[]const T` wherever a value is coerced, held like a local until the end of its block (§15.1), so a list of flags in a struct field needs no variable of its own. The one exception is the receiver of a method call, which is the subject of the call: `names.push(x)` visibly acts on `names`.
- **Rest parameters, not varargs** (§11.2). `print("{} of {}", n, total)` takes a typed, counted tuple; nothing is allocated and nothing is unchecked. The same `..` that spreads a tuple into arguments collects arguments into one.
- **One rule for checks.** Checks are the one cost Gamma inserts by default, and all of them are listed in §18.2. Every run-time check traps in Debug, Checked and Safe builds and is removed in Fast builds; nothing in the source opts out. Integer division by zero always traps, since hardware does anyway (§18.1).

### C.4 P3 — Context is an effect

- **Why effects at all.** C programs express allocation policy, logging, I/O, iteration, early exit and coroutines with globals, callback-plus-`void *` pairs, `setjmp` and hand-written state machines. Effects express all six with one mechanism that the type system tracks and that tests can replace (§12).
- **`Sys` marks the edge of the model.** Foreign calls, globals, volatile memory and threads all perform `Sys`, which cannot be handled; a function without it has no hidden state (§12.10). This is what makes **compile-time evaluation** an ordinary call of a function whose effect set is empty (§17), and **test handlers** sound (§12.9). It is not purity: such functions may still write through pointers they are given.
- **Iteration is an effect.** `for` is a `with` that installs a handler for `Yield` (§13.2); ranges, slices and user iterators are one mechanism, and there is no iterator protocol. Cursors (§13.4) are ordinary methods that `while` uses; `for` knows only `Yield`.
- **Testing is an effect.** A test fails by performing `Test.fail`, an `esc` operation, so a helper that checks something on a test's behalf says so in its signature (`needs Test`), and a failure unwinds the test, running its `defer`s (§3.8).
- **Calls show the context they use.** An operation lives in its effect's namespace and is called through it (§12.1): `Clock.now()`, `Log.log(.Warn, msg)`, `Fs.open(path, opts)` say at the call that they reach into the context, names like `now`, `read` and `exit` stay free, and two effects can both have a `write`. Only `yield` is also a bare name, because every iterator performs it. Operations on a handle (`f.read(buf)`, `sock.close()`) are methods, found by the lookup that finds every method (§7.10).
- **A clause never handles its own performs.** Clauses run in the context outside their handler (§12.5). This makes an iterator written as a loop over another iterator correct, and makes nested handlers for the same effect compose predictably.
- **Exits are explicit control flow.** An `esc` clause leaves by `break` (the `with` is an expression, so this can carry a value), and the frames in between run their `defer`s (§12.7). There are no exceptions, unwinding tables or `setjmp`.
- **Structured lifetime for fibers.** A `with … on` cannot complete while any fiber it created is suspended; an exit that crosses it cancels the remaining fibers first (§14.4). Continuations are first-class so schedulers can queue them, with one-shot use checked at run time where it cannot be checked statically. Fibers start from a function pointer and an argument, never from a second-class closure, since a fiber can outlive the frame that would have created the closure (§14.6).
- **Effect polymorphism, in two forms.** Higher-order functions are polymorphic in their callbacks' effects through second-class parameters: a callback's effects are handled where it was written, except those its parameter type lists, which the callee handles (§11.6), so `retry(3, fn() => Net.send(c, p))` needs no annotation. Stored function pointers are polymorphic through effect-set parameters (`E: effects`, §16.6), fixed per instantiation like type parameters. What Gamma rejects is effect variables in the types of run-time *values*, which would need a run-time representation of effect rows. **Named effect sets** (§12.3) keep long sets readable without adding anything to the type system: `needs Io` is only an abbreviation.
- **Generic effect instances must be distinguishable** when checked once (§16.6), so `needs Yield(T) + Yield(U)` is rejected: which handler a `yield` reaches must not depend on the instantiation (P5).

### C.5 P4 — Mistakes are rejected, not interpreted

- **Equality is the word `is`.** `=` is only assignment, so `if x = 0` cannot be written. Words describe logic (`and`, `or`, `not`, `is`, `in`), sigils describe shapes: `?` maybe absent, `!` may have failed, `^` a pointer, each telling one story across types, operators and unwrapping (§B.2). Freeing `!` from "not" lets it mean "failed" everywhere, and `?` and `!` each unwrap only their own type (§10.3). `and` and `or` say "if it succeeded, go on" and "if it failed, try this", for a `bool` as for an optional or a result, and they never turn one kind into another (§7.8); the comparison words always give `bool`, so vectors compare lanes with methods (`v.lanes_eq(w)`) and `is` on vectors compares them whole (§5.6.2).
- **Precedence errors instead of precedence rules.** Mixing `and` with `or`, different bitwise operators, or shifts with arithmetic requires parentheses; comparisons do not chain (§7.3). These are the precedences programmers most often misremember; Gamma rejects the ambiguous text rather than choosing a meaning for it. Binary `~` is exclusive-or, since `^` is the pointer sigil and pointers are far more common than XOR.
- **No null by default.** Every pointer kind is non-null; `?^T` is nullable and costs nothing extra. Optionals and results mirror each other and wrap implicitly, so success paths read like plain code (§10).
- **Enums are tagged unions, and matches are exhaustive** (§8.6). Integers become enums only through the conversion `?E(x)`, which checks, because values arriving from C or the network may be out of range. A table indexed by an enum is `[E]T`, built by naming every variant, so it cannot miss an entry or list one against the wrong variant, and indexing it cannot go out of range (§5.6.1).
- **Arithmetic is never undefined.** Overflow without a check gives an unspecified value, so an optimizer cannot use overflow to delete a program's own safety checks; undefined behavior is confined to a closed list of memory and concurrency errors that cannot be checked cheaply (§18.4). The overflow flavors are spelled by the sigil story: `+%` wraps, `+|` saturates, `+?` gives an optional; their method forms follow the conversions, where `wrap`, `sat` and `checked` name the flavors and the plain name is checked (`x.to(T)`, `x.wrap(T)`, `x.checked(T)`; `x.pow(n)`, `x.pow_checked(n)`).
- **Literals are typed by inference, not defaults.** `count := 0` takes its type from how `count` is used, and a literal that does not fit its type is an error, not a wrap (§6.1). Only a literal that nothing constrains falls back: to `usize` if it counts or positions something (a range bound, a length, an index, a shift amount), otherwise `i32` or `f64`.
- **A dead pointer is rejected where its death is certain.** Using a value after a `free` or a scope end that it certainly points into is a compile error (§15.6). The rule follows one body and the core functions' signatures and needs no annotations; it does not try to prove the rest safe, which is what Safe builds are for (§18.7).
- **`usize` is not `u64`.** Code correct on a 64-bit target must not silently break on a 32-bit one (§5.1).
- **Ignored results must be discarded explicitly** (`_ = f()`), so an unhandled error is always visible in the source (§7.14).
- **Struct construction is by name only**, so reordering fields can never silently change a constructor's meaning (§7.11).
- **No octal-by-leading-zero, no implicit string concatenation, no fallthrough, no truthiness.** Each is a classic C bug with no compensating benefit.
- **Separators are written, not inferred.** Newlines are whitespace; `;` sequences and `,` lists (§2.8). No rule depends on where a line breaks, so a long expression can be broken anywhere, and a line that begins with `.`, `-` or `(` never silently joins or splits a statement.

### C.6 P5 — Every rule is local

Generic code is ordinary code with compile-time parameters, **checked once** where it is written and monomorphized (§16.1). Constraints are a closed set (`Eq`, `Ord`, `Num`, `Int`, `Neg`, `Float`, `Plain`) that describe which built-in operators a body may use, and each is named for what it grants: `Neg` grants unary `-`, so it covers the signed integers and the floats.

**Inference never depends on reading order or on positions** (§16.2). A compile-time parameter that another parameter's type mentions is inferred, or written by name; it is never bound by position, so a reader can tell which argument binds which parameter without counting. Function literals are matched after the other arguments, so writing them first or last does not change what a call means.

**`T(x)` is legal by type, never by value** (§6.5), and `@hash`, `is` and formatting are derived from a type's structure, which nothing can override and nothing needs to resolve (§7.6, §16.8, §21.6). Compile-time introspection of a type's *shape* (`@size_of`, `@variants`, `@type_name`) is part of this structural derivation; open run-time reflection is not part of the language.

**Gamma has no user-defined traits, interfaces or typeclasses.** Traits combine five jobs:

| Job | In Gamma |
| --- | --- |
| Bounding a generic body | closed constraints, plus function parameters |
| Implementation fixed per type, called directly | compile-time parameters of functions and types (a hash map's `hash` and `eq`, §16.4) |
| Implementation chosen at run time | a struct with a vtable of `^fn` (as `Allocator`), or an enum |
| Implementation supplied by context | effects and handlers |
| Implementation found **implicitly** and **composed** (`Hash` for `(A, B)` from `Hash` for `A` and `B`) | deliberately absent |

The first four already exist, each with its cost and its code visible where it is used. The fifth is the part that makes a trait system: coherence and orphan rules, overlap resolution, associated types, conditional implementations, and — in a language with effects — either fixed effect sets on trait methods or effect variables in value types. It is the largest and least predictable component of the languages that have it, and it means a reader cannot tell from `m.put(k, v)` which code runs. What implicit composition is usually *for* is covered structurally instead: hashing (§16.8), ordering by key tuples (`xs.sort_by_key(fn(p) => (p.last, p.first))`; structs are not ordered, since their field order records layout, not priority), and printing (§21.6.1). What remains costs one explicit argument, such as a constant struct of operations for generic arithmetic over user-defined number types (§16.9).

**Handler declarations are the one place a type supplies an implementation** (§12.6): `with x` installs the handlers declared for `x`'s type. This is type-directed, and it is admitted because it is confined: it happens only at a `with`, a syntactically marked site; it is resolved against one value's static type; it is never composed from other declarations; and declarations may not overlap, so finding a value's handlers is a lookup, never a choice between candidates. A declaration lives in the module of the effect or of the type, as methods live in the type's module (§7.10).

### C.7 One feature per job

- **`::` names everything, `T(...)` makes everything.** A reader learns three patterns and then reads declarations, construction and control flow uniformly (§3.4, §7.11). `T(…)` on a struct, enum variant, tuple or array always constructs, and a spread takes a value apart for it (`B(..a)`, `[N]T(..x)`); only a scalar type converts.
- **`or` and `and` are the conditionals of values**, `if` and `match` the conditionals of code: a fallback `x or d`, a chain `x and y`, a capture `x or e => …`, a case block `x or { … }` (§10.4). `else` belongs to `if`, and to a pattern binding `P := e else d`, which leaves when the pattern does not match (§4.5).
- **`;` sequences and `,` lists**, everywhere: a function body, a parenthesized expression and a condition are sequences; arguments, fields, variants, operations, clauses and arms are lists (§2.8).
- **`..` means "span or splice"**: ranges and slicing, spreading arguments, rest parameters.
- **`{ }` holds code or members**: blocks, and the bodies of `struct`, `enum`, `union`, `effect` and handler literals — never a list of names. An effect set is a sum after `needs` (`needs Alloc + Out`), so a signature never ends in a brace pair next to its body (§11.1).
- **One mechanism for context** (effects), **one for failure the caller decides** (results), **one for iteration** (`Yield`), **one for generics** (compile-time parameters).
- **The standard library obeys the same rules** (§22): no hidden allocation, I/O through effects, nothing that needs a mechanism the language lacks.

### C.8 Alternatives considered and rejected

| Alternative | Violates | Reason |
| --- | --- | --- |
| User-defined traits / interfaces / typeclasses | P5 | implicit, global resolution (C.6) |
| Operator overloading | P2 | operators would hide calls and costs |
| Move semantics, destructors or a `#no_copy` marker | P1 | an ownership system; Debug tagging catches the double frees it would prevent, and the certain ones are compile errors (§15.6) |
| Borrow checking, or lifetimes in pointer types | P1, P5 | rejects correct programs to prove incorrect ones absent, and asks for annotations; §15.6 rejects only what is certainly wrong, Safe builds catch the rest (§18.7) |
| Compile errors that depend on the build mode (a stricter Safe mode) | §23.2 | a program would compile in one mode and not another; every mode accepts the same programs |
| Inferring which calls free or move memory from their bodies | P5 | a body's change would break its callers; §15.6 knows only the core functions' signatures |
| Lexicographic ordering of structs | P4 | field order records layout, not priority; order key tuples instead |
| Bitwise equality for floats (to find NaN keys) | one feature per job | two notions of equality is worse than one documented caveat |
| A default literal type without inference | P4 | `i := 0; while i < xs.len` would fail or wrap |
| `T(x)` succeeding when the *value* is provably in range | P5 | legality would depend on the compiler's analysis |
| Binding inferred type arguments by position | P5 | which argument binds which parameter would depend on counting them |
| Case-sensitive grammar (`.lower` a member and `.Upper` a variant, so that `x and .name` could call a method on the success) | P4 | would make naming conventions part of the grammar; `x and v => v.name` names the value instead |
| Significant newlines | P4 | made the meaning of a line depend on the one before it, with exceptions for lines that obviously continue; `;` and `,` say it instead (§2.8) |
| A postfix `?` that propagates, or `?.` that chains | one feature per job | `try` propagates and `and` chains, on optionals and results alike; `x?` keeps one meaning, the unwrap of an optional (§10.3) |
| Separating effects with `,` like constraints, or constraints with `+` like effects | one feature per job | they are different things. An effect set is one value, a union that can be named (`Io :: Fs + Alloc`) and passed as one argument (`Sched(Out + Clock)`), where a comma would start the next argument. A `where` clause is a list of separate predicates on different types, like a parameter list, and there is nothing to name or pass (§12.3, §16.3) |
| Effect variables in the types of run-time values | P2 | needs a run-time representation of effect rows; second-class callbacks and effect-set parameters cover the uses (C.4) |
| Multi-shot continuations | P1 | require copying stacks; break pointers into them |
| Exceptions | P3, P2 | `esc` exits and results cover early exit and failure, visibly (C.1) |
| C-style variadic functions | P2, P4 | untyped and unchecked; rest parameters are typed tuples |
| Implicit allocation for closures | P2 | second-class closures need none |
| Macros | one feature per job | compile-time evaluation of ordinary functions covers tables and constants; `when` covers configuration |
| Effect operations as bare names (in the universe scope, or as top-level names of their module) | P3 | a bare `now()` or `log(msg)` hides that it reaches into the context, and operations of different effects could not share a name |
| Field reflection (`@fields(T)`) | one feature per job, P5 | a field list without the fields' types drives no code, and with them it needs loops whose variable is a type: a compile-time sublanguage (§17). Equality, hashing and printing are derived from structure already (C.6); serialization is code a program writes for its types. The one job reflection would do that ordinary code cannot, storing a struct by field, is `#soa` (§5.6.4) |
| Growable structure-of-arrays containers, or `#soa` of chunks (AoSoA) in the language | one feature per job | a container is generic library code over `#soa []T` slices, which need no fields (`make` and `free` are the only allocation the layout needs, §5.6.4); a chunked layout is `[K]#soa [N]S` |
| Addressable elements of a `#soa` | P1 | no `S` exists in memory: `&a[i]` would need a gather into a temporary that writes back, a hidden copy |
| Target-specific SIMD types and intrinsics | P1, P5 | their layouts and meanings differ by target; `#simd [N]T` has one layout and one meaning everywhere (§5.6.2), and anything beyond it is reached through foreign C or `@asm` (§19) |
| Integer division of vector lanes | P2 | no target has the instruction, so `/` would hide a loop |
| Elementwise arithmetic on arrays | P2, one feature per job | `+` would hide a loop of any length; vectors do the job in one instruction (§5.6.2), math vectors for two to four numbers (§5.6.3), loops do the rest |
| `is` on vectors giving a mask | P4 | a word would mean two things depending on the type; lane comparisons are named methods |
| Integers wider than 128 bits | P2 | arithmetic on them is a loop over words behind an operator; a library type makes those calls visible |
| Re-evaluating an iterator argument's arguments on each run | P2 | they would run an unknown number of times with nothing at the call to say so; they are evaluated once, as for `for` (§13.5) |
| Fibers that migrate between threads (a `Send`-like rule) | P1, P5 | values own nothing, so no rule on types can tell whether the memory a fiber reaches is shared with its old thread; and its handlers live on that thread (§14.9). Threads exchange data explicitly (§19.6) |
| Matrix types with a `*` that multiplies them | P2, P4 | `*` would be a matrix product on matrices and an element-wise product on math vectors; an `M×N` product costs `M·N·K` multiplications behind one sigil; storage order and the algorithms of inversion are policies. A library type built on math vectors (§5.6.3) states them |
| Quaternion types | admission (§1) | no word asks for them, and nothing they would replace is broken; `p / q` would have to choose between `p·q⁻¹` and `q⁻¹·p`. A library type over `#vec [4]T` serves them |
| A scalar added to a math vector (`v + 1`) | P4 | adding a number to every element is not an operation of the vector space; `*` and `/` by a scalar are. |
| Complex numbers with operators and imaginary literals (`3 + 4j`) | P2, C.3 | operators never call library code, so a built-in complex type would be a core struct with a privilege no library type has (as `in` would be, C.8); `std/complex` gives `Complex(T)` methods, and complex arithmetic is too rare in systems code to earn literals and a fourth kind of literal inference |
| Arithmetic on arrays of any length up to some bound | P4 | an arbitrary cliff (`[4]f32` adds, `[5]f32` does not); math vectors are marked, so a reader sees which arrays have arithmetic |
| Relational constraints over several types (`Contains(C, T)`, `Iterable(C, T)`), to make `in` or `for` generic over containers | P5, one feature per job | with no traits (C.6) a relation can only cover built-in types, where it buys little: a generic body that scans takes the elements as a slice or an iterator, and one that tests membership takes a predicate. Opening it to library containers needs associated types and implementations found by type — the trait machinery C.6 omits |
| A nominal `string` (a struct over `[]const u8`, or a distinct built-in text type), or a separate owned `String` | C.2, one feature per job | `string` would carry no encoding guarantee (§5.8), and formatting is the only place text and bytes behave differently, so the type would be a label. Substrings and buffers would cross between it and `[]u8` constantly: about one line in thirty of the compiler hands a `[]u8` to a `string`. Text buffers are `List(u8)`, and a format spec writes bytes as numbers (`{:d}`, §21.6.1; `docs/design/string-type.md`) |
| `in` on library containers (`k in m`) | P5, one feature per job | a privilege the core's containers would have and no library container could; `m.contains(k)` reads as well and works the same way for every container |
| More containers in the core library | §22.1 | the core holds what the language definition refers to; `List` is the one container it refers to (§21.5), and the others are library code that needs nothing a program lacks |
| A packed set type over an enum | one feature per job | `[E]bool` is a set indexed by the enum (§5.6.1), a `#bits` struct packs named flags (§5.10.5), and the library has integer bit sets |
| Lifting into a struct error type (the other fields from their defaults), or variant shorthand through a struct's enum field (`!.Memory(e)` for `CalcError(kind: .Memory(e), pos: 0)`) | P4, P2 | a struct error's other fields are context, such as where the error happened, that the lift would make up, and the made-up value reads as a real one; an enum variant adds nothing that is not there. A function that builds the error from what the site knows says what is filled in (§10.6) |

### C.9 Future directions

- Stored function values polymorphic in their effects at run time (existential handlers), if a representation can be found that keeps P2.
- If experience shows heavy dictionary-passing boilerplate for user-defined numeric types, a compile-time parameter defaulting to a constant found by name in the type's own module — which would still involve no global resolution.

---

## Appendix D. Implementation notes

This appendix is non-normative. It describes the implementation strategy the language was designed around, to show that the semantics can be met at C-like cost.

### D.1 Evidence passing

A function with a non-empty effect set receives one hidden parameter: a pointer to an **evidence record** with one entry per effect in its set, in a canonical order (sorted by effect identity). Each entry points to the installed handler's clause table and its data (the handler value, or the frame of a handler literal). A perform loads the entry and calls the clause. Calling a function with a smaller set passes a pointer to a re-projected record (built on the stack when the sets differ).

A second-class function value is a pair: code pointer and environment pointer (the creating frame), plus the creating context's evidence for effects not in its parameter type. Function pointers carry no environment and receive evidence from their caller, like named functions.

There are no unwinding tables and no `setjmp`.

### D.2 Exits as return flags

`esc` exits must run the `defer`s of every frame they cross. A function that can be crossed — one whose effect set contains an `esc` or `ctl` operation, or which calls a second-class parameter — reports an **exit flag** to its caller, returned alongside its result or held in a per-thread exit record. After each such call, the caller tests the flag, unless it knows the callee cannot exit (a statically specialized loop body that never leaves the loop); if set, it runs its pending defers (and errdefers) and returns with the flag set. The `with` that is the exit's target clears it and continues at the target. Fiber cancellation uses the same protocol on the cancelled fiber's stack.

The cost is visible in types: calls to functions with only `fn` effects never test the flag, and exported functions (empty or `Sys` sets) never see it.

### D.3 Static specialization

When the handler installed by a `with` is statically known — a handler literal, or a value of a type with a `handler … for` declaration — the compiler may specialize the callees in the `with` body for that handler, exactly as it monomorphizes generics. Performs become direct calls and can be inlined; an inlined `for` loop over `range` or `each` becomes a counted loop with no flag tests. This is the "statically known handler" referred to by `@stack_size` (§14.8). Debug builds may skip it.

### D.4 Fibers

`with … on` switches the stack pointer to the provided stack and calls the body. A `ctl` perform saves callee-saved registers on the fiber stack and switches back to the driver, which runs the clause. `resume` restores the fiber. A continuation is a pointer to the saved context plus a generation counter used for the one-shot checks in Debug and Checked builds. Nothing is heap-allocated.

### D.5 Parameter passing

Since parameters are distinct objects (§11.2), the straightforward implementation copies. An implementation may pass a pointer to the caller's object instead when it can show the difference is unobservable: the callee does not take the parameter's address in a way that is compared or escapes, and nothing can write to the original during the call (no non-`const` pointer to an overlapping type is passed, no `fn`-kind clause that captures the original can run, and the callee cannot suspend).

### D.6 Compile-time evaluation

The evaluator is an interpreter over the checked intermediate representation, with the target's layout. It tracks the dynamic type and provenance of every allocation so it can detect the UB listed in §18.4, including wrong downcasts and use of dead stack memory.

### D.7 Checks

Bounds and overflow checks are ordinary branches to a cold trap routine that receives the source location. Implementations should hoist checks out of loops where the loop's range proves them, which is what makes `for i in 0..a.len { a[i] }` and `for x in xs` check-free in Checked builds.