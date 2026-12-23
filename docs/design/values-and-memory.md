# Values and memory

Gamma replaces C, so its values are C's: bytes with a layout a program can rely on, copied
bitwise, owning nothing (P1). What it adds is visibility. Nothing allocates unless its
signature says so, the run-time checks it inserts are listed in one place, and the memory
errors it can prove are compile errors.

## Data is bytes you can lay out

- **C layout by default** for structs, unions and pointers, and `?^T` is a nullable C pointer
  (§5.10.4, §5.12). Enums, optionals of non-pointers, slices and tuples stay out of foreign
  signatures, where their layouts would become a promise to C (§19.1).
- **Arbitrary-width integers** (`u1` … `u128`, as C23's `_BitInt` up to the widths machines
  compute with) make protocol fields and bit manipulation exact, with storage rules that keep
  them addressable. Packing is opt-in through `#bits` structs, whose layout is fully
  specified, unlike C bitfields (§5.2, §5.10.5).
- **`---` is a value, only for plain data.** It is a literal for an unspecified value, so it
  needs no rules of its own about where it may stand; leaving memory uninitialized is only
  how an implementation may represent it. Reading uninitialized integers gives an unspecified value,
  never undefined behavior. Types with invariants (`bool`, enums, pointers) must be
  initialized, so forgetting to cannot create an invalid value (§4.4, §5.19).
- **Memory is bytes.** A systems language reinterprets memory constantly: allocators, I/O
  buffers, serialization. Type-based alias analysis would make such code subtly undefined
  for a small speed gain, and byte-addressed memory makes interpreted, native and Safe
  builds agree (§18.4).

## Values own nothing

Values copy bitwise. There are no destructors, move semantics or copy constructors (§15.4);
cleanup is explicit and structured by `defer` and `errdefer` (§8.8). Ownership tracking
would make Gamma a different language. Instead, allocators that capture themselves cover
the common failure of freeing through the wrong allocator, Debug builds tag allocations,
poison freed memory and detect leaks (§18.3), and the memory errors that are certain are
compile errors (below).

## No hidden allocation

No construct allocates (§15.3). The current allocator comes from the `Alloc` effect, and
long-lived structures capture their allocator when constructed, so memory is freed through
the allocator that produced it (§15.2). Closures are second-class and allocate nothing
(see [Functions and effects](functions-and-effects.md)).

Running out of memory is an `esc` operation of `Alloc`, not an error result, for the reasons
in [Failure and absence](failure-and-absence.md#out-of-memory-is-an-effect).

## Mutation of an argument is visible at the call

A read-only argument may be a temporary, or an array passed for a `[]const T`: the compiler
adapts it, since nothing can change. A mutable one must be a named mutable place written
explicitly (`a[..]`, `&x`) (§7.2). The array rule is not special to calls: an array stands
for a `[]const T` wherever a value is coerced, held like a local until the end of its block
(§15.1), so a list of flags in a struct field needs no variable of its own. The one exception
is the receiver of a method call, which is the subject of the call: `names.push(x)` visibly
acts on `names`.

## A dead pointer is rejected where its death is certain

Using a value after a `free`, or after the end of a scope, that it certainly points into is a
compile error (§15.6). C makes such a pointer indeterminate, which is why using one is
undefined rather than checked; Gamma keeps that rule and rejects the uses that are certain.
The analysis follows one body and the signatures it calls, and needs no annotations in user
code. Contracts on library signatures (`#tied`, `#invalidates`, §15.7) carry it across the
calls where mistakes are most common: a pointer into a list kept across a `push`, a slice of
a container used after `deinit`. It does not try to prove the rest of a program safe; that
is what Safe builds are for (§18.7).

The full design, with the survey of other languages' approaches it rests on, is
[Compile-time memory safety](compile-time-memory-safety.md).

## One rule for checks

Run-time checks are the one cost Gamma inserts by default, and every one of them is listed
in §18.2. Every check traps in Debug, Checked and Safe builds and is removed in Fast builds;
nothing in the source opts out. Integer division by zero always traps, since the hardware
does anyway (§18.1).

Safe builds follow the capability model of Fil-C, implemented in the C back end and the
runtime, so any C compiler builds them and C libraries link unchanged. The price is that C
code itself is not checked. The reasoning is in [Safe builds](safe-builds.md).
Because the checks are on accesses, not on the source program, code written for other
builds needs no change, and code that is memory-safe behaves the same in every build.

## Threads follow the C11 memory model

A C replacement must be able to write a thread pool and a lock-free queue. Threads follow
the C11 memory model, with atomics as intrinsics (§19.6), so existing knowledge and tools
such as ThreadSanitizer apply unchanged. Effects add structure on top: a thread's handlers
are its own, so handler literals that capture locals are never shared.

## Rejected alternatives

**Move semantics, destructors, or a `#no_copy` marker.** Any of them is the start of an
ownership system. Debug tagging catches the double frees they would prevent, and the
certain ones are compile errors (§15.6).

**Borrow checking, or lifetimes in pointer types.** A borrow checker rejects correct programs
in order to prove incorrect ones absent, and asks for annotations to do it. Gamma rejects
only what is certainly wrong, and Safe builds catch the rest.

**Compile errors that depend on the build mode**, such as a stricter Safe mode. A program
would compile in one mode and not in another. Every mode accepts the same programs (§23.2).

**Inferring which calls free or move memory from their bodies.** A change to a body would
break its callers, which is the opposite of every rule being local (P5). The dead-value
analysis knows only signatures and their contracts.

**Fibers that migrate between threads**, with a `Send`-like rule to make it safe. Values own
nothing, so no rule on types can tell whether the memory a fiber reaches is shared with its
old thread, and its handlers live on that thread (§14.9). Threads exchange data explicitly
(§19.6).
