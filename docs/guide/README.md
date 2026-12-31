# The Gamma Guide

Gamma is a systems programming language meant to replace C, built on one idea: **everything a function depends on appears in its signature.** Its inputs are its parameters, its failures are in `E!T`, a possibly absent result is `?T`, and its *context* — the allocator, input and output, the clock, randomness, the outside world — is its effect set, written after `needs`. Gamma keeps what makes C useful (explicit memory, C-compatible layout, no garbage collector, no hidden allocation, predictable cost) and removes the parts that make C dangerous: implicit numeric conversions, null by default, undefined signed overflow, fallthrough, and operator-precedence traps such as `x & 1 == 0`. The context that C reaches through globals, callbacks plus `void*`, `setjmp` and hand-written state machines is handled by **algebraic effects**: allocation, I/O, logging, iteration, early exit, coroutines and testing. Five principles follow from that, and the [design documents](../design/README.md) derive each rule from one of them: data is bytes you can lay out; cost is visible where it is paid; context is an effect; mistakes are rejected, not interpreted; every rule is local.

This guide is for experienced programmers, especially C programmers, who want to learn how to *use* Gamma. Each chapter introduces one area with short, realistic examples and a sentence or two on why the design is the way it is. It is a tutorial, not a reference: when you need the exact rule, the guide points to the numbered section of the [language specification](../../gamma-spec.md), which is the normative definition.

> **Status of the implementation.** The compiler in this repository, `gamma` (written in Gamma), implements the whole specification. It type-checks programs and compiles them (`gamma build file.gm`; `gamma run file.gm` builds and runs), either through C or straight to machine code (the default for Debug builds on x86-64 Linux). It can also run them with an interpreter that needs no C compiler (`gamma run --backend=interp file.gm`). All give the same results (see [the back ends](native-backend.md)), but a program that calls foreign C code or uses inline assembly ([chapter 14](14-interop.md)) runs only compiled. [Chapter 1](01-getting-started.md) has the details.

## Contents

| Chapter | What it covers |
| --- | --- |
| [1. Getting started](01-getting-started.md) | Hello world, the `gamma` tool and its current state, source files and modules at a glance |
| [2. Basics](02-basics.md) | Bindings, no shadowing, literals and literal inference, integer and float types, operators and overflow flavors, statements and separators |
| [3. Control flow](03-control-flow.md) | `if` and `while` (as expressions and with binding conditions), `for`, labels, `match`, `defer` and `errdefer` |
| [4. Types](04-types.md) | Arrays, slices, strings, tuples, structs, unions and enums, pointers, conversions |
| [5. Optionals and errors](05-optionals-and-errors.md) | `?T`, `E!T`, unwrapping, `else`, `try`, error lifting, patterns, results versus effects |
| [6. Functions](06-functions.md) | Parameters, defaults, named arguments, spread, rest parameters, methods, second-class functions and function pointers |
| [7. Effects](07-effects.md) | Effects, handlers, the three operation kinds, `with`, ambient effects, named effect sets, `Sys`, effect polymorphism |
| [8. Iteration](08-iteration.md) | `Yield`, `for` as a handler, writing iterators, standard iterators, early exit, cursors |
| [9. Memory](09-memory.md) | Allocators and the `Alloc` effect, `new`/`make`/`free`, `List` and hash maps, cleanup with `defer` |
| [10. Generics](10-generics.md) | Type parameters, inference, constraints, generic types, compile-time value parameters, life without traits |
| [11. Compile time](11-compile-time.md) | Compile-time evaluation, constants, `when`, `@target`, `@static_assert` |
| [12. Fibers](12-fibers.md) | `with ... on`, `ctl` operations, continuations, `resume` and `cancel()`, a scheduler sketch |
| [13. Safety](13-safety.md) | Build modes, checked operations, traps, tests and the `Test` effect, what is undefined behavior |
| [14. Interoperating with C](14-interop.md) | Foreign functions, C-compatible types, `#export`, `#global`, atomics, volatile access, freestanding programs |
| [15. Packages](15-packages.md) | The manifest, path and git dependencies, version requirements, `gamma.lock`, `gamma new`, `fetch`, `add`, `update`, offline and locked builds |
| [16. The standard library](16-standard-library.md) | A tour of the core library and the `std/` modules: formatted output and `@write`, builtin methods, text, files, time, logging, threads, collections, encodings, hashes and JSON |
| [Back ends: C, native and the interpreter](native-backend.md) | `--backend=c`, `--backend=native` and `--backend=interp`: when to use which, where the C back end runs, C interoperability, debugging |

### Coming from another language

| Guide | What it covers |
| --- | --- |
| [Gamma for C programmers](for-c-programmers.md) | C constructs and their Gamma counterparts, what changes and why, and the C habits that are compile errors |
| [Gamma for Zig programmers](for-zig-programmers.md) | What Zig and Gamma share, allocation as an effect instead of a parameter, error unions as types, compile time without type functions |
| [Gamma for Rust programmers](for-rust-programmers.md) | What carries over from Rust, memory without ownership, generics without traits, effects, and the Rust habits that do not carry over |
| [The primer](../primer.md) | The whole language in a few pages, for a quick start (also `gamma primer`) |

## Conventions used in this guide

- Code blocks are tagged `gamma`. A line comment starting with `// error:` marks code that the specification says is a compile error; it is shown so you recognize the mistake.
- `...` inside a code block stands for elided code and is not Gamma syntax.
- Section references such as "§10.6" refer to the [specification](../../gamma-spec.md). The [design documents](../design/README.md) explain the design reasoning in more depth.
- [Editor support](../editors.md) describes syntax highlighting and the language server for common editors.
- [`gamma fmt`](../fmt.md) describes the layout it gives code, and how to keep a table in rows.
- [`gamma lint`](../lint.md) lists the lint rules and how to configure them.
- Boxes titled **Common mistake** describe C habits that Gamma turns into compile errors.
- Where an example needs a helper that the language does not define (for instance a queue type for a scheduler), the text says so and calls it "a function you would write" or similar. The core library is exactly what [§21](../../gamma-spec.md#21-the-core-library) defines. The earlier chapters mention a few `std` modules where they help, and [chapter 16](16-standard-library.md) tours them all.

## A first taste

```gamma
Shape :: enum {
    Circle(f32),
    Rect(w: f32, h: f32),
    Empty,
}

area :: fn(s: Shape) -> f32 => match s {
    .Circle(r) => 3.14159 * r * r,
    .Rect(w, h) => w * h,
    .Empty => 0,
}

main :: fn() needs Out {
    shapes := [_]Shape(.Circle(1.0), .Rect(w: 2, h: 3), .Empty);
    for s in shapes { print("{} has area {}\n", s, area(s)) }
}
```

`::` binds names, `T(...)` constructs values, `match` must be exhaustive, and `needs Out` says that `main` performs output. The chapters that follow explain each of these pieces.
