# 13. Safety, checks and undefined behavior

[Contents](README.md) · [Previous: Fibers](12-fibers.md) · [Next: Interoperating with C](14-interop.md)

C leaves a long list of things undefined: signed overflow, out-of-range shifts, reading uninitialized integers, indexing past the end of an array, null dereference. Compilers use that freedom to delete your safety checks. Gamma's goals are to be *sensible*, then *fast*, and the safety design follows from that order: operations have meaning, checks have a single uniform rule, and undefined behavior is confined to a short, closed list that is hard to hit by accident.

## Build modes

A conforming implementation provides three build modes, and may provide a fourth, Safe. They differ only in what happens when a check fails and in diagnostics extras; a program that triggers no failing check and no undefined behavior behaves the same in all of them.

| Mode | Optimized | Checks | Extras |
| --- | --- | --- | --- |
| **Debug** | no | all | poisoned memory, allocation tags, fiber guard pages, leak-checking tests |
| **Checked** (for releases) | yes | all | none |
| **Safe** (optional) | yes | all, and every memory access | memory errors trap ([below](#safe-builds)) |
| **Fast** | yes | none, except integer division | none |

The one rule behind every check (§18.1): **it traps in Debug, Checked and Safe builds and is removed in Fast builds.** There is no syntax to disable a check locally; the way to remove checks is to choose Fast for the whole build. Implementations also remove checks they can prove cannot fail, in every mode; the design expects loops such as `for i in 0..xs.len { xs[i] }` and `for x in xs` to compile to check-free code in Checked builds (Appendix D.7 of the specification).

To see which checks stay where they cost the most, pass `--notes` to `gamma check`, `build` or `run`: it notes each bounds or slicing check of your package (not the standard library's) that stays inside a loop, and how many of the package's checks comparisons removed. A note means that nothing before the access shows that it is in bounds. For example, the index was compared with another slice's length, or changed after its comparison, or the comparison is not about the index itself (`while i + 1 < xs.len { xs[i + 1] }`). Rewriting the loop so that a comparison of the index with the length comes first (`for i in 1..xs.len { xs[i] }`) removes the check.

Your program can see the mode with `@target.mode` ([chapter 11](11-compile-time.md)). How you select a mode on the command line is up to the implementation; the reference tool takes `--mode=debug|checked|safe|fast` on `run`, `build`, `test`, `bench` and `repl`. The default is `debug`, except that `bench` defaults to `fast`.

## Checked operations

An operation with a precondition that is verified at run time in Debug, Checked and Safe builds, and assumed in Fast builds, is a **checked operation**. These are all of them:

| Operation | Condition checked | In Fast builds, on failure |
| --- | --- | --- |
| `+ - * <<` and unary `-` on integers (plain flavor) | no overflow | an unspecified value |
| shift by at least the width (any flavor) | amount less than the width | an unspecified value |
| `x.to(T)` between integer types | the value fits `T` | an unspecified value |
| `x.trunc(T)`, `.round`, `.floor`, `.ceil` from float to integer | in range, not NaN | an unspecified value |
| `x?` on an optional | not `null` | an unspecified value |
| `x!` on a result | not an error | an unspecified value |
| `a[i]` on arrays and slices | `i < len` | **undefined behavior** |
| slicing `a[lo..hi]` | `lo <= hi <= len` | **undefined behavior** |
| `p.cast(P)` | address aligned for `P` | undefined behavior on use |
| fiber stack overflow, `@min_stack` | enough stack | undefined behavior |
| continuation rules ([chapter 12](12-fibers.md)) | used once, by the right `with` | undefined behavior |
| `assert` | condition is true | removed |
| integer `/` and `%` | divisor is not 0; not `MIN / -1` | **always traps** |

A bounds check that cannot pass is a compile error instead: an index or slice bound written with literals and constants, past the end of an array (`a[4]` on a `[4]i32`, `buf[SIZE]` on a `[SIZE]u8`), or a slice whose constant bounds are reversed (`s[3..2]`). Bounds that are not constants are checked at run time as above.

An *unspecified value* is a valid value of the right type, so using it cannot cause undefined behavior by itself. A Fast-build overflow simply gives you some number. The consequence is that an optimizer can never use overflow to delete your own checks, which is the C failure mode.

Division is the exception to "checks vanish in Fast builds": dividing by zero and `MIN / -1` **trap in every mode**, since the hardware does.

### Pick the operation that says what you mean

The language gives you safe alternatives for nearly every checked operation, so you rarely need to rely on a trap:

```gamma
at :: fn(xs: []const i32, i: usize) -> i32 {
    xs[i]                            // traps if i >= xs.len (UB in Fast)
}

at_or_zero :: fn(xs: []const i32, i: usize) -> i32 => xs.get(i) or 0

add_checked :: fn(a, b: u8) -> u8 => a + b       // traps on overflow
add_wrap    :: fn(a, b: u8) -> u8 => a +% b      // wraps: 250 + 10 is 4
add_sat     :: fn(a, b: u8) -> u8 => a +| b      // saturates: 250 + 10 is 255
add_opt     :: fn(a, b: u8) -> ?u8 => a +? b     // null on overflow

small :: fn(big: u32) -> ?u8 => big.checked(u8)  // null if it does not fit
```

Use the plain flavor when overflow would be a bug in your program: the trap tells you at the source location. Use `+%` for hashes and ring counters, `+|` for clamping quantities, and `+?` when you want to react to overflow.

Division by zero is not recoverable at the operator, so check first or use a function that returns a result:

```gamma
divide :: fn(a, b: i32) -> ?i32 {
    if b is 0 { return null }
    if a is -2147483648 and b is -1 { return null }      // MIN / -1 overflows
    a / b
}
```

## Traps

A **trap** terminates the process at once. Debug and Checked builds first report the source location and reason on standard error. A trap is *not* an exception: it cannot be caught, it does not unwind, it does not run `defer` statements, and it never returns to any handler. Recoverable failure uses results and optionals ([chapter 5](05-optionals-and-errors.md)); a trap means "this program has a bug".

Debug builds (the default) also report how the program got there: each call leading to the trap, innermost first, with the function it lies in. Frames of the core library are left out, and a report of more than 20 calls is shortened to its first 10 and last 10, with a `  ... more calls` line between them:

```
trap: index 5 out of bounds for length 3
  at shapes.gm:12:9 in area
  called from shapes.gm:20:14 in total
  called from shapes.gm:31:19 in main
```

Running out of stack is a trap too, reported as `stack overflow`, however large the frames involved.

`trap(msg)` traps unconditionally in every build mode, and has type `never`, so it fits anywhere an expression is needed:

```gamma
level_name :: fn(n: u8) -> string => match n {
    0 => "low",
    1 => "high",
    _ => trap("level out of range"),
}
```

`assert(cond, msg)` is a checked operation: it traps on a false condition in Debug, Checked and Safe builds and is **removed in Fast builds, argument and all**. That means a condition with side effects behaves differently by mode:

```gamma
first_of :: fn(xs: []const u8) -> u8 {
    assert(xs.len > 0, "first_of needs a non-empty slice");
    xs[0]
}
```

> **Common mistake.** Never put the work you need inside `assert`. `assert(advance() is not null)` does not call `advance` in a Fast build. Compute the value first, then assert on the result.

`expect(cond, msg)` is for tests: a false condition fails the test. It is not a check that build modes remove; it performs the `Test` effect, described next.

## Tests

A `test` block is compiled only when building tests, runs with replacement handlers for the ambient effects ([chapter 7](07-effects.md)), and passes if it completes. It fails if it performs `Test.fail` (which `expect`, `expect_eq` and `ok` do when their check fails), a trap occurs, or the leak-checking allocator finds a leak.

Failing a test is itself an effect. A test body may perform `Test`, whose `fail` operation is an `esc`: it unwinds the test, running its `defer`s, and the test handler reports the failure with its location. `expect(cond)`, `expect_eq(actual, expected)` and `ok(result)` are ordinary functions that perform it. `ok` returns the success value of a result or fails the test with the error, so it is how a test uses functions that can fail; a test returns nothing, so `try` cannot propagate from it. Because `Test` is an effect, a helper can check things on a test's behalf, and its signature says so:

```gamma
str :: import "std/str"

check_sorted :: fn(xs: []const i32) needs Test {
    for i in 1..xs.len {
        expect(xs[i - 1] <= xs[i], "not sorted")
    }
}

test "sort" {
    xs := [_]i32(3, 1, 2);
    xs[..].sort();
    check_sorted(xs[..]);
    n := ok(str.parse_int(i32, "42"));
    expect_eq(n, 42)
}
```

```gamma
test "saturating arithmetic" {
    x: u8 = 250;
    expect(x +| 10 is 255);
    expect(x +% 10 is 4);
    expect(x +? 10 is null)
}

test "narrowing conversions" {
    big: u32 = 300;
    expect(big.checked(u8) is null);
    expect(big.sat(u8) is 255);
    expect(big.wrap(u8) is 44)
}
```

A failure runs the test's `defer`s, then reports the source location of the `expect`, `expect_eq` or `ok` that failed, the function it is in and the line itself; `expect_eq` also prints both values. Unlike a trap, it is an ordinary exit, so cleanup happens. Test names within a module must be distinct. Because tests replace `Out`, `Fs`, `Clock` and the rest, they are deterministic without any mocking code of your own.

`std/testing` goes further than one input at a time. `property` runs a body on many random inputs and, when one fails, looks for the smallest that still does; `fail_each_allocation` runs a body once for each allocation it makes, with that one failing, and checks that nothing leaks:

```gamma test
random :: import "std/random"
testing :: import "std/testing"

average :: fn(a, b: u8) -> u8 => a.min(b) + (a.max(b) - a.min(b)) / 2

test "the average agrees with wider arithmetic" {
    testing.property(200, fn() => {
        a := random.below(u8(255));
        b := random.below(u8(255));
        print("a = {}, b = {}\n", a, b);         // shown for the smallest pair that fails
        expect_eq(u16(average(a, b)), (u16(a) + u16(b)) / 2)
    })
}

test "a copy of a list leaks nothing when memory runs out" {
    _ = testing.fail_each_allocation(fn() => {
        xs := [_]i32(1, 2, 3);
        copy := dupe(xs[..]);
        defer free(copy);
        expect_eq(copy, xs[..])
    })
}
```

With `a / 2 + b / 2` for the average, the first test fails showing `a = 1, b = 1`: halving each number first loses both remainders. Reach for a property when the code has a law that holds for every input, such as "decoding gives back what was encoded" or "the fast version agrees with the simple one". [`examples/runlength.gm`](../../examples/runlength.gm) tests a small codec this way. A test that checks nothing passes whatever the code does; the lint [`test-without-check`](../lint.md) finds those.

## Undefined behavior: the closed list

Anything that is not on the following list is *defined*: it has a meaning, is unspecified, is implementation-defined, or traps (§18.4). In particular, **integer overflow, reading `---` storage, NaN handling and shift amounts never cause undefined behavior.** The complete list of operations that can:

1. Accessing an object outside its lifetime: use after `free`, or through a pointer to a dead local or fiber stack.
2. Accessing memory through a pointer that does not point to a compatible object, including misaligned access and a wrong `downcast_unchecked`.
3. Out-of-bounds indexing or slicing in Fast builds, any many-pointer access outside its allocation, pointer arithmetic that leaves an allocation (other than one past the end), and subtracting or comparing many-pointers into different allocations.
4. Writing to a constant, a string literal, or other read-only static memory through a pointer obtained by `cast` from a `const` pointer.
5. Reading a `bool`, enum, optional, result, pointer or function pointer whose bytes are not a valid value of its type (reachable only through an untagged `union`, foreign code, `cast` or the `make_unchecked` of a `#soa` slice).
6. Freeing memory through the wrong allocator, or twice.
7. A data race ([chapter 14](14-interop.md)).
8. The Fast-build cases above marked undefined behavior.
9. Violating the contract of a foreign function, or the foreign function's own undefined behavior.
10. Volatile, atomic or assembly operations used against their stated requirements.
11. Calling a function through a function pointer re-typed (through an untagged `union` or foreign code) to a signature `cast` would not allow, or through a `cast` pointer with arguments the callee misuses.

You can see the pattern: almost everything on the list is a *memory* or *concurrency* error that cannot be checked cheaply, plus a few places where Fast builds drop a check. Arithmetic is never on it.

## What Checked mode does not check

Checked mode checks *local facts*: arithmetic, bounds, unwraps, alignment of casts, and the continuation rules. It does **not** check use-after-free, dangling pointers, wrong-allocator frees or data races at run time; in every mode, the compiler rejects only the uses of freed, ended or moved memory that are certain within one function, including a pointer into a list kept across a `push` ([chapter 9](09-memory.md#dead-values)). Telling these apart needs every pointer to know what it points to, which costs more than a release build should pay by default. Safe builds pay it (next section); Debug builds detect some of them with cheaper means.

Debug builds add the detection that is expensive:

- storage from `---`, freed allocations and dead stack frames are filled with recognizable patterns (`0xAA` for uninitialized, `0xDD` for freed), so stale data stands out;
- every allocation made with `new` or `make` is tagged with its allocator, and freeing it with `free` or `destroy` through a different one traps, reporting both call sites;
- every call checks that the stack (a fiber's or a thread's) has room, so running out of it traps instead of overwriting memory;
- tests use the leak-checking allocator.

A sensible workflow is to develop and test in Debug, run your tests (and untrusted inputs) under Safe where you can, ship Checked unless you have measured a cost, and use Fast only for code where you have convinced yourself (and tested under Debug) that no check can fire.

The compile-time evaluator ([chapter 11](11-compile-time.md)) always performs every check and detects undefined behavior regardless of build mode, so a check that would fail at run time fails the build instead when the code is evaluated at compile time.

## Safe builds

A Safe build (§18.7) performs every check of a Checked build and also checks every memory access. Each pointer carries, invisibly, the allocation it came from. An access traps unless it lies inside that allocation, the allocation is still live, and the access is permitted. That turns most of the undefined-behavior list into traps: use after free, a dangling pointer to a local whose block has ended or to a finished fiber's stack, a many-pointer access out of bounds, a double free, a write to read-only memory, and access through a pointer made from an integer with `to_ptr`. A data race still gives unspecified values, but it cannot corrupt memory.

This makes Gamma's type system *sound* in Safe builds: a program without foreign code or `@asm` does what the language defines, traps, or runs forever. In the other modes that holds only for programs that do nothing on the list above.

```gamma fragment
main :: fn() needs Out + Alloc {
    p := new(T: i32, 7);
    release(p);
    print("{}\n", p^)    // Checked: undefined behavior. Safe: traps.
}

release :: fn(q: ^i32) needs Alloc { destroy(q) }
```

(With `destroy(p)` written in `main` itself, the compiler sees the use after free and rejects the program, §15.6; a free inside another function is out of its sight.)

Built with `gamma build --mode=safe` (or run with `gamma run --mode=safe`), the program ends with a descriptive memory-safety trap (`trap: safe memory error: …`), the Gamma source location (`file:line:col`), and exit status 134, the same as any Gamma trap.

Safe builds need no special toolchain, only GCC or Clang:

- They work on every target, with fibers and threads, including freestanding objects and WASI.
- C libraries link directly, and callbacks work in both directions, also on threads that C started. `@asm` with pointer operands is rejected.
- The interpreter, which has its own memory checks, treats Safe as Checked.
- `@target.mode is .Safe` lets code adapt at compile time.

**Granularity.** Safe builds protect allocations, not pieces of them. An allocator that carves objects out of one big block protects only the block, so an overrun into the next object is not caught. `std/arena` therefore tells the checks about each allocation it makes, so they reach every object in an arena, and [your own allocator](#allocators-of-your-own) can do the same.

**C code.** Safe builds check Gamma's accesses, not C's. A pointer given to C must be live, and its object is kept until the call returns, but what C does with it is C's affair. A pointer from C into an object you gave it gets that object's bounds back. On 64-bit Linux, macOS and Windows, a pointer into a block that C allocated with `malloc` has the bounds of that block and traps once C has freed it. (On Windows that is a block allocated by C code linked into the program, not by a DLL; and a program linked statically with glibc keeps glibc's own `malloc`, whose blocks are not seen.) Other memory of C's (its variables, what it maps itself, and all of it on other systems) has no bounds and no lifetime that Gamma can know. Three details follow from this. When C fills an array of pointers in your memory, the first 4 KiB of the array are looked at after the call, or all of it if it held pointers before. A pointer that C stores deeper, behind another pointer, counts as C's own memory. And an object that you freed, but whose address C kept and hands back later, is C's memory too.

To check the C code as well, build the library with AddressSanitizer and link it into a Safe build. Each then checks its own side:

```text
$ gcc -fsanitize=address -g -fPIC -shared -o libfoo.so foo.c
$ CFLAGS=-fsanitize=address LDFLAGS="-fsanitize=address -L. -Wl,-rpath,." gamma test --mode=safe prog.gm
```

**Temporaries.** A local dies with its block, but the unnamed temporary behind `&f()` or a slice of an array value lives until the current iteration of the innermost loop ends (outside a loop, until the function returns), so a pointer to it that outlives its statement is not caught before then.

**Stacks.** A fiber runs on memory that the runtime allocates, not on the buffer given to `with … on` or `@fiber` (freestanding targets use the buffer), and overflowing a thread or fiber stack traps. A local whose address is taken carries a record of its lifetime, so deep recursion uses more stack than in Checked builds.

**Costs.** Every access through a pointer is checked, and every object that holds pointers has a second word for each of them. Programs that compute over arrays run at about the speed of a Checked build (`nbody`, `fasta`, `fannkuch-redux` and `mandelbrot` of `bench/game` take 1.0 to 1.1 times as long); tight loops that read through several pointers cost more (`spectral-norm`: 1.7 to 1.9 times); and programs that mostly allocate and follow pointers cost the most (`binary-trees`, whose Checked build only advances a pointer in an arena: 13 to 21 times). Freed memory is reused once every thread has passed a point where it cannot still be using it, so a program with threads needs somewhat more memory. Freestanding objects have room for 256 locals whose address is taken at a time, and compile with `-DGM_SAFE_LOCALS=n` for more. Safe is a tool for testing and for running untrusted inputs through code where memory safety matters more than peak speed, not a default.

### Allocators of your own

An allocator that hands out pieces of one block, such as an arena or a pool, names each piece with three intrinsics:

- `@heap_part(p, size)` returns a pointer to the `size` bytes at `p` that reaches only them. Hand that pointer out.
- `@heap_part_end(p)` ends a piece when it is given back: pointers to it are then dead, and ending it again traps as a double free.
- `@heap_parts_end(block)` ends all pieces of a block that you empty at once.

This pool of 64-byte slots keeps the free ones in a list:

```gamma test
Pool :: struct {
    block: [^]u8,
    used: usize = 0,                // slots handed out at least once
    free: List(usize),              // slots given back
}

SLOT :: 64
SLOTS :: 100

take :: fn(p: ^Pool) -> ?[^]u8 {
    i := p.free.pop() or p.used;
    if i is SLOTS { return null }
    if i is p.used { p.used += 1 }
    @heap_part(p.block[i * SLOT..SLOTS * SLOT].ptr, SLOT)
}

give :: fn(p: ^Pool, slot: [^]u8) needs Alloc {
    i := (p.block[0..SLOTS * SLOT].index_of_ptr(slot) or trap("not of this pool")) / SLOT;
    @heap_part_end(slot);
    p.free.push(i)
}

test "slots are reused" {
    block := make(u8, SLOTS * SLOT);
    defer free(block);
    p := Pool(block: block.ptr, free: list(usize));
    defer p.free.deinit();
    a := take(&p)?;
    a[0] = 1;                       // a[64] traps in a Safe build,
    give(&p, a);                    // and so does a[0] from here on
    b := take(&p)?;
    b[SLOT - 1] = 2;
    expect_eq(p.used, 1);
    give(&p, b)
}
```

In the other modes the intrinsics cost nothing: `@heap_part` returns its pointer and the other two do nothing. A few conditions apply in Safe builds:

- The pieces must start at multiples of `@align_of(rawptr)`, because the checks remember the pointers stored in each piece by whole words. An unaligned one stays part of its block.
- The block must come from the heap, or be a piece itself. In a buffer that is a local or a global, and on freestanding targets, the pieces stay part of the buffer.
- A piece cannot grow. `resize` in an `AllocVtable` should return `new <= old` under `when @target.mode is .Safe`.

## How Gamma avoids the C footguns

| C problem | Gamma |
| --- | --- |
| Signed overflow is UB | Defined: trap, wrap, saturate or `null`, your choice |
| Null pointer dereference | Pointers are never null; `?^T` must be unwrapped |
| Uninitialized reads | `---` is opt-in, only for plain data, and reads are never UB |
| Array overruns | Slices carry lengths; `a[i]` is checked |
| Implicit narrowing | Conversions are explicit and named |
| `x & 1 == 0`, `1 << n - 1` | Precedence errors are compile errors |
| `switch` fallthrough, forgotten cases | `match` is exhaustive with no fallthrough |
| Ignored error codes | Results must be handled or discarded with `_ =` |
| Hidden allocation | Allocation is an effect in the signature |
| Leaks and double frees | `defer`, tagged allocations, leak-checking tests (not eliminated) |

## Common mistakes

- **Relying on a plain `+` to wrap.** It traps in Debug, Checked and Safe builds and gives an unspecified value in Fast builds. Say `+%`.
- **Relying on `x?` and `x!` for expected failures.** Those are for "cannot fail here". Use `if`, `or` or `try` for failures you expect.
- **Side effects inside `assert`.** They disappear in Fast builds.
- **Believing a trap can be handled.** It cannot, and `defer` does not run.
- **Using many-pointers `p[i]` as if they were checked.** They are not; convert to a slice (`p[a..b]`) at the C boundary and use that.
- **Assuming Checked means memory-safe.** It does not track lifetimes. Test under Safe if memory safety matters.

## Summary

- One rule: every check traps in Debug, Checked and Safe builds and vanishes in Fast builds; only integer division always traps.
- Overflow is never undefined. Choose among `+`, `+%`, `+|` and `+?`.
- Traps end the process; they are not exceptions and skip `defer`.
- Undefined behavior is a closed list of memory and concurrency errors.
- Debug builds add poisoning, allocation tags and leak checks; Checked mode does not track lifetimes; Safe builds trap on memory errors in Gamma code.

Next, [chapter 14](14-interop.md) covers calling and being called from C.

For the full rules, see [§18 Safety, checks and undefined behavior][s18] of the specification.

[s18]: ../../gamma-spec.md#18-safety-checks-and-undefined-behavior
