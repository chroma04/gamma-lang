# 14. Interoperating with C

[Contents](README.md) · [Previous: Safety](13-safety.md)

Gamma is meant to replace C, but nobody rewrites a whole ecosystem in a day. This chapter covers the bridge: calling C libraries, being called from C, laying out data the way C expects, and the low-level tools (global state, atomics, volatile access) that systems code needs. Everything here that steps outside Gamma's checked model is marked by the `Sys` effect, so a signature tells you where the boundary is.

## C-compatible types

A type can appear in a foreign signature or an exported function only if it is *C-compatible*:

| Gamma | C |
| --- | --- |
| `u8 u16 u32 u64`, `i8 i16 i32 i64` | `uint8_t` ... `int64_t` |
| `u128`, `i128` | `unsigned __int128`, `__int128` (where the C ABI has them) |
| `usize`, `isize` | `size_t`, `ptrdiff_t` |
| `f32`, `f64` | `float`, `double` |
| `bool` | `_Bool` |
| `^T`, `^const T`, `[^]T`, `[^]const T`, `rawptr`, `cstring`, and `?` of each | `T *`, `const T *`, `void *`, `const char *` (nullable only when `?`) |
| `^fn(...) -> R` with C-compatible parts, effect set empty or `Sys` | function pointer |
| `[N]T` as a struct field | `T[N]` |
| `struct` of C-compatible fields (including `#packed`, `#align`) | `struct` with the same layout |
| `union` of C-compatible fields | `union` |
| `#bits(U)` struct | `U` |
| `()` as a return type | `void` |

Not C-compatible: enums with payloads, optionals of non-pointers, results, slices, tuples, arrays as parameters, second-class functions and continuations. Their layouts are Gamma's business, and putting them in a foreign signature would make a promise to C that Gamma does not keep. C's platform-dependent types (`int`, `long`, `size_t`, ...) are provided as aliases by the module `std/c`: `c_int`, `c_uint`, `c_long`, `c_char`, and so on. This chapter imports it as `c`:

```gamma
c :: import "std/c"
```

Struct layout is C's: fields in declaration order, each aligned to its own alignment, the size rounded up to the struct's alignment. So a struct with C-compatible fields has the same layout as the corresponding C struct, and `?^T` is a nullable C pointer. Such structs can also be passed and returned by value, exactly as C passes the corresponding struct:

```gamma
c :: import "std/c"

DivT :: struct {
    quot: c.c_int,
    rem: c.c_int,
}

libc :: foreign "c" {
    div :: fn(n, d: c.c_int) -> DivT needs not
}

div_demo :: fn() -> c.c_int {
    d := libc.div(17, 5);     // d.quot is 3, d.rem is 2
    d.quot + d.rem
}
```

## Calling C: `foreign`

A `foreign` block declares functions provided by a library. The block is bound to a name like a module, and you call its members through that name:

```gamma
c :: import "std/c"

libc :: foreign "c" {
    puts   :: fn(s: cstring) -> c.c_int
    printf :: fn(fmt: cstring, ...) -> c.c_int
    strlen :: fn(s: cstring) -> usize needs not     // trusted: performs no effects
    qsort  :: fn(base: rawptr, n, size: usize, cmp: ^fn(a, b: rawptr) -> c.c_int)
}
```

