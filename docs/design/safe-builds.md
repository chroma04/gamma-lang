# Safe builds: memory safety at run time

**Status: implemented.** The rules are §18.7 of `gamma-spec.md`, which is right where the two
differ. How the code is organized is in [the architecture](../architecture.md#safe-builds-native-gimso-invisicaps),
and how to use the mode in [chapter 13 of the guide](../guide/13-safety.md#safe-builds).

## The question

Checked builds check local facts: arithmetic, bounds, unwraps. Whether a pointer still points
to anything is not a local fact, and Gamma's compile-time analysis
([Compile-time memory safety](compile-time-memory-safety.md)) rejects only the errors that are
certain. Something has to catch the rest, at least in tests and where a program reads untrusted
input. A Safe build does: an invalid memory access by Gamma code traps.

Three constraints shape everything below.

- **The program does not change.** Every mode accepts the same programs, and a correct program
  behaves the same in each. So there are no annotations, `@size_of` of a pointer is unchanged,
  and a struct has the layout that C expects.
- **The toolchain does not change.** Any GCC or Clang that can build a program can build it
  Safe, for every target.
- **C libraries link as they are.** A program over SQLite or OpenSSL is one of those that
  most needs a Safe build.

## Why not Fil-C any more

Safe builds first compiled the generated C with [Fil-C](https://fil-c.org), a Clang that makes
C itself memory-safe. Its model is the right one: a pointer carries an invisible capability,
the program can neither see nor forge it, and the check is at the access. Using it as a
compiler had costs that Gamma could not remove:

- It is one compiler, used on Linux only. Safe builds for Windows, macOS, WASI, firmware or a
  `--target` did not exist.
- Everything that a program links has to be built with it, including the C libraries.
- The generated C had to be written around it: every operation on a pointer in a form that
  kept its capability, fibers on `swapcontext`, a workaround for `f16`.

Gamma's compiler already knows what Fil-C has to recover from C: which values are pointers,
which locals have their address taken, and where they go out of scope. So the C back end now
emits the checks itself.

What was given up is real. **Fil-C also checks the C libraries, and Gamma's Safe builds do
not.** Programs that allocate many small objects may also be slower: the guide used to put them
at 15 times a Checked build or more with Fil-C, and the worst case measured now is 70 times (see
[Costs](#costs)). The two were not compared on the same program.

## The model

Every object (a heap block, a global, a constant, a function, a local whose address is taken)
has a **capability**: a record of its bounds, whether it may be written, and a generation. A
pointer in a variable is a pair of the address and a 64-bit handle that names a record and
the generation it had.

An access compares the generations, then the bounds, and traps if either is wrong. Arithmetic
changes only the address, so a pointer may wander outside its object, as long as it is back
inside when it is used. A pointer made from an integer has no handle and can access nothing.

**A generation, not a flag.** Freeing an object empties the bounds in its record, so
all pointers to it die at once, wherever they are. Before the record serves another object it
gets the next generation, which no old handle matches. The generation has 36 bits, and a record
that has used them all is never used again, so an old handle can never come to match a new
object.

**Pointers in memory.** A pointer in memory is still only an address, so layouts do not
change. Its handle is in a second array that belongs to the object, the **shadow**, with one
slot for each word. The shadow is made when the first pointer is stored, so objects without
pointers never have one. Writing anything but a pointer clears the slots it touches. That is
what makes pointers unforgeable: bytes that look like a pointer have no handle.

The address and the handle are two words, and a data race can mix the address of one pointer
with the handle of another. That is harmless, because the check then compares an address with
the bounds of another object: the access traps or stays inside an object that the program had
a pointer to.

## The decisions

### Memory is reused when no thread can still be using it

A check and the access after it are two steps. Between them, another thread may free the
object, and the allocator may give its memory to someone else. The check was right and the
access is wrong.

| Way out | Why (not) |
| --- | --- |
| A lock or a reference count for each access | Every access would write to shared memory. |
| A quarantine that holds freed memory for a while | A thread can be stopped between the two steps for longer than any fixed size of quarantine lasts. It makes the error rare, not impossible. This was the first implementation. |
| A garbage collector (Fil-C) | Correct, but it needs to find every pointer in every stack and register, which portable C does not allow. |
| **Wait for the threads** | Chosen. |

Each thread says now and then that it is in the middle of no access: at the head of functions,
and of loops that do more than compute. Freed memory is reused only when every thread has said
so since. This is the quiescent-state form of the read-copy-update technique, and it costs an
access nothing. A poll is one load and one branch.

A thread that waits in a system or foreign call says nothing for a long time, so such a call
counts as a quiet point for as long as it lasts, and the objects that the call itself uses are
counted and kept.

A local is different: its memory is the frame, which cannot be kept. When a local that another
thread has used dies, its thread waits for the others. Locals that never leave their thread,
which is nearly all of them, do not wait. The first access by another thread marks the local.

### A local dies with its block

§15.1 ends a local's lifetime with its block, and a loop's local with each iteration. Killing
locals at the end of the function would be simpler and would miss the most common mistake with
them, a pointer kept from one iteration to the next. So the compiler finds the block that each
such local belongs to, and ends it there. Unnamed temporaries keep the function's lifetime:
they have no block in the generated code, and a wrong guess would make a correct program trap.

### C is outside, and the boundary is explicit

C keeps no handles, so a pointer that comes back from C is an address and nothing more. There
were three choices for it:

- **It can access nothing.** Safe, but no C library that returns a pointer works.
- **It can access everything.** Every library works, but passing a pointer through C would
  remove its checks.
- **It gets back what it had, if it had something.** Chosen. The runtime remembers the
  objects whose addresses C has been given. A pointer from C into one of them gets that
  object's capability. Any other address is C's own memory, which has no bounds and no
  lifetime that Gamma could know.

A pointer that Gamma passes to C must be live, or the call traps, and its object is kept until
the call returns. If C may have changed pointers in Gamma's memory (`qsort` over an array of
pointers), their handles are found again after the call.

The same rule holds for function pointers. The address of a Gamma function in a Safe build is
that of a wrapper with C's calling convention, so C can call it wherever it finds it.

### A fiber runs on the runtime's memory

`with … on` and `@fiber` take a buffer for the stack, and the program can write to that buffer.
Return addresses and saved handles would then be open to a stray write, and every guarantee
with them. So a Safe build uses only the size of the buffer and runs the fiber on memory of its
own, which §14.1 allows. Freestanding targets have no memory to give. There the buffer itself
is used, and the program loses access to it until the fiber ends.

### Allocators have to help

A capability covers what the system allocator gave out. An arena that cuts one block into many
objects gets one capability for all of them, and an overrun from one into the next is not seen.
The runtime cannot know where one object ends, but the allocator can. So `std/arena` takes a
block of its own for every allocation in Safe builds, and the guide tells the authors of other
allocators to do the same under `when @target.mode is .Safe`.

## What it does not catch

- Errors inside C code, and wrong use of memory that C owns.
- Pointers that C stores where Gamma does not look: behind another pointer, or past the first
  4 KiB of an array that held no pointers before the call. They count as C's memory.
- A pointer to an unnamed temporary, used later in the same function.
- An overrun between two objects that an allocator of the program cut from one block.
- Memory leaks and logic errors. Data races are not reported either; they only cannot corrupt
  memory.

The implementation itself is trusted: the C back end, the runtime and the C compiler. An error
in one of them is not caught by the others.

## Costs

Measured on x86-64 with Clang at `-O2`, against a Checked build, on the programs of
`bench/game`:

| Program | Time | What it does |
| --- | --- | --- |
| `nbody`, `mandelbrot` | 1.0× to 1.1× | arithmetic, few accesses through pointers |
| `fannkuch-redux`, `fasta` | 1.0× to 1.3× | arrays |
| `spectral-norm` | 2.5× to 3.5× | a tight loop that reads through several pointers |
| `binary-trees` | 70× | allocates and follows pointers, and nothing else |

The last one compares an arena that advances a pointer with one `malloc` for each object, a
record, a shadow and the wait for other threads. It also uses five times the memory. It was
650× before threads took records in batches and small blocks got room for their shadow. A
program with its work in arrays and calls will hardly notice a Safe build. One that builds
trees all day will.

The checks have to be inlined, or the compiler keeps nothing about a pointer between two
accesses. The next improvement to try is removing a check that an earlier one in the same block
has already made.

## Testing it

- `tests/conformance/safe/` has one small program for each kind of error that must trap, and for
  each correct use, of C libraries above all, that must not.
- The conformance suite also runs as Safe builds, with GCC and with Clang: a correct program
  must print the same in every mode.
- The tests of the `etc` libraries run as Safe builds. SQLite, OpenSSL and libyaml keep
  pointers, return them and call back in ways that no small test would think of.
- Freestanding programs run on emulated 32-bit machines.

## Rejected alternatives

**AddressSanitizer.** It finds many errors and stops none reliably: an access that is wrong but
lands in another live object passes, and freed memory is held back only for a while. It remains
useful for the runtime and for C code, and every release is tested with it.

**Fat pointers in memory.** Two words for each pointer would need no shadow. But every struct
with a pointer would change its size, and no C library could read it.

**Hardware support** (CHERI, Arm's memory tagging). Few machines have it, and memory tagging
has 4 bits, so about one wrong access in sixteen could pass.

**Checks only where the compiler is unsure.** Leaving out a check that is proven useless is an
optimization, and welcome. A mode that leaves out checks that are merely likely to pass would
no longer be able to say what it guarantees.

**Rejecting programs in Safe mode** that cannot be checked cheaply. A program would then
compile in one mode and not in another (§23.2). The exception is `@asm` with operands that are
pointers, where no check is possible (§19.5).
