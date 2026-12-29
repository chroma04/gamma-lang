# Module `std/collections/hash_map`

[All modules](../index.md)

A hash map, with keys hashed by the structural `@hash` and compared with `is`.

```gamma test
hm :: import "std/collections/hash_map"

test "a hash map" {
    ages := hm.hash_map(string, u32);           // captures the current allocator
    defer ages.deinit();
    ages.put("ada", 36);
    expect_eq(ages.get("ada"), 36);
    e := ages.entry("bob", 0);              // stores 0 if "bob" is absent
    e.value^ += 1;
    total: u32 = 0;
    for kv in ages.entries() { total += kv.value }  // in no particular order
    expect_eq(total, 37)
}
```

A key type needs no code of its own: `hash_map(K, V)` requires `Eq(K)` and uses
`@hash` and `is`, which the language derives from the type's structure. A different
notion of equality is given as compile-time parameters of the type, with
`hash_map_with(K: string, u32, hash: fold_hash, eq: fold_eq)`; a custom `hash` must
agree with `eq` (keys equal under `eq` hash equally).

The methods (abbreviated: each takes the map type's parameters as leading compile-time
parameters, inferred from the receiver):

```text
put          :: fn(m: ^HashMap(…), k: K, v: V)
get          :: fn(m: ^const HashMap(…), k: K) -> ?V
get_ptr      :: fn(m: ^HashMap(…), k: K) -> ?^V
entry        :: fn(m: ^HashMap(…), k: K, default: V) -> Entry(K, V)
contains     :: fn(m: ^const HashMap(…), k: K) -> bool
remove       :: fn(m: ^HashMap(…), k: K) -> ?V
remove_entry :: fn(m: ^HashMap(…), k: K) -> ?(key: K, value: V)
len          :: fn(m: ^const HashMap(…)) -> usize
entries      :: fn(m: ^const HashMap(…)) needs Yield((key: K, value: V))
keys         :: fn(m: ^const HashMap(…)) needs Yield(K)
values       :: fn(m: ^const HashMap(…)) needs Yield(V)
clear        :: fn(m: ^HashMap(…))                  // keeps the storage
deinit       :: fn(m: ^HashMap(…))
```

A map keeps the allocator it was created with and grows from it; running out of memory
performs `Alloc.exhausted`, leaving the map as it was. `entries`,
`keys` and `values` visit the entries in an unspecified order, the same for all three.
A map must not change during an iteration. The pointers from `get_ptr` and `entry` are
valid until the next insertion or removal. When `entry` stores a new key (`found` is
false), the caller may replace the stored key through `key` with one equal to it, such
as a copy the map owns; `remove_entry` returns that key so it can be released.

The table uses open addressing, with a byte of each key's hash beside the slots, 16 of
which it compares at a time; lookups, insertions and removals take expected constant time.

**Keys chosen by an attacker.** A map hashes with a seed, by default the same fixed one
(`SEED`), so a program's maps behave the same on every run, but whoever chooses the keys
(the fields of a request, say) can then choose many that collide, and each operation
takes time proportional to their number. Where that matters, give the map a secret
seed, drawn from `Rand` when it is created:

```gamma test
hm :: import "std/collections/hash_map"
random :: import "std/random"

test "a map with a secret seed" {
    fields := hm.hash_map(string, string, seed: random.next_u64());
    defer fields.deinit();
    fields.put("host", "example.com");
    expect_eq(fields.get("host"), "example.com")
}
```

The order of `entries` then differs from run to run. `@hash` is built for speed, not as
a keyed hash, so a secret seed makes colliding keys hard to find but does not rule them
out; for that, give `hash_map_with` a keyed hash of your own (it receives the seed), use
`std/collections/ordered_map`, whose operations are logarithmic for any keys, or bound
the number of keys.

## Type aliases

### `HashMap`

```gamma
HashMap :: core.map.HashMap
```

A map from `K` to `V`. `hash` and `eq` default to `@hash` and `is` (`null`).

### `Entry`

```gamma
Entry :: core.map.Entry
```

What `entry` returns: pointers to the stored key and value, and whether the key was
already present.

## Constants

### `SEED`

```gamma
SEED: u64 : core.map.SEED
```

The seed a map hashes with unless given another.

### `hash_map`

```gamma
hash_map :: core.map.hash_map
```

An empty map using `@hash` and `is`, `seed`, and the current allocator.

### `hash_map_with`

```gamma
hash_map_with :: core.map.hash_map_with
```

An empty map using the given hash and equality functions, `seed` (which every call of
`hash` receives), and the current allocator.