- `"c"` is the C standard library; other names are passed to the linker. `#link_name("sym")` on a member overrides the symbol name. `#callconv` selects another calling convention (see [Calling conventions](#calling-conventions-callconv)).
- Parameter and result types must be C-compatible. A `cstring` is a `[^]const u8`; a `c"..."` literal makes one. A regular `string` is a slice and is not NUL-terminated, so it never converts to a `cstring` by accident.
- **A foreign function needs `Sys`** unless you annotate it. An annotation with a smaller set, like `needs not` on `strlen`, is a *trusted assertion* by you that the C function touches nothing but its arguments. `needs not` is the empty set written out, and it is only allowed here: on a Gamma function, leaving out `needs` already means it needs nothing. It ends the signature; `needs not Alloc` is an error, because Gamma has no way to exclude one effect. The compiler does not verify it. Foreign functions are never evaluated at compile time regardless.
- A program that calls foreign functions runs only compiled (`gamma run`, `build`, `test`): the interpreter cannot call C, so with `--backend=interp` such a program (or test) is compiled and run natively. A package can bring its own C files and libraries with the `c-sources`, `include-dirs`, `libs` and `lib-dirs` keys of `gamma.toml`, which every build honours; see [Build settings](15-packages.md#build-settings).
- A *dependency* may declare foreign functions only if its entry in your `gamma.toml` says `foreign = true`; see [Dependencies that run C code](15-packages.md#dependencies-that-run-c-code-foreign).
- Variadic functions end in `...`. Arguments in the variadic position must be C-compatible scalars of at least `c_int` width for integers and `f64` for floats, and C's default argument promotions are not applied for you: convert explicitly.

```gamma fragment
main :: fn() needs Sys {
    _ = libc.puts(c"hello from C");         // the result must be dealt with: here, discarded
    n: c.c_int = 42;
    _ = libc.printf(c"%d\n", n)
}
```

`main` lists `Sys` because it calls foreign code. Note that `puts` writes to C's standard output directly, not through Gamma's `Out` effect, so a handler for `Out` does not see it. That is the sense in which `Sys` marks the edge of the model.

Narrowing at the boundary is never implicit. A Gamma `usize` length does not become a C `unsigned int` without you saying how:

```gamma
c :: import "std/c"

c_len :: fn(n: usize) -> c.c_uint => n.checked(c.c_uint) or trap("length does not fit")
```

(`T(x)` compiles only if `T` can hold every value of the type of `x`, even when the compiler could prove that this particular value fits. So whether a conversion is legal never depends on how clever that analysis is. Otherwise use `to`, `wrap`, `checked` or `sat`, as in [chapter 4](04-types.md).)

### Callbacks

A function pointer can be passed to C when its signature is C-compatible and its effect set is empty or `Sys`. Here C's `qsort` calls back into a Gamma comparator:

```gamma fragment
cmp_i32 :: fn(a, b: rawptr) -> c.c_int {
    x := a.cast(^const i32)^;               // rawptr -> ^const i32, then dereference
    y := b.cast(^const i32)^;
    if x < y { return -1 }
    if x > y { return 1 }
    0
}

sort_with_c :: fn() needs Sys {
    nums := [_]i32(5, 3, 9, 1);
    libc.qsort(&nums, nums.len, @size_of(i32), cmp_i32)
}
```

`&nums` converts to `rawptr` implicitly (any pointer does), and the named function `cmp_i32` converts to the required `^fn` type. Going back from `rawptr` to a typed pointer needs the explicit `cast`, which checks alignment. Gamma's own `sort()` and `sort_by()` do this without any of the casts, so prefer them in Gamma code.

### Strings from C

To use a `cstring` as a Gamma string, slice it with both bounds. A many-pointer slice needs both:

```gamma
to_string :: fn(s: cstring) -> string => s[0..s.cstr_len()]
```

The result shares memory with the C string; nothing is copied. `print` shows a `cstring` as an address, so convert it first.

## Being called from C: `#export`

`#export("sym")` gives a top-level function external linkage under the name `sym`, using the C ABI. Its signature must be C-compatible and its effect set must be empty or `Sys`, because C callers cannot supply handlers:

```gamma
#export("gm_checksum")
checksum :: fn(data: [^]const u8, len: usize) -> u32 {
    sum: u32 = 0;
    for i in 0..len {
        sum = sum +% u32(data[i])       // unchecked many-pointer indexing: C vouches for len
    }
    sum
}
```

On the C side this is `uint32_t gm_checksum(const uint8_t *data, size_t len);`. An exported function that needs effects installs its own handlers internally, using the default handlers of the core library (the specification's example installs `heap_allocator()`, `system_io()` and `system_output()` for this). A trap inside an exported function terminates the process; it does not return into C.

## Calling conventions: `#callconv`

Every function uses the target's C ABI unless told otherwise. `#callconv(.X)` picks a different convention:

- `.C` is the target's C ABI. It is the default, so writing it only documents the intent.
- `.SysV` and `.Win64` name the System V and Microsoft x64 ABIs. They exist only on x86-64 (`@target.arch is .X86_64`); on any other architecture they are errors. The C ABI of the supported x86-64 targets is System V, so `.SysV` means the same as `.C` there, and `.Win64` is the one that differs.

The attribute goes on a top-level function, on a foreign member, or on a `^fn` type:

```gamma fragment
// Gamma code that a Windows-ABI caller (a plugin host, say) calls back into.
#export("plugin_add")
#callconv(.Win64)
plugin_add :: fn(a: c.c_int, b: c.c_int) -> c.c_int => a + b

// A C function that uses the Microsoft x64 ABI.
host :: foreign "c" {
    #callconv(.Win64)
    host_log :: fn(msg: cstring)
}

// A callback of that convention.
Callback :: #callconv(.Win64) ^fn(code: c.c_int) -> c.c_int

register :: fn(cb: Callback) -> c.c_int => cb(0)
```

The convention is part of a function pointer's type. `plugin_add` used as a value has the type `#callconv(.Win64) ^fn(a: c.c_int, b: c.c_int) -> c.c_int`, and it does not convert to a plain `^fn` of the same signature or the other way round: calling through the wrong convention would corrupt the call, so the compiler refuses the assignment instead. For the same reason such a function can never become a second-class `fn` value, and `@fiber` and thread entry points accept only `.C` pointers.

A function with another convention must be an ordinary C-style function: top-level, non-generic, capturing nothing, with an effect set that is empty or `Sys`. Within Gamma, calls behave as always; the convention only changes how arguments and results travel across the machine boundary.

## Layout control

Attributes adjust struct layout. They are written directly before the `struct` keyword:

```gamma
WireHeader :: #packed struct {          // no padding, alignment 1
    tag: u8,
    length: u32,
}

Page :: #align(4096) struct {           // raise the alignment
    bytes: [4096]u8,
}

@static_assert(@size_of(WireHeader) is 5, "the wire header is five bytes")
@static_assert(@align_of(Page) is 4096, "Page must be page-aligned")
```

`@size_of`, `@align_of` and `@offset_of(S, field)` are compile-time constants, so `@static_assert` can pin a layout down ([chapter 11](11-compile-time.md)).

The fields of a `#packed` struct are read and written like any others, but you cannot take a pointer or slice into one whose type needs alignment above 1 (`&h.length` above), since such a pointer could be misaligned. Copy the field to a local first.

### Bit fields: `#bits`

C bit-fields have implementation-defined layout. Gamma's `#bits(U)` struct packs its fields into the unsigned integer type `U`, starting at the least significant bit, in declaration order, with exactly specified layout:

```gamma
Mode :: #bits(u16) struct {
    read, write, exec: bool,             // 1 bit each
    kind: u4,
    _: u9,                               // explicit padding (zero when constructed)
}

mode_demo :: fn() -> u16 {
    m := Mode(read: true, write: true, exec: false, kind: 3);
    u16(m)                              // 27: bits 0 and 1, and 3 in bits 3 to 6
}
```

The field widths must add up to the width of `U`. The struct has the size and alignment of `U`, and converting to and from `U` is plain `U(m)` and `Mode(u)` when every field is a `bool` or integer, so there are no casts. Bitwise operators (`&`, `|`, `~`) work on `#bits` structs whose fields are all `bool` or integers, fieldwise, through the underlying integer.

### Untagged unions and reinterpretation

`union { ... }` is C's `union`: all fields at offset 0, no tag, and no `match`. It is built with exactly one named field, and reading another field reinterprets the bytes:

```gamma
Word :: union {
    as_u32: u32,
    as_f32: f32,
}

float_bits :: fn(x: f32) -> u32 {
    w := Word(as_f32: x);
    w.as_u32
}
```

When you only need to reinterpret a value, the safer spelling is the `bits` method, which requires plain-data types of the same size, with no field private to another module, and can never create an invalid value: `x.bits(u32)`. Reading a `union` field whose type has invalid bit patterns (a `bool`, an enum, a pointer) is undefined behavior if the bytes are not a valid value of that type.

## Global variables

Top-level bindings are immutable. Mutable static storage exists only through `#global`, which exists mainly for C interop:

```gamma
#global request_count: u32 = 0

next_request :: fn() -> u32 needs Sys {
    request_count += 1;
    request_count
}
```

The initializer must be a compile-time constant, and **every read or write of a `#global` performs `Sys`**. That keeps functions without `Sys` free of hidden state, which is what makes compile-time evaluation and test handlers sound. Add `#thread_local` for one instance per thread. A `#global` declaration inside a `foreign` block declares a variable defined by foreign code, with no initializer.

## Threads and atomics

Gamma adopts the **C11 memory model**: existing knowledge and tools such as ThreadSanitizer apply unchanged. Threads come from the library (`std/thread`), which requires `Sys`. A thread starts from a function pointer taking a `rawptr` and begins with no handlers installed, so it installs its own. Handlers, second-class values and continuations cannot cross threads, because only function pointers and data can be passed. A **data race** (two accesses to the same location from different threads, at least one a write and one non-atomic, not ordered by happens-before) is undefined behavior.

Atomics are intrinsics that take a pointer and an explicit memory order: `.Relaxed`, `.Acquire`, `.Release`, `.AcqRel` or `.SeqCst`.

| Intrinsic | Result |
| --- | --- |
| `@atomic_load(p, order)` | the value |
| `@atomic_store(p, v, order)` | `()` |
| `@atomic_swap(p, v, order)` | the old value |
| `@atomic_cas(p, expected, new, success, failure)` | `?T`: `null` on success, the observed value on failure |
| `@atomic_add(p, v, order)`, `_sub`, `_and`, `_or`, `_xor`, `_max`, `_min` | the old value (wrapping arithmetic) |
| `@fence(order)` | `()` |

Atomics do not require `Sys`; they are memory operations on memory the function can already reach. A counter and a spin lock:

```gamma
increment :: fn(counter: ^u32) -> u32 {
    @atomic_add(counter, 1, .SeqCst)                // returns the previous value
}

lock :: fn(flag: ^u32) {
    while true {
        if @atomic_cas(flag, 0, 1, .Acquire, .Relaxed) is null { return }
    }
}

unlock :: fn(flag: ^u32) {
    @atomic_store(flag, 0, .Release)
}
```

Note that `@atomic_cas` reports *success* as `null` and failure as the value it saw, the opposite of what a "found" optional suggests; the type is `?T` so that the observed value is only available when the exchange failed.

## Volatile access and assembly

Memory-mapped I/O needs loads and stores that the compiler may not elide, merge or reorder. `@volatile_load(p)` and `@volatile_store(p, v)` do that; `p` points to an integer, float, pointer or `#bits` type. Both perform `Sys`. Getting a pointer from a hardware address is `n.to_ptr(P)`, which gives a `?P` that is `null` for address 0:

```gamma
UART_BASE: usize : 0x1000_0000

uart_ready :: fn() -> bool needs Sys {
    status := UART_BASE.to_ptr(^const u32) or return false;
    @volatile_load(status) & 1 is 1
}

uart_write :: fn(byte: u8) needs Sys {
    data := (UART_BASE + 4).to_ptr(^u32) or return;
    @volatile_store(data, u32(byte))
}
```

`@asm(template, outputs, inputs, clobbers)` provides inline assembly in the syntax of the target's GCC-compatible assembler, with GNU C's operand constraints. Outputs are pairs of a constraint and a pointer to the place written; inputs are pairs of a constraint and a value; clobbers are strings. Each list is `()`, a single entry, or a tuple of entries:

```gamma
add :: fn(a, b: u32) -> u32 needs Sys {
    r := a;
    @asm("addl %1, %0", ("+r", &r), ("r", b), "cc");  // x86-64
    r
}

barrier :: fn() needs Sys => @asm("", (), (), "memory")
```

It needs `Sys`, misusing it is undefined behavior, and it is never evaluated at compile time. The interpreter cannot run assembly, so such a program runs only through C. Use `when @target.arch is …` to provide each architecture's version.

## Freestanding programs

Firmware, kernels and boot code run without an operating system. When the C compiler targets none (`clang --target=x86_64-unknown-none-elf`, or an `arm-none-eabi-gcc`-style cross compiler that defines no `__linux__`, `__APPLE__`, `_WIN32` or `__FreeBSD__`), `@target.os` is `.Freestanding` and the program changes shape ([§3.7.1](../../gamma-spec.md)):

- There is **no `main`** (declaring one is an error). The entry points are `#export`ed functions, called by the startup code, an interrupt table or the host program the object is linked with.
- There are **no ambient defaults**. An exported function's effect set is empty or `Sys`, so it installs every handler its body needs: an allocator over a static buffer, an `Out` handler that writes to a serial port, a `Clock` handler that reads a timer register. The default handlers `heap_allocator()`, `system_io()` and `system_output()` do not exist; naming one is a compile error.
- A **trap** calls the function marked `#trap_hook`, of type `fn(msg: string, loc: SourceLocation) -> never needs Sys` (an empty effect set also works). It must not return; it typically halts or resets the machine. Without a hook a trap executes the target's trap instruction (`ud2` on x86-64, `brk` on AArch64). `#trap_hook` is an error on a hosted target, and a program has at most one.
- `gamma build` writes an **object file** (`<name>.o`, or the `-o` path) with the exported functions and the runtime support they use. It has no `main` and is linked by the target's own toolchain. `gamma run`, `test` and `bench` refuse a freestanding target, since there is nothing to run it on: tests run on the host, with test handlers standing in for the hardware, so leave `--target` out for them.

```gamma fragment
fixed_buffer :: import "std/fixed_buffer"

hw :: foreign "c" {
    uart_putc :: fn(c: u8)
    halt :: fn() -> never
}

#export("kernel_main")
kernel_main :: fn() needs Sys {
    // The program supplies what the operating system would have: output and memory.
    uart :: handler Out {
        write(bytes) => {
            for b in bytes { hw.uart_putc(b) }
        }
    };
    store: [4096]u8 = ---;
    fb := fixed_buffer.over(store[..]);
    with uart, trapping(fb.allocator()) {
        names := list(string);
        names.push("boot");
        print("hello from {} ({} entries)\n", "the kernel", names.len)
    }
}

#trap_hook
on_trap :: fn(msg: string, loc: SourceLocation) -> never needs Sys {
    // Report `msg` and `loc` on the serial port, then stop.
    hw.halt()
}
```

```text
$ gamma build --target=x86_64-unknown-none-elf kernel.gm        # writes kernel.o
$ nm -u kernel.o                                                 # memcpy, memset, uart_putc, halt
$ gamma build --target=thumbv7em-none-eabi kernel.gm            # for a Cortex-M4
```

What the object needs from outside is what the program declares `foreign` and the functions every freestanding toolchain provides: `memcpy`, `memmove`, `memset` and `memcmp`. It may also call the compiler's support routines (`libgcc` or `compiler-rt`: `__udivti3` for 128-bit division, 64-bit division and software floating point on a 32-bit core without an FPU).

32-bit microcontrollers work too: `--target=thumbv7em-none-eabi` (a Cortex-M4 or M7) or `--target=riscv32-unknown-none-elf`, compiled with clang. `usize` is 32 bits there, `@target.arch` is `.Arm` or `.Riscv32`, and `u128` and `i128` work as everywhere else: clang compiles them for such a target when asked (`gamma` passes `-fforce-enable-int128`), and the object carries the 128-bit division and conversion routines that 32-bit support libraries lack (weak, so that a library that has them wins). Link the object with the target's `libgcc` (`arm-none-eabi-gcc -mthumb -march=armv7e-m -print-libgcc-file-name` names it) or `compiler-rt` builtins, as for C code. gcc cannot build for these targets, since it has no `__int128` on them, and 32-bit x86 is not supported, because its C ABI aligns 8-byte values in structs to 4 bytes.

The runtime inside the object has no standard C library, no heap, no threads and no files. Formatted output (`print`, `{}`, `{:.2}`) is built into the object and borrows scratch space from a 16 KiB static arena (`-DGM_SCRATCH_SIZE=…` through `CFLAGS` changes the size); a `#thread_local` global is an ordinary global, since there is one thread. Fibers (`with … on`, [chapter 12](12-fibers.md)) work on x86-64, AArch64, s390x, 32-bit Arm (Cortex-M0 included) and RISC-V (32-bit and 64-bit), using stacks the program provides (the runtime keeps up to 32 fibers, `-DGM_MAX_FIBERS=…`); Debug builds have no guard pages, no leak reports and no record of which allocator owns a block.

Atomics (`@atomic_…`) of up to 32 bits are single instructions or short loops there, and an object for a core without them brings its own. 64-bit atomics are in the object too, because no Cortex-M or 32-bit RISC-V core has instructions for them and a bare-metal toolchain has no `libatomic`. They turn interrupts off for a few instructions, so they are atomic for interrupt handlers and, on cores with exclusive or `lr`/`sc` instructions, for other cores that use them; the program must run privileged (machine mode on RISC-V), as firmware usually does. The routines are weak: link your own `__atomic_load_8` and its relatives to replace them, for instance under an operating system that runs tasks unprivileged.

The object is compiled with the compiler's default code model, so pass the options your environment needs in `CFLAGS` (`-mno-red-zone` for a kernel that handles interrupts on the stack it runs on, `-mcmodel=kernel`, `-fPIE`, `-mgeneral-regs-only`, …). The build writes `<name>.c` next to the object, the C source that was compiled.

## Where the safety net ends

Everything in this chapter that crosses into C or bypasses the checks puts a contract on you: violating a foreign function's contract, or the foreign function's own undefined behavior, is undefined behavior in your program. The structure of the language keeps that confined and visible: `Sys` appears in the signature of every function that reaches outside the model, C-compatible types are an explicit subset, and the checked world sits in between. Safe builds follow the same line: they check every access that Gamma code makes, and nothing that C code does ([chapter 13](13-safety.md#safe-builds)).

> **Common mistakes.**
>
> - **Forgetting `Sys`** on a function that calls a foreign function or touches a `#global`.
> - **Passing a Gamma `string` as a `cstring`.** Use a `c"..."` literal, or a buffer you have NUL-terminated.
> - **Implicit narrowing** (`usize` to `c_uint`). Use `.to(...)`, `.checked(...)`, `.wrap(...)` or `.sat(...)`.
> - **Putting a slice, tuple, optional or result in a foreign signature.** Pass a `[^]T` pointer and a `usize` length instead.
> - **Variadic arguments of the wrong width.** Convert integers to at least `c_int` width and floats to `f64` yourself.
> - **Annotating a foreign function `needs not` when it is not pure.** The compiler trusts you.

## Summary

- Foreign functions are declared in a `foreign` block and need `Sys` unless you assert otherwise.
- Only C-compatible types may cross; `std/c` provides `c_int` and friends; `?^T` is a nullable C pointer.
- `#export` exposes a Gamma function with the C ABI; its effects must be empty or `Sys`.
- `#callconv(.Win64)` (x86-64 only) selects another ABI for a function, a foreign member or a `^fn` type; it is part of the pointer type.
- `#packed`, `#align(n)`, `#bits(U)` and untagged `union`s control layout; `x.bits(T)` reinterprets plain data.
- `#global` is mutable static storage and costs `Sys`; atomics follow C11 and do not.
- Volatile loads and stores are for hardware registers.
- A freestanding target (`@target.os` is `.Freestanding`) has no `main` and no default handlers; `gamma build` writes an object file of the `#export`ed functions, and `#trap_hook` takes over traps.

You have now seen the whole language. The [specification](../../gamma-spec.md) is the place to look for exact rules, and the [design documents](../design/README.md) explain the reasoning behind them.

For the full rules, see [§19 Interoperability and low-level facilities][s19] and [§5.10-5.11 on layout, enums and unions][s5] in the specification.

[s5]: ../../gamma-spec.md#5-types
[s19]: ../../gamma-spec.md#19-interoperability-and-low-level-facilities
