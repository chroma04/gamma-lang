# Functions and effects

C programs reach their context through globals, `errno`, callbacks with a `void *`,
`setjmp` and hand-written state machines. Gamma expresses all of these with algebraic
effects and handlers, which the type system tracks and which tests can replace (P3). This
document explains how far that mechanism goes, where it stops, and why functions are
shaped around it.

## Why effects

Allocation policy, logging, I/O, iteration, early exit and coroutines are six jobs that C
does with four unrelated mechanisms. Effects do all six with one mechanism, visible in the
signature (§12).

## An operation's kind is its cost

An effect operation is declared `fn` (it always returns: a call), `esc` (it may exit: a flag
test after the call) or `ctl` (it may suspend: a stack switch) (§12.2). Programs pay only for
the kind they use, and `with … on stack` makes the program provide the stack a suspension
needs (§14.1). The effect system that carries the context also says what using it costs.

## `Sys` marks the edge of the model

Foreign calls, globals, volatile memory and threads all perform `Sys`, which cannot be
handled, so a function without it has no hidden state (§12.10). This is what makes
compile-time evaluation an ordinary call of a function whose effect set is empty (§17), and
what makes test handlers sound (§12.9). It is not purity: such functions may still write
through pointers they are given.

## Calls show the context they use

An operation lives in its effect's namespace and is called through it (§12.1):
`Clock.now()`, `Log.log(.Warn, msg)` and `Fs.open(path, opts)` say at the call that they
reach into the context. Names like `now`, `read` and `exit` stay free, and two effects can
both have a `write`. Only `yield` is also a bare name, because every iterator performs it.
Operations on a handle (`f.read(buf)`, `sock.close()`) are methods, found by the lookup that
finds every method (§7.10).

## Handlers

- **A clause never handles its own performs.** Clauses run in the context outside their
  handler (§12.5). This makes an iterator written as a loop over another iterator correct, and
  makes nested handlers for the same effect compose predictably.
- **Exits are explicit control flow.** An `esc` clause leaves by `break` (the `with` is an
  expression, so this can carry a value), and the frames in between run their `defer`s
  (§12.7). Cleanup itself must run to completion: a `defer` cannot be interrupted, suspended,
  or turned into a second exit (§8.8).
- **A `with` that installs several effects says so.** Its effect list is written at the `with`
  (§12.7); without it, adding a `handler E for T` declaration would change, unseen, what every
  `with` over a `T` handles.

## Iteration and testing are effects

`for` is a `with` that installs a handler for `Yield` (§13.2). Ranges, slices and user
iterators are one mechanism, and there is no iterator protocol. Cursors (§13.4) are ordinary
methods that `while` uses; `for` knows only `Yield`.

A test fails by performing `Test.fail`, an `esc` operation, so a helper that checks something
on a test's behalf says so in its signature (`needs Test`), and a failure unwinds the test,
running its `defer`s (§3.8).

## Functions and closures

- **Second-class closures.** `fn(…)` values capture by reference, cost no allocation, and can
  be passed down but never stored or returned. `^fn(…)` is a plain code pointer, first-class
  and C-compatible (§11.6, §11.7). Between them they cover callbacks and stored function
  pointers without closures that allocate or dangle.
- **Rest parameters, not varargs** (§11.2). `print("{} of {}", n, total)` takes a typed,
  counted tuple; nothing is allocated and nothing is unchecked. The same `..` that spreads a
  tuple into arguments collects arguments into one.

## One-shot continuations on caller-provided stacks

Multi-shot continuations would copy stacks and break pointers into them. One-shot ones
allocate nothing and keep every pointer valid (§14). This is where Gamma's effects stop: they
cover exactly the one-shot uses of algebraic effects (generators, async I/O and schedulers,
early exit, dependency injection) and leave out the multi-shot ones, such as backtracking by
re-running a continuation.

Fibers have a structured lifetime. A `with … on` cannot complete while any fiber it created
is suspended; an exit that crosses it cancels the remaining fibers first (§14.4).
Continuations are first-class so that schedulers can queue them, with one-shot use checked at
run time where it cannot be checked statically. Cancelling returns to the clause, as a call
does, so it is a method (`k.cancel()`); `resume` ends the clause and stays a keyword, like
`return`. Fibers start from a function pointer and an argument, never from a second-class
closure, since a fiber can outlive the frame that would have created the closure (§14.6).

## Effect polymorphism, in two forms

Higher-order functions are polymorphic in their callbacks' effects through second-class
parameters. A callback's effects are handled where it was written, except those its
parameter type lists, which the callee handles (§11.6), so `retry(3, fn() => Net.send(c, p))`
needs no annotation. Stored function pointers are polymorphic through effect-set parameters
(`E: effects`, §16.6), fixed per instantiation like type parameters.

Named effect sets (§12.3) keep long sets readable without adding anything to the type
system: `needs Io` is only an abbreviation.

Generic effect instances must be distinguishable when a generic body is checked once
(§16.6), so `needs Yield(T) + Yield(U)` is rejected: which handler a `yield` reaches must not
depend on the instantiation (P5).

## Rejected alternatives

**Effect variables in the types of run-time values.** They need a run-time representation of
effect rows. Second-class callbacks and effect-set parameters cover the uses.

**Multi-shot continuations.** They require copying stacks, which breaks pointers into them.

**C-style variadic functions.** Untyped and unchecked. Rest parameters are typed tuples.

**Implicit allocation for closures.** Second-class closures need none.

**Effect operations as bare names**, in the universe scope or as top-level names of their
module. A bare `now()` or `log(msg)` hides that it reaches into the context, and operations of
different effects could not share a name.

**Re-evaluating an iterator argument's arguments on each run.** They would run an unknown
number of times with nothing at the call to say so. They are evaluated once, as for `for`
(§13.5).

## Future directions

Stored function values polymorphic in their effects at run time (existential handlers), if a
representation can be found that keeps costs visible.
