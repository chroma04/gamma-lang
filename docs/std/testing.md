# Module `std/testing`

[All modules](index.md)

Tests on many inputs, and tests of what happens when memory runs out.

`property` runs a test body on many random cases. The body draws its input from `Rand`,
with `std/random` or anything else that performs it, and checks with `expect` as any
test does. The first case that fails is made smaller for as long as it still fails, and
the test then fails with the smallest case found, whose output is the only one shown.

`fail_each_allocation` runs a body once for each allocation it makes, with that one
failing, and checks that the memory allocated before it is released on the way out.

```gamma test
random :: import "std/random"
testing :: import "std/testing"

/// The pages that `rows` rows fill, 25 to a page.
page_count :: fn(rows: u32) -> u32 => (rows + 24) / 25

/// `n` squares, released with `free`.
squares :: fn(n: u32) -> []u32 needs Alloc {
    l := list(u32);
    errdefer l.deinit();                       // `push` may run out of memory
    for i in 0..n { l.push(i * i) }
    l.into_slice()
}

test "all rows fit on the pages" {
    testing.property(200, fn() => {
        rows := random.below(u32(1000));
        print("rows = {}\n", rows);            // shown for the case that is reported
        expect(page_count(rows) * 25 >= rows)
    })
}

test "squares releases its list when memory runs out" {
    n := testing.fail_each_allocation(fn() => free(squares(100)));
    expect(n > 1)
}
```

With `rows / 25` for the number of pages, the first test fails showing `rows = 1`.

###### Properties

- **The cases are the same on every run**: they depend on their number alone, so a
  failure repeats until it is fixed.
- **A case must depend on nothing but `Rand`** and values that do not change. A body
  that changes something outside it (a counter, a file) sees what the cases before it
  left.
- **Smaller means fewer draws, and smaller numbers**: the helpers of `std/random` give
  the start of their range for the smallest draw. For a list, draw before each element
  whether there is one, as `up_to` does, rather than a length first: an element can then
  be taken out of the middle.
- **A trap is not a failure that can be retried**: it ends the test's process, so the
  case is not made smaller. Run the property with `verbose: true` to see the output of
  every case; the last one is the one that trapped.

## Structs

### `Tracker`

```gamma
Tracker :: struct {
    pub allocations: usize = 0,
    pub live: usize = 0,
    pub fail_at: ?usize = null,
    // private fields omitted
}
```

An allocator that counts what it hands out, and can fail one allocation. It passes
every request on to the allocator that was current when it was made.

```gamma
testing :: import "std/testing"

test "a list that is filled again does not allocate" {
    t := testing.tracker();
    with t.allocator() {
        xs := list(u32);                   // grows from the tracker
        defer xs.deinit();
        for i in 0..100 { xs.push(i) }
        before := t.allocations;
        xs.clear();
        for i in 0..100 { xs.push(i) }
        expect_eq(t.allocations, before)
    }
    expect_eq(t.live, 0)
}
```

Fields:

- `allocations`: The number of allocations so far. A list that grows makes a new one each time.
- `live`: The bytes allocated and not yet released.
- `fail_at`: Fail the allocation with this number, the first being 0.

## Handlers

### `handler Alloc for ^Tracker`

```gamma
handler Alloc for ^Tracker needs Alloc
```

A pointer to a `Tracker` is an `Alloc` handler directly: `with &t { … }`.

## Functions

### `property`

```gamma
property :: fn(cases: usize, body: fn() needs Rand + Test + Out + Err, verbose: bool = false, loc: SourceLocation = @caller_location()) needs Alloc + Test + Out + Err
```

Runs `body` on `cases` random cases, and fails the test with the smallest failing case
it finds if one fails (see the module's description). The output of `body` is shown for
that case only, or with `verbose` for every case.

### `up_to`

```gamma
up_to :: fn(max: usize) needs Yield(usize) + Rand
```

Yields 0, 1, 2, … up to `max` times, drawing before each whether to go on: the number of
elements of a random list. Unlike a length drawn first, `property` can then take any
element out of a failing case, not only the last.

```gamma
random :: import "std/random"
testing :: import "std/testing"

test "sorting orders its elements" {
    testing.property(100, fn() => {
        xs := list(u8);
        defer xs.deinit();
        for _ in testing.up_to(20) { xs.push(random.below(u8(100))) }
        xs.sort();
        for i in 1..xs.len.max(1) { expect(xs[i - 1] <= xs[i]) }
    })
}
```

### `tracker`

```gamma
tracker :: fn() -> Tracker needs Alloc
```

A tracker over the current allocator.

### `allocator`

```gamma
#tied(t)
allocator :: fn(t: ^Tracker) -> Allocator
```

The `Allocator` handle of `t`, which must stay in place while the handle is used, and as
long as memory from it is.

### `fail_each_allocation`

```gamma
fail_each_allocation :: fn(body: fn() needs Alloc + Test, loc: SourceLocation = @caller_location()) -> usize needs Alloc + Test
```

Runs `body` with each of its allocations failing in turn, one in each run, and then with
none failing; gives the number of allocations of that last run. A run whose allocation
failed performs `Alloc.exhausted` (§15.2), which leaves `body`, running the `defer`s and
`errdefer`s on the way. The test fails if a run ends with memory that it allocated and
did not release.

The body allocates from a tracker, so it has to make what it tests itself: a list made
outside it grows through the allocator it was made with, whose allocations do not fail.
The time grows with the square of the number of allocations, so use small inputs.
