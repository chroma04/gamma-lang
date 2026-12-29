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

## Why not Fil-C

[Fil-C](https://fil-c.org) is a Clang that makes C itself memory-safe, so a Safe build could
compile the generated C with it. Its model is the right one: a pointer carries an invisible
capability, the program can neither see nor forge it, and the check is at the access. Using it
as the compiler has costs that Gamma cannot remove:

- It is one compiler, used on Linux only. There would be no Safe builds for Windows, macOS,
  WASI, firmware or a `--target`.
- Everything that a program links has to be built with it, including the C libraries.
- The generated C has to be written around it: every operation on a pointer in a form that
  keeps its capability, fibers on `swapcontext`, a workaround for `f16`.

Gamma's compiler already knows what Fil-C has to recover from C: which values are pointers,
which locals have their address taken, and where they go out of scope. So the C back end
emits the checks itself.

What this gives up is real. **Fil-C also checks the C libraries, and Gamma's Safe builds do
not.** What takes its place is described under
[Errors inside C](#errors-inside-c-are-found-by-a-sanitizer): the memory that C allocates has
bounds for Gamma code, and libraries can be built with AddressSanitizer for tests. Programs that
allocate many small objects run at 13 to 21 times the time of a Checked build (see
[Costs](#costs)).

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
| A quarantine that holds freed memory for a while | A thread can be stopped between the two steps for longer than any fixed size of quarantine lasts. It makes the error rare, not impossible. |
| A garbage collector (Fil-C) | Correct, but it needs to find every pointer in every stack and register, which portable C does not allow. |
| **Wait for the threads** | Chosen. |

Each thread says now and then that it is in the middle of no access: at the head of functions,
and of loops that do more than compute. Freed memory is reused only when every thread has said
so since. This is the quiescent-state form of the read-copy-update technique, and it costs an
access nothing. A poll is one load and one branch.

A thread that waits in a system or foreign call says nothing for a long time, so such a call
counts as a quiet point for as long as it lasts, and the objects that the call itself uses are
counted and kept.

Every step of this protocol is an ordinary load, store or fence, and a wrong order of two of them
shows once in a billion runs. So `proofs/reclaim/` has a model of it that TLC runs through
every interleaving and every value that a relaxed load may give. It shows two orders that matter
and that no test catches. The check reads the generation of an object and its bounds one after
the other, so it must look at the mark that a free leaves, to see a free between them. And a
thread coming back from a system call must announce itself with a release store: after a relaxed
one, a thread that sees the announcement can still miss that the call is over. The model also
shows which fences are needed.

A local is different: its memory is the frame, which cannot be kept. When a local that another
thread has used dies, its thread waits for the others. Locals that never leave their thread,
which is nearly all of them, do not wait. The first access by another thread marks the local.

### A local dies with its block

§15.1 ends a local's lifetime with its block, and a loop's local with each iteration. Killing
locals at the end of the function would be simpler and would miss the most common mistake with
them, a pointer kept from one iteration to the next. So the compiler finds the block that each
such local belongs to, and ends it there. Unnamed temporaries have no block in the generated
code, and a wrong guess would make a correct program trap. But no temporary outlives the
iteration of the loop that made it, so it ends there, or with the function outside a loop.

### C is outside, and the boundary is explicit

C keeps no handles, so a pointer that comes back from C is an address and nothing more. There
were three choices for it:

- **It can access nothing.** Safe, but no C library that returns a pointer works.
- **It can access everything.** Every library works, but passing a pointer through C would
  remove its checks.
- **It gets back what it had, if it had something.** Chosen. The runtime remembers the
  objects whose addresses C has been given. A pointer from C into one of them gets that
  object's capability. Any other address is C's own memory.

A pointer that Gamma passes to C must be live, or the call traps, and its object is kept until
the call returns. If C may have changed pointers in Gamma's memory (`qsort` over an array of
pointers), their handles are found again after the call.

C's own memory is of two kinds. A block from `malloc` has a start, a size and an end, and with
glibc a program may define `malloc` and `free` for every library it links. A Safe build does:
its definitions pass the requests on and mark in a map where each block starts and ends. When C
hands a pointer to Gamma, the map tells whether it points into such a block, and the block then
gets a capability, which dies when C frees it. An overrun of a buffer that a library allocated
and a use of a handle after the library's `close` trap like any other. Blocks that Gamma never
sees, which are most of them, cost two marks in the map.

The rest (C's variables, memory that a library maps itself) and all of C's memory on other
systems has one capability without bounds or lifetime. The systems other than glibc have other
ways to replace `malloc`, or none. Nothing in the design depends on glibc, so they can follow.

The same rule holds for function pointers. The address of a Gamma function in a Safe build is
that of a wrapper with C's calling convention, so C can call it wherever it finds it.

### Errors inside C are found by a sanitizer

A Safe build says nothing about what C code does with its own memory. Checking it needs C code
compiled for that, and there is a widely available tool: AddressSanitizer. A library built with
it links into a Safe build, and each checks its own side: Safe mode the accesses of Gamma code,
the sanitizer those of the library. `etc/tools/test-asan.sh` tests the SQLite and YAML libraries
of `etc` like that, in CI. In such a build the sanitizer's `malloc` is used, so Safe mode does
not track C's blocks; with `CFLAGS=-fsanitize=address` the accesses of Gamma code to them are
the sanitizer's to check as well.

Four other ways were considered:

| Way out | Why not |
| --- | --- |
| Fil-C as an option | It brings back one compiler, one platform, and libraries built for it. |
| Compiling C libraries to WebAssembly, or running them in a process of their own | Contains errors instead of finding them, and callbacks and shared memory, which most of these libraries use, stop working. |
| Translating C to Gamma's checked form | A C compiler of our own, for the C that real libraries are written in. |
| Nothing | Most errors at the boundary are Gamma code misusing C's memory, which bounds for it catch, and the rest are for tests to find. |

The sanitizer is weaker than Safe mode (see [Rejected alternatives](#rejected-alternatives)),
which is why this is for tests and not part of the guarantee.

### A fiber runs on the runtime's memory

`with … on` and `@fiber` take a buffer for the stack, and the program can write to that buffer.
Return addresses and saved handles would then be open to a stray write, and every guarantee
with them. So a Safe build uses only the size of the buffer and runs the fiber on memory of its
own, which §14.1 allows. Freestanding targets have no memory to give. There the buffer itself
is used, and the program loses access to it until the fiber ends.

### Allocators have to help

A capability covers what the system allocator gave out. An arena that cuts one block into many
objects gets one capability for all of them, and an overrun from one into the next is not seen.
The runtime cannot know where one object ends, but the allocator can. So `std/arena` tells the
runtime about each piece it cuts, and the piece gets a capability of its own, which ends when
the arena is reset or freed. Taking a block from the system for each allocation instead would
be most of what `binary-trees` spends its time on. The operations for pieces are
internal so far. The guide tells the authors of other allocators to take a block for each
allocation under `when @target.mode is .Safe`.

### Accesses to one object look it up once

A check loads the record that the handle names, compares the generation, and compares the
bounds. In a loop over an array everything but the last step gives the same answer each time.
So the compiler keeps a **view** in local variables for a pointer that is used more than once:
the bounds of the object it was last checked against. An access inside the view needs no look at
the record, and any other opens the view again.

A view is right only as long as the object cannot be freed and its memory reused. By the rule
above, that takes a point where this thread is in no access. So all views are forgotten at each
poll, call and wait, and when a local dies. The compiler makes views only for stretches of code
without such points, where they pay. An access may then succeed after another thread has freed
the object, but the memory is still the object's, which is the outcome §18.7 allows for a race.

A view is no proof that a check is redundant, and needs none: the bounds are still compared, and
a pointer that turns out to point somewhere else only costs the look at its record.

## What it does not catch

- Errors inside C code, unless the library is built with a sanitizer.
- Wrong use of C's memory that is no block from `malloc`, and, without glibc, of any.
- Pointers that C stores where Gamma does not look: behind another pointer, or past the first
  4 KiB of an array that held no pointers before the call. They count as C's memory.
- The other way round, a pointer that C stores through a `rawptr` parameter into a variable that
  held none: nothing says that the variable holds pointers, and using it traps ("has no
  capability"). Declare the parameter as what it is, such as `?^?[^]const u8` for a `const char **`.
- A pointer to an unnamed temporary, used later in the same iteration of a loop, or in the same
  function outside one.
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
| `fannkuch-redux`, `fasta` | 1.0× to 1.1× | arrays |
| `spectral-norm` | 1.7× to 1.9× | a tight loop that reads through several pointers |
| `binary-trees` | 13× to 21× | allocates and follows pointers, and nothing else |

The last one compares an arena that advances a pointer with an arena that also makes a record
and a shadow for each object and waits for the other threads before it uses them again. It uses
five times the memory. Threads take records in batches, and hand back those of a freed arena as
whole lists of 512 in one step: with a lock taken for each record, it would be many times slower.

Without views, `spectral-norm` takes 2.7×. GCC makes less of them than Clang, and its Safe build of
this program is a good deal slower. A program with its work in arrays and calls will hardly
notice a Safe build. One that builds trees all day will.

The checks have to be inlined, or the compiler keeps nothing about a pointer between two
accesses. What did not help: opening the views before a loop instead of at the first access, and
slow paths that keep all registers, which is wrong besides if the caller uses AVX.

## Testing it

- `tests/conformance/safe/` has one small program for each kind of error that must trap, and for
  each correct use, of C libraries above all, that must not.
- The conformance suite also runs as Safe builds, with GCC and with Clang: a correct program
  must print the same in every mode.
- The tests of the `etc` libraries run as Safe builds. SQLite, OpenSSL and libyaml keep
  pointers, return them and call back in ways that no small test would think of. SQLite and
  libyaml are tested once more built with AddressSanitizer, which found a connection that a
  test never closed.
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
