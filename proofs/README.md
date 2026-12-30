# Machine-checked proofs about Gamma

This directory has proofs, checked by the [Lean 4](https://lean-lang.org) proof assistant,
about a core of Gamma and two analyses of its compiler, and a model of how Safe builds
reclaim memory, checked by the TLC model checker of
[TLA+](https://lamport.azurewebsites.net/tla/tla.html).

| Theorem | File | Says |
| --- | --- | --- |
| `soundness` | `GammaCore/Soundness.lean` | A well-typed program does what the language defines, traps, or runs forever ("Soundness", §18.7 of the [specification](../gamma-spec.md)). |
| `cleanup` | `GammaCore/Cleanup.lean` | If a program finishes, every `defer` that it registered has run once, and no suspended fiber is left (§8.8, §14.4). |
| `resolution`, `no_interception` | `GammaCore/Handlers.lean` | A perform goes to the handler that the rules of §12.7 name. If a callback performs an effect that its type does not mention, the handler from where it was written gets it, never one inside the function that calls it (§11.6). |
| `pure`, `changes_only` | `GammaCore/Purity.lean` | A function with an empty effect set, called twice with equal arguments that lead to equal memory, gives equal results, and changes only memory that its arguments lead to (§12.10). |
| `elide_same` | `GammaCore/Checks.lean` | A program does the same, traps included, without the bounds checks that the compiler removes because a comparison proves them. |
| `reported_is_dead` | `GammaCore/DeadValues.lean` | Each use of a dead value that the compiler reports is one in every run that reaches it, so no good program is rejected (§15.6, §15.7). |

The other files of `GammaCore/` are what these stand on: `Syntax.lean` (the core language: types,
expressions, typing rules), `Machine.lean` (an abstract machine that runs it in small steps, as
a Safe build does), `Examples.lean` (programs run on the machine, some of them rejected by the
typing rules and stuck without them), and `Invariant.lean` and `Lemmas.lean` (what holds of every
state of a well-typed program). `Compare.lean` and `compare.sh` compare the machine with the
compiler on random programs. `reclaim/` is the model of reclamation.

The build prints the axioms that each theorem uses, which are among Lean's three standard ones,
and fails if there is another, such as an unfinished step.

## The core language

The core has integers, booleans, assignable locals captured by reference, second-class
functions, function pointers and the widening of their effects, loops, `break`, `continue` and
`return`, effects with several operations of the kinds `fn`, `esc` and `ctl`, default results,
handlers with `break`, `resume` and `cancel`, `defer`, and pointers to locals and to the heap, with
casts between pointer types. The first four theorems are about it.

The machine stops in one of three ways. It is *done* with a value, it *traps* because a check
that Gamma defines failed, or it is *stuck*: the program did something with no defined
meaning that no check catches. It is stuck when a program

- uses a local whose scope has ended, through a function that captured it (§11.6);
- performs an effect that has no handler, or whose `with` has ended (§12.11);
- exits to a `with`, a loop or a function that has ended;
- uses a value as something it is not, for example an integer as a function.

`soundness` says that a well-typed program is never stuck, however long it runs, and that if
it finishes, its value has its type.

It leaves out structs, enums, arrays, slices and arithmetic on pointers; generics and
compile-time evaluation; error types, `try` and `errdefer`; effects with type arguments; threads;
`union`, foreign code and `@asm`. It has only one way to forge a value, a pointer cast. A default
handler (§12.9) is a `with` around the program, and a handler declaration (§12.6) is a handler
literal at each `with`.

The machine differs from Gamma in four ways:

- Operands are names of locals: `f(g(x))` is written `{ y := g(x); f(y) }`.
- Reading an object through a pointer to another type traps. A Safe build reads the bytes at
  the new type, and traps when they are then used as a pointer that they are not.
- A `ctl` clause that reaches its end acts as if by `break`, which Gamma asks to be written.
- A `ctl` operation performed by a deferred expression during a cancellation, handled outside
  the fiber that is cancelled, traps. Gamma suspends the cancellation and may resume it.

## What the theorems assume

- **The compiler and the runtime** are not what is proved. `soundness`, `cleanup`, `resolution`,
  `no_interception`, `pure` and `changes_only` are about the rules and the machine, not about the
  type checker or the code that the compiler generates; `compare.sh` tests that they agree.
  `elide_same` and `reported_is_dead` are about transcriptions of the compiler's analyses, which
  are changed by hand when those are (`compiler/lir/checks.gm`, `compiler/check/dead*.gm`).
- **`pure`** excepts addresses. In the core, no expression gives one as a number, nor compares
  pointers; in Gamma a function without effects can observe the address of an object, with the
  results that §12.10 lists. Compile-time evaluation has no addresses to observe (§17.1).
- **`elide_same`** is about LIR code that the compiler's `verify` accepts. An instruction that
  the analysis knows nothing of may do anything but change a local that only the function's own
  stores reach.
- **`reported_is_dead`** takes the contracts `#tied` and `#invalidates` at their word, and assumes
  that a program replaces the pointers stored at a place only where the rules see it: not through
  a second pointer that another evaluation gave, nor in a function that reaches the place through
  something other than a pointer to it that it is given (§15.7). A program that does so may be
  rejected although it is good. The error for freeing the storage of a local is not modelled.

## Reclaiming memory

`reclaim/Reclaim.tla` is the protocol by which a Safe build decides that no thread can still be
using what was freed ("Reclaiming memory" in `runtime/rt_safe.c`), one step for each access
to shared memory, on a model of C11's release and acquire orderings and fences (`Memory.tla`). TLC goes
through every interleaving, and every value that a relaxed load may give, of a few threads that
access, free, end their locals, call foreign code, start and end. In no state may a thread touch memory
that is no longer the object's, nor memory be given back while an access to it is not over.

`reclaim/check.sh` checks 8 small cases, and that TLC finds a fault in each of 6 versions of
the protocol that leave a part out: the wait for the other threads, the pins of calls, a fence, a release, a test, the mark of a shared local. It
takes about a minute and a half on four cores.

The model leaves out what the cases are too small to show or what is not part of the question: that
memory is given back at all (only that it is not too early), blocks divided into pieces,
batches of more than one object, `fork`, and the hint `gm_safe_waiting`, which only says when to look. A
fault that needs more threads, objects or steps than a case has is not found.

## Checking

Install Lean with [elan](https://github.com/leanprover/elan), which picks the version that
`lean-toolchain` names, and for the model Java and TLA+'s
[`tla2tools.jar`](https://github.com/tlaplus/tlaplus/releases/tag/v1.7.4). Then, from this directory:

```sh
lake build                                      # checks the proofs
./compare.sh                                    # compares the machine with $GAMMA, or target/bootstrap/gamma
TLA2TOOLS=/path/to/tla2tools.jar reclaim/check.sh
```

`compare.sh` generates 200 well-typed programs (`-n`), from seed 1 (`-s`), runs each on the
machine, in the interpreter and as a Safe build, and prints those whose outcomes differ. It
keeps only programs that do several of the things the core is about, and prints how many did
each. It takes about two minutes on four cores.

When a rule of the language changes that the core has, or one of the two analyses, or the
protocol, change the model and its proof with it. A counterexample is easiest to find by running a
candidate on the machine, as `Examples.lean` does.
