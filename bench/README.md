# Benchmarks

Two kinds of benchmark: `benches.gm` holds `bench` declarations that time the same
operations (`gamma bench bench/`, which CI runs on every pull request and compares with the
base branch), and `programs/` holds small programs for counting instructions, which exercise the interpreter's call, effect and allocation paths.
Each prints one number (a checksum), so a run is also a sanity check.

`game/` holds the problems of the Computer Language Benchmarks Game, timed against the
fastest C programs: see [`game/README.md`](game/README.md).

| Program | What it does |
|---|---|
| `programs/empty.gm` | Prints a constant: the cost of starting up, to subtract from the others. |
| `programs/call.gm` | 200,000 calls of a small function: the baseline for `perform.gm`. |
| `programs/perform.gm` | 200,000 performs of an operation handled by a `with` handler. |
| `programs/with.gm` | 200,000 entries into a `with` that installs a handler for one perform: the cost of installing handlers, beside `perform.gm`. |
| `programs/iterate.gm` | A `for` over 200,000 elements of an iterator: a `yield` performed per element, its clause updating a captured variable. |
| `programs/new_destroy.gm` | 20,000 `new` + `destroy` of a two-field struct through the ambient `Alloc`. |
| `programs/list_push.gm` | 100,000 `push` onto a `List`, then a sum over `each(l.items)`. |
| `programs/map_insert.gm` | 20,000 inserts into a `HashMap`, then 20,000 lookups. |
| `programs/safe_call.gm`, `programs/safe_new_destroy.gm`, `programs/safe_list_push.gm`, `programs/safe_map_insert.gm` | The same programs with 50 times the iterations, long enough to time a native executable. |

## Kernels

`kernels.gm` has 25 ordinary loops and data structures (a matrix product, sorting, a hash map, a
small interpreter, ...). It times each on its own and prints the best of five runs in
microseconds, with a checksum. It is there to compare back ends and compiler versions, as each
kernel shows something else about the code:

```sh
gamma build --mode=fast --backend=native -o /tmp/k.native bench/kernels.gm
CC=clang gamma build --mode=fast --backend=c -o /tmp/k.c bench/kernels.gm
/tmp/k.native; /tmp/k.c          # or one kernel: /tmp/k.native floyd
```

## Safe builds

A Safe build checks every memory access with code that the C back end generates (spec §18.7).
To compare the cost with a Checked build, build both and time the executables rather than
`gamma run`, whose time includes compiling:

```sh
for m in checked safe; do gamma build --mode=$m -o /tmp/b.$m bench/programs/safe_map_insert.gm; done
time /tmp/b.checked; time /tmp/b.safe
```

What the checks cost, and what keeps that cost down, is in
[the design of Safe builds](../docs/design/safe-builds.md#costs).

## Timing: `gamma bench`

```sh
gamma bench bench/              # compiled via C in Fast mode
gamma bench --filter=perform bench/
```

Each line is the mean time of one pass of the body with the spread of 20 samples. Wall time
varies with the load of the machine; CI prints the ratio to the base branch as information
and never fails on it.

## Running the programs

`gamma` here is the compiler built by `bootstrap/build.sh` (`target/bootstrap/gamma`) or an
installed one.

```sh
gamma run --backend=interp bench/programs/perform.gm   # the interpreter
gamma run bench/programs/perform.gm                    # through the C back end
```

Compare instruction counts rather than wall time, which varies with the load of the
machine. Build the program first, so that the count leaves out the compiler (or measure
`gamma run --backend=interp` to count the interpreter). With `valgrind` installed:

```sh
gamma build -o /tmp/perform bench/programs/perform.gm
valgrind --tool=callgrind /tmp/perform 2>&1 | grep refs
```

or with `perf`:

```sh
perf stat -e instructions:u /tmp/perform
```
