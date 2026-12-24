# 9. Memory

[Contents](README.md) · [Previous: Iteration](08-iteration.md) · [Next: Generics](10-generics.md)

Gamma manages memory the way C does: you decide where objects live and when they die. What changes is that allocation is explicit, checked in function signatures, and replaceable by the caller. There is no garbage collector, no ownership system and no destructor magic, and also no `malloc` that any function can call without telling you.

## Where objects live

| Storage | Created by | Lives until |
| --- | --- | --- |
| static | string literals, top-level constants, `#global` | program exit |
| automatic | locals, parameters, temporaries | the end of the enclosing block |
| fiber stack | locals of code running on a fiber ([chapter 12](12-fibers.md)) | as automatic |
| allocated | an allocator | freed through the same allocator |

Automatic storage works exactly as in C, and so does the danger: a pointer to a local is invalid once the block ends. Gamma does not track lifetimes in general, but it rejects the cases it can see for certain at compile time: returning `&x`, `x[..]` or a slice of a local or parameter of the function being returned from, and using a pointer after the local it points into has ended (see [Dead values](#dead-values) below).

```gamma error
bad_slice :: fn() -> []u8 {
    local: [16]u8 = ---;
    return local[..]          // error: returns a slice of a local variable
}
```

Using a dangling pointer that the compiler cannot see is one of the few sources of undefined behavior ([chapter 13](13-safety.md)); Debug builds poison dead stack frames and freed memory to catch some such uses, and Safe builds catch all of them.

Many programs need no heap at all. A fixed buffer on the stack is an ordinary array, and a slice of it is an ordinary slice:

```gamma
format_into :: fn(out: []u8) -> usize {
    msg :: "ok";
    n := msg.len;
    if n > out.len { n = out.len }
    out[0..n].copy_from(msg[0..n]);
    n
}

stack_demo :: fn() -> usize {
    scratch: [64]u8 = ---;
    format_into(scratch[..])
}
```

## Allocators and the `Alloc` effect

An `Allocator` is a first-class handle: a pointer to some state plus a table of three functions (allocate, resize, free). The **`Alloc` effect** supplies the *current* allocator, through its operation `current: fn() -> Allocator` (called as `Alloc.current()`), and decides what running out of memory means, through its other operation, `exhausted` (below). The ambient default for `Alloc` is the system heap, so `main` can simply list `Alloc` and allocate; tests get a heap that reports leaks.

The core functions that allocate perform `Alloc`, which is why you see `needs Alloc` in signatures:

| Function | Meaning |
| --- | --- |
| `new(init)` | allocate one `T` holding `init`, giving a `^T` |
| `make(T, n)` | allocate `n` uninitialized `T` (plain-data `T` only), giving a `[]T` |
| `make_fill(n, x)` | allocate `n` copies of `x`, for any `T` |
| `make_aligned(T, n, align)` | like `make`, with a larger alignment |
| `free(s)` | release a slice from `make` or `make_fill` |
| `free_aligned(s, align)` | release a slice from `make_aligned`, with the same `align` |
| `destroy(p)` | release a pointer from `new` |

Each of these returns what it allocated; running out of memory is handled elsewhere (below), so there is nothing to check at the call:

```gamma
Point :: struct { x, y: i32 }

heap_demo :: fn() needs Alloc + Out {
    p := new(Point(x: 1, y: 2));
    defer destroy(p);                   // release on every path out
    p.x += 10;

    buf := make(u8, 256);           // uninitialized; fine for plain data
    defer free(buf);
    buf.fill(0);

    print("{} {}\n", p.x, buf.len);   // 11 256
    return
}
```

A few details:

- `new(T: Point, ---)` leaves the object uninitialized, and `make` returns uninitialized storage (Debug builds fill it with `0xAA`), so both are restricted to plain-data types. For anything else, such as `bool`, pointers or another module's struct with a private field, use `make_fill`: `flags := make_fill(8, false)`. The element type of `new` and `make_fill` comes from the value you give, so it is written (by name, `T: u8`) only when a literal would pick the wrong one: `make_fill(T: u8, 64, 0)`.
- `free` and `destroy` must receive exactly what the allocator returned. Freeing an empty slice does nothing.
- If the allocation fails, the `defer` after it is never reached, so you never free what you did not get. When a function allocates something to *return* to its caller, use `errdefer` instead of `defer`, so the memory is released only if a later step fails or runs out of memory ([chapter 3](03-control-flow.md)).

The `defer` right after acquisition is Gamma's standard replacement for the `goto cleanup` ladder. Nothing runs implicitly: a value that is not freed stays allocated.

> **Common mistake.** Gamma has no move semantics or destructors, so values copy bitwise like in C. Copying a struct that holds a pointer copies the pointer; freeing through both copies is a double free, which is undefined behavior (Debug builds detect it).
>
> ```gamma
> double_free :: fn() needs Alloc {
>     a := list(u8)
>     b := a                  // b shares a's storage
>     a.deinit()
>     b.deinit()              // undefined behavior: freed twice
>     return
> }
> ```

## Swapping the allocator

Because `Alloc` is an effect, the caller decides where memory comes from. `Allocator` is itself a handler for `Alloc` (the core library declares `handler Alloc for Allocator`), so any `Allocator` value can be used in a `with`:

```gamma
make_in :: fn(a: Allocator, n: usize) -> []u8 needs Alloc {
    with a { make(u8, n) }              // allocated from `a`, whatever the context is
}
```

`make_in` allocates from the allocator it was given, not the current one; it still declares `Alloc`, because what running out means is up to its caller (below). This is how arenas and fixed-buffer allocators work: some library provides a value of type `Allocator`, and you install it for a region of code. The core library itself defines no arena type, but `std/arena` (`a := arena.new()`, then `a.allocator()`, released all at once by `a.deinit()`) and `std/fixed_buffer` (`fixed_buffer.over(store[..])` on a buffer you own) do. Here `arena` is such an `Allocator`:

```gamma
scratch_demo :: fn(arena: Allocator) needs Alloc {
    names := list(string);              // captures the current allocator: the heap
    defer names.deinit();
    with arena {
        tmp := make(u8, 256);       // from the arena
        tmp.fill(0);
        names.push("ada")           // still grows on the heap
    }
}
```

`new`, `make` and `free` always use whatever allocator is current at the call, which suits memory that dies inside the `with` that provided it. **Long-lived structures capture their allocator when they are constructed** and use that same handle for every later operation. `names` above was created outside the `with arena`, so `push` keeps growing it on the heap even inside the block. That is the design that prevents the C bug of freeing memory through a different allocator than the one that produced it. Debug builds additionally tag every allocation with its allocator and trap on a mismatch.

## Running out of memory

When an allocator cannot provide a block, the function that asked performs `Alloc.exhausted(size, align)`, an `esc` operation ([chapter 7](07-effects.md)): it does not return, and the `Alloc` handler decides what happens. That is why `push` needs `Alloc` even though a list grows from its own allocator, and why none of these calls has an error to check. The handlers you meet:

- **The default of `main`** is the heap, trapping when it runs out, with a trap report. A test that runs out of memory fails.
- **An `Allocator` in a `with`** changes where memory comes from and passes running out on to the handler outside. A library that switches to an arena internally cannot change what its caller decided.
- **`trapping(a)`** is `a`, trapping when it runs out: for code that has no `Alloc` handler outside it, such as an exported function, or a function with no effects that grows a structure it owns (`with trapping(q.allocator()) { q.push_back(x) }`).
- **A handler of your own** can recover. Its `exhausted` clause leaves the `with` with `break`; every function in between unwinds through its `defer` and `errdefer` statements, so half-built structures are released as if an error had been returned:

```gamma fragment
serve_one :: fn(req: Request, res: ^Response) -> bool needs Alloc {
    return with (handler Alloc {
        current() => Alloc.current(),
        exhausted(size, align) => break false,   // answer 500 instead
    }) {
        handle(req, res);
        true
    }
}
```

The core function `out_of_memory(f)` is that handler, packaged: it runs `f` and tells you whether it ran out (`if out_of_memory(fn() { load(big) }) { … }`).

A function without `Alloc` in its effect set does not allocate through the current allocator, though it may allocate through an `Allocator` value it was handed. So `needs Alloc` in a signature is a reliable "this function may allocate" marker.

This makes **one arena per phase** the natural shape for most programs, which allocate in phases: read a file, build a structure, print a result, forget all of it. The code of the phase allocates through `Alloc` without caring where the memory comes from, nothing in it needs a `deinit` of its own, and the arena frees everything at once:

```gamma fragment
arena :: import "std/arena"

main :: fn() needs Alloc + Out {
    a := arena.new();
    defer a.deinit();
    with a.allocator() {
        ws := words("one two three");   // a List(string) built with push, never freed
        print("{} {}\n", ws.len, ws.last() or "")
    }
}
```

## `List` and hash maps

The core library provides one container, `List(T)`, the growable array; the standard library adds a hash map (`std/collections/hash_map`) and the other collections of [chapter 16](16-standard-library.md#collections). All of them capture the current allocator at construction and never perform `Alloc` afterwards. None is magical: they are structs with ordinary functions, called with method syntax. A `List` declares its slice of elements `using items: []T` ([types](04-types.md)), so the list itself is indexed, sliced, iterated and passed where a slice is expected: `names[0]`, `names.len`, `for name in names`, `names.sort()`, `str.join(names, ", ")`. The `items` field is there to name when you want the slice as a value of its own.

```gamma
hm :: import "std/collections/hash_map"

list_demo :: fn() needs Alloc + Out {
    names := list(string);              // constructed with the current allocator
    defer names.deinit();
    names.push("ada");                  // grows from the allocator the list captured
    names.push("grace");
    for name in names {                 // a list is used as its items
        print("{}\n", name)
    }
    if last? = names.pop() {            // pop returns ?T
        print("popped {}\n", last)
    }
}

map_demo :: fn() needs Alloc + Out {
    ages := hm.hash_map(string, u32);
    defer ages.deinit();
    ages.put("ada", 36);
    ages.put("grace", 45);
    if age? = ages.get("ada") {         // get returns ?V
        print("ada is {}\n", age)
    }
    _ = ages.remove("grace");           // remove returns the old value, if any
    return
}
```

The element and key types are written explicitly where the compiler cannot infer them (`list(string)`, `hm.hash_map(string, u32)`). `List(T)` has a public `items` slice (so `items.len` is the length) and private bookkeeping fields. A map hashes keys with the language's structural `@hash` and compares them with `is`; the key type must support `is`. A custom hash and equality can be supplied as parameters of the type with `hm.hash_map_with`; see [chapter 10](10-generics.md). Every map hashes with the same fixed seed unless given one, so runs repeat exactly; a map whose keys come from outside (an attacker may pick keys that collide) takes a secret one, `hm.hash_map(string, u32, seed: random.next_u64())`.

Besides `put`, `get` and `remove`, a map has `contains(k)`, `len()`, `clear()` (which keeps the storage) and `entries()`, an iterator over `(key, value)` pairs in an unspecified order: `for e in ages.entries() { print("{} {}\n", e.key, e.value) }`.

`get` returns a copy of the value. To update a value in place, `get_ptr(k)` returns a `?^V` pointing into the map, and `entry(k, default)` stores `default` if `k` was absent and returns an `Entry`, whose `value` field points at the stored value, which makes counting a one-liner. A pointer is valid until the next insertion or removal:

```gamma fragment
counts := hm.hash_map(string, u32);
defer counts.deinit();
for w in words {
    c := (counts.entry(w, 0)).value;
    c^ += 1
}
if p? = counts.get_ptr("ada") { p^ = 0 }
```

That map stores the slices it is given. When the words live in a buffer that is reused (a line reader's, for instance), the map must own copies of its keys, or the keys change under it. The entry also says whether the key was found (`found`) and points at the stored key (`key`), so a copy is made only for a new word, and `remove_entry(k)` hands the stored key back for freeing:

```gamma fragment
e := counts.entry(word, 0);
if not e.found { e.key^ = dupe(word) }    // the map now owns this copy
e.value^ += 1;
...
for k in counts.keys() { free(k) }            // release the owned keys before deinit
```

`keys()` and `values()` iterate like `entries()`. To sort them, collect them into a list: `names.collect(fn() => counts.keys())`, then `names.sort()`.

A `List(u8)` doubles as a growable string. `write` appends formatted text with the same templates as `print`, and `into_slice` hands the bytes over as one allocation, released with `free`:

```gamma fragment
out := list(u8);
out.write("{:<8}{:>6}\n", name, total);
report := out.into_slice();
defer free(report)
```

`dupe(s)` copies any slice into a new allocation, and `str.format(template, args)` from `std/str` formats straight into one, for a message that is kept, such as a diagnostic. To produce a lot of output, build it in a `List(u8)` and hand it to `Out.write(out.items)` once: many small `print` calls are much slower than one large write.

Because maps compare with `is`, a float key never finds a NaN, as `nan is nan` is false. Key such maps by `x.bits(u64)` instead.

### Lists, copies and pointers

A `List` keeps its elements in one block and moves them to a larger block when it grows, so a slice or a pointer into `l.items` is valid only until the next `push` (and a map's `get_ptr` until the next insertion). That includes the place of an assignment, which is evaluated *before* the right side (§4.7):

```gamma fragment
l.decls[id].state = l.import_decl(…);   // wrong if import_decl pushes to l.decls

state := l.import_decl(…);                    // compute the value first, then store it
l.decls[id].state = state
```

Likewise, keep an index rather than `p := &l[i]` across a call that may add to `l`.

A `List` or a hash map is itself a small struct: a slice of its elements, a count or capacity, and its allocator. Assigning it copies that struct, not the elements, so the copy shares the elements but has its own length. Reading through a copy is fine, but `push`, or any method that takes `^T`, changes only the copy. To work on a list kept in a larger structure, take its address: `t := &cx.table`, not `t := cx.table`. `gamma lint` reports a copy that is changed as if it were the original (rule `mutated-copy`).

A loop variable, and a name a pattern binds, hold a *copy* of the element or payload in a slot that is reused. A pointer to one is fine for a call, but stored, it points at whatever the next iteration puts there:

```gamma fragment
for e in exprs { terms.push(&e) }            // wrong: every pointer is to `e`
for i in 0..exprs.len { terms.push(&exprs[i]) }
```

Storing such an address where it certainly outlives the binding is a compile error (§15.1), and `gamma lint` reports a call like `push` that may keep it. When the data has no stable place (a payload bound by a pattern), keep a copy of the value instead. The same goes for a slot about to be overwritten: a function that keeps the pointer it is given must not be handed the address of the slot that receives its result. `args[0] = wrap(&args[0])^` makes the kept pointer see the new value; `args[0] = wrap(new(args[0]))^` gives the old value a place of its own.

### Structures that refer to each other

Graphs, trees with parent links and tables of entities refer to their parts, and pointers between parts break as soon as their list grows. Store indices instead: a node is `nodes[i]`, and its edges are lists of indices. An index survives every `push`, and the bounds check still guards it. When parts are also removed and their slots reused, an old index silently names the new occupant; pair the index with a generation that the slot counts up on each removal, and an old handle is detected instead:

```gamma test
/// A handle: a slot's index, and the generation of the slot when the handle was made.
Handle :: struct { index: u32, gen: u32 }

Slot :: struct(T: type) { gen: u32, value: ?T }

Pool :: struct(T: type) {
    slots: List(Slot(T)),
    free: List(u32),
}

pool :: fn(T: type) -> Pool(T) needs Alloc => Pool(T)(slots: list(Slot(T)), free: list(u32))

deinit :: fn(T: type, p: ^Pool(T)) {
    p.slots.deinit();
    p.free.deinit()
}

add :: fn(T: type, p: ^Pool(T), v: T) -> Handle needs Alloc {
    if i? = p.free.pop() {
        p.slots[i].value = v;
        return Handle(index: i, gen: p.slots[i].gen)
    }
    p.slots.push(Slot(T)(gen: 0, value: v));
    Handle(index: (p.slots.len - 1).to(u32), gen: 0)
}

/// The value of `h`, or null once it was removed (even if its slot was reused).
get :: fn(T: type, p: ^const Pool(T), h: Handle) -> ?T {
    s := p.slots.get(usize(h.index)) or return null;
    if s.gen is not h.gen { return null }
    s.value
}

remove :: fn(T: type, p: ^Pool(T), h: Handle) needs Alloc {
    if p.get(h) is null { return }
    p.slots[h.index] = Slot(T)(gen: h.gen +% 1, value: null);
    p.free.push(h.index)
}

test "a handle to a removed value is stale" {
    p := pool(string);
    defer p.deinit();
    ada := p.add("ada");
    p.remove(ada);
    alan := p.add("alan");
    expect(alan.index is ada.index);
    expect(p.get(ada) is null);
    expect(p.get(alan)? is "alan")
}
```

`get` gives `null` for a removed value even after its slot was reused, and the slot keeps no pointer into anything, so nothing can dangle. The code is short and shaped by each program (what a slot holds, how removal works, whether a value lives in the slot or elsewhere), so the standard library leaves it to you.

## Nothing allocates behind your back

No language construct allocates heap memory. Closures capture by reference, so there is no environment to allocate. Continuations live on stacks that you provide. A `for` loop allocates nothing. String literals are static. Only a call to a function that performs `Alloc`, or one that is handed an `Allocator`, allocates. This is the property that lets you read a signature and know the cost.

It also makes leak checking practical. Tests run with a heap that notices leaks, so a missing `deinit` becomes a test failure:

```gamma
test "list of names" {
    names := list(string);
    defer names.deinit();
    names.push("ada");
    expect(names.len is 1)
}
```

Remove the `defer` line and the test fails with a leak report, which lists each block still allocated; blocks from `new`, `make`, `make_fill` and `dupe` come with the line that allocated them.

## Alignment and layout

Every object is aligned to at least its type's alignment, and allocators must honor any alignment up to the page size that you ask for: `make_aligned(T, n, align)`. `@size_of(T)` and `@align_of(T)` are compile-time intrinsics. Struct layout follows the C rules, so a struct allocated with `new` has exactly the layout C code would expect ([chapter 14](14-interop.md)).

## Dead values

When an object's lifetime ends, by `free`, `destroy` or the end of a local's scope, every pointer and slice into it is *dead*. You may overwrite a dead value and read its length or address, nothing else. Where a use is certainly of a dead value, on every path that reaches it, the compiler rejects it:

```gamma error
shouted :: fn(name: string) -> string needs Alloc {
    buf := dupe(name);
    defer free(buf);
    buf[0] = '*';
    return buf[1..]           // error: returned, but the deferred `free` frees `buf` first
}

reuse :: fn() needs Alloc + Out {
    buf := make(u8, 16);
    free(buf);
    print("{}\n", buf.len);  // fine: the length of a dead slice
    buf[0] = 1;               // error: `buf` is used after it was freed
    buf = make(u8, 16)        // fine: overwritten, alive again
}
```

The check follows each function body by itself and needs no annotations. It knows `free`, `free_aligned`, `destroy`, the ends of scopes and the contracts below; it sees through copies (`alias := buf; free(alias)` kills `buf` too), through `if` and `match` (a value freed on every branch is dead after them), and through `defer` and `errdefer`. It assumes alive whatever it cannot see: a value freed on only one path, or inside a call with no contract. So what it rejects is wrong on every path that reaches it, and it misses many mistakes; those are what Safe builds are for.

### Contracts: `#tied` and `#invalidates`

Two attributes on a function tell callers what it does to the memory its arguments reach. `#invalidates(l)` says a call may free or move the memory that `l` owns: the memory reached through the pointers stored in what `l` points to. `#tied(m)` says the result points into memory reached through `m`. The core containers declare them: `push`, `insert`, `extend`, `reserve` and `deinit` of a list, `put`, `remove` and `deinit` of a map, and `deinit` of an arena are `#invalidates`; a map's `get_ptr` and an arena's `allocator` are `#tied`. So a pointer into a list does not survive a `push`, even when the capacity happened to suffice:

```gamma error
grow :: fn() needs Alloc + Out {
    l := list(i32);
    defer l.deinit();
    l.push(1);
    p := &l[0];
    l.push(2);
    print("{}\n", p^);       // error: `p` is used after a call of `push`, which may move it
    p = &l[0];               // fine: taken again after the call
    print("{}\n", p^)
}
```

Memory allocated inside `with a.allocator() { … }` belongs to the arena `a`, so a slice of it is dead after `a.deinit()` (freeing one block of it leaves the others alive). Two lists in one struct are told apart (pushing to `t.a` leaves pointers into `t.b` alone), `clear` keeps the storage, and assigning a new list to `l`, or to a field of what a pointer leads to, leaves the old items alive. The check sees such a replacement where it is written or where a pointer to the place is passed to a call; take a pointer again after replacing what it points into by any other way. A contract can name a field below a parameter, for a type that reuses one buffer and keeps another: `std/csv`'s `next` is `#tied(r.fields)` and `#invalidates(r.buf, r.ends, r.fields)`, so a record kept across the next call of `next` is a compile error, while the header from `header()`, kept in other fields, stays usable. Your own functions need no contracts; add them to a library whose callers should be held to them, and the compiler uses them at every call (§15.7). `gamma lint --warn=missing-invalidates,missing-tied --fix` finds the functions whose bodies imply one and adds it. Without contracts, `gamma lint` still follows what the bodies of the functions you call do, and warns where a pointer may be stale on some path (`stale-element-pointer`).

## What can still go wrong

Gamma removes C's *implicit* memory hazards but not all of them. These are undefined behavior (§18.4) where the compiler cannot see them:

- using memory after it was freed, or after its stack frame ended (the certain cases are compile errors, above);
- freeing through the wrong allocator, or twice;
- out-of-allocation pointer arithmetic or a many-pointer access out of bounds;
- a data race.

Checked builds check local facts (array bounds, overflow, unwraps) but do not track lifetimes; Debug builds poison freed memory and tag allocations, which catches a lot but costs time. Safe builds turn most of the errors above into traps. See [chapter 13](13-safety.md).

Safe builds protect whole allocations, not pieces of them: an allocator that carves many objects out of one big block protects only the block, so an overrun from one object into its neighbor goes unnoticed. For that reason `std/arena` tells the checks about each allocation it makes, so every object in an arena is protected in Safe builds. An allocator you write does the same with `@heap_part` ([chapter 13](13-safety.md#allocators-of-your-own)).

## Summary

- Memory comes from static data, the stack, or an allocator; allocating functions say `needs Alloc`.
- Pair every acquisition with a `defer` (or `errdefer`) right after it.
- The caller can swap the allocator with `with`; long-lived containers remember the allocator they were created with.
- No construct allocates implicitly, and there is no ownership tracking: the compiler rejects only the uses after `free` or a scope's end that are certain, so the rest of use-after-free and double frees remain your responsibility (with Safe and Debug builds and tests to help).

Next, [chapter 10](10-generics.md) covers generic code.

For the full rules, see [§15 Memory and allocation][s15] and §21.2 and §21.5 of [§21 The core library][s21] in the specification.

[s15]: ../../gamma-spec.md#15-memory-and-allocation
[s21]: ../../gamma-spec.md#21-the-core-library
