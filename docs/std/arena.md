# Module `std/arena`

[All modules](index.md)

An allocator that takes memory from a parent allocator in growing chunks
and gives it all back at once (§15.2).

```gamma test
arena :: import "std/arena"

test "an arena releases everything at once" {
    a := arena.new();                       // chunks from the current allocator
    defer a.deinit();                       // releases everything at once
    with a.allocator() {
        xs := list(u32);                    // no deinit: the arena owns the memory
        for i in 0..100 { xs.push(i) }
        expect_eq(xs.len, 100)
    }
}
```

## Structs

### `Arena`

```gamma
Arena :: struct {
    // private fields omitted
}
```

Allocates from chunks obtained from a parent allocator and releases them all at
once with `deinit`. Each new chunk is twice the size of the previous one (at least
4096 bytes, and large enough for the request). `free` and `resize` work only for the
most recent allocation (other blocks stay until `deinit`; shrinking is always allowed).

In Safe builds every allocation is an object of its own, cut out of its chunk, so that
using it after `free`, `reset` or `deinit`, or past its end, traps (§18.7).

## Handlers

### `handler Alloc for ^Arena`

```gamma
handler Alloc for ^Arena needs Alloc
```

A pointer to an `Arena` is an `Alloc` handler directly: `with &a { … }`.

## Functions

### `new`

```gamma
new :: fn() -> Arena needs Alloc
```

An empty arena whose chunks come from the current allocator.

### `allocator`

```gamma
#tied(a)
allocator :: fn(a: ^Arena) -> Allocator
```

The `Allocator` handle of `a`, which must stay in place while the handle is used.

### `deinit`

```gamma
#invalidates(a)
deinit :: fn(a: ^Arena)
```

Releases every chunk; the arena is empty again and can be reused.

### `reset`

```gamma
#invalidates(a)
reset :: fn(a: ^Arena)
```

Releases every allocation, like `deinit`, but keeps the most recent chunk (the
largest) for the allocations that follow, so an arena that is filled and emptied over
and over stops asking its parent for memory once its chunk is big enough. Blocks from
before the reset are dead (§15.6). `deinit` still releases the kept chunk.
