# A proof that the type system is sound

This directory has a proof, checked by the [Lean 4](https://lean-lang.org) proof assistant,
that the type system of a core of Gamma is sound: a well-typed program does what the
language defines, traps, or runs forever. It is the theorem behind "Soundness" in §18.7 of
the [specification](../gamma-spec.md).

| File | Holds |
| --- | --- |
| `GammaCore/Syntax.lean` | the core language: types, expressions, typing rules |
| `GammaCore/Machine.lean` | an abstract machine that runs it in small steps, as a Safe build does |
| `GammaCore/Examples.lean` | programs run on the machine, some rejected by the typing rules and stuck without them |
| `GammaCore/Invariant.lean`, `Lemmas.lean` | what holds of every state of a well-typed program |
| `GammaCore/Soundness.lean` | the proof; `soundness` is the theorem |
| `Compare.lean`, `compare.sh` | compares the machine with the compiler on random programs |

## What is proved

The machine stops in one of three ways. It is *done* with a value, it *traps* because a check
that Gamma defines failed, or it is *stuck*: the program did something with no defined
meaning that no check catches. It is stuck when a program

- uses a local whose scope has ended, through a function that captured it (§11.6);
- performs an effect that has no handler, or whose `with` has ended (§12.11);
- exits to a `with` that has ended;
- uses a value as something it is not, for example an integer as a function.

`soundness` says that a well-typed program is never stuck, however long it runs, and that if
it finishes, its value has its type. The build prints the axioms that the proof uses, which
are Lean's three standard ones, and fails if there is another, such as an unfinished step.

The core has integers, booleans, assignable locals captured by reference, second-class
functions, function pointers and the widening of their effects, effects with `fn`, `esc` and
`ctl` operations, handlers with `break`, `resume` and `cancel`, `defer`, and pointers to
locals and to the heap, with casts between pointer types.

## What it does not prove

- **The compiler and the runtime.** The theorem is about the rules and the machine, not
  about the code that the compiler generates or its type checker. `compare.sh` tests that
  they agree, on random programs.
- **What the core leaves out:** structs, enums, arrays, slices and arithmetic on pointers;
  generics, traits and compile-time evaluation; error types, `try` and loops; effects with
  type arguments or several operations; default handlers; threads; `union`, foreign code and
  `@asm`. The core also has only one way to forge a value, a pointer cast.

The machine differs from Gamma in four ways:

- Operands are names of locals: `f(g(x))` is written `{ y := g(x); f(y) }`.
- Reading an object through a pointer to another type traps. A Safe build reads the bytes at
  the new type, and traps when they are then used as a pointer that they are not.
- A `ctl` clause that reaches its end acts as if by `break`, which Gamma asks to be written.
- A `ctl` operation performed by a deferred expression during a cancellation, handled outside
  the fiber that is cancelled, traps. Gamma suspends the cancellation and may resume it.

## Checking the proof

Install Lean with [elan](https://github.com/leanprover/elan), which picks the version that
`lean-toolchain` names. Then, from this directory:

```sh
lake build          # checks the proof
./compare.sh        # compares the machine with $GAMMA, or target/bootstrap/gamma
```

`compare.sh` generates 200 well-typed programs (`-n`), from seed 1 (`-s`), runs each on the
machine, in the interpreter and as a Safe build, and prints those whose outcomes differ. It
keeps only programs that do several of the things the core is about, and prints how many did
each. It takes about two minutes on four cores.

When a rule of the language changes that the core has, change the core, and the proof with it.
A counterexample is easiest to find by running a candidate on the machine, as `Examples.lean`
does.
