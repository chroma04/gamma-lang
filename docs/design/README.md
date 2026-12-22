# Gamma's design

The [specification](../../gamma-spec.md) says what Gamma is. The documents in this folder say
why: the reasoning behind its rules and the alternatives that were considered and rejected.
They are non-normative; where one of them and the specification differ, the specification
is right and the document is out of date.

Read them before proposing a change to the language. Most proposals that come up repeatedly
are recorded here with the reason they did not fit, and a proposal that answers that reason
is far more likely to succeed than one that does not.

## The thesis

> **Gamma is C in which everything a function depends on appears in its signature.**

A Gamma signature `fn(path: string) -> LoadError!Config needs Alloc + Fs` says what the
function takes, how it can fail, and what it asks of its context. C says the first and
leaves the rest to globals, `errno`, conventions and comments. Each part of the signature
has one job:

| What a function depends on | Where Gamma writes it | Where C leaves it |
| --- | --- | --- |
| its inputs | parameters, copied as values (§11.2) | parameters |
| whether a result may be absent | `?T` (§10) | a null pointer, a sentinel |
| how it can fail, for its caller to decide | `E!T` (§10) | a return code and `errno` |
| the context it uses | the effect set `needs …` (§12) | globals, callbacks with `void *`, `setjmp` |

## The principles

Five principles follow from the three words *modern C alternative* and *algebraic
effects*. The specification states them in §1; the documents below refer to them by number.

- **P1. Data is bytes you can lay out.** (*C*)
- **P2. Cost is visible where it is paid.** (*C*)
- **P3. Context is an effect.** (*algebraic effects*)
- **P4. Mistakes are rejected, not interpreted.** (*modern*)
- **P5. Every rule is local.** (*modern*)

One rule breaks ties: **when two features could do one job, one is removed.** Gamma has one
mechanism for context (effects), one for failures the caller decides (results), one for
iteration (`Yield`) and one for generics (compile-time parameters), and the standard library
follows the same rules as user code (§22): no hidden allocation, I/O through effects, and
nothing that needs a mechanism the language lacks.

A feature is admitted when it answers three questions in a sentence each:

1. **Which word does it come from?** *C* (layout or cost), *algebraic effects* (context), or
   *modern* (rejecting mistakes, local rules).
2. **What does it replace?** Which feature it makes redundant, or why none overlaps it.
3. **Where is its cost written?** In its syntax, in a signature, or in the list of run-time
   checks (§18.2).

## The documents

| Document | Covers |
| --- | --- |
| [Syntax and notation](syntax.md) | words and sigils, `is`, precedence, separators, one form per job |
| [Values and memory](values-and-memory.md) | C layout, plain values, allocation, dead values, checks, threads |
| [Numbers, conversions and vectors](numbers-and-vectors.md) | integer widths, overflow, literals, conversions, SIMD and math vectors, structure-of-arrays |
| [Failure and absence](failure-and-absence.md) | results versus effects, optionals, enums, error lifting, exceptions |
| [Functions and effects](functions-and-effects.md) | why effects, operation kinds, closures, iteration, fibers, effect polymorphism |
| [Generics and traits](generics-and-traits.md) | checked-once generics, structural derivation, the absence of traits, compile-time evaluation |
| [`string` is an alias](string-type.md) | why `string` is `[]const u8` and not a type of its own |
| [Compile-time memory safety](compile-time-memory-safety.md) | the plan behind dead values (§15.6) and contracts (§15.7) |
| [Safe builds](safe-builds.md) | memory safety at run time: capabilities, reclaiming memory, the boundary to C, costs |
