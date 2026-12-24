# Examples

Complete, runnable Gamma programs, from a one-liner to multi-file modules and a
package. Each starts with a doc comment that says what it shows and how to run it.
Run them from this directory:

```sh
cd examples
gamma run hello.gm
gamma run wordfreq.gm --top 5 < data/wordfreq-sample.txt
gamma test grep.gm                  # most examples have tests too
gamma run --backend=c mandelbrot.gm # compiled through C, for speed
```

Both back ends print the same output. The test suite runs every example both ways
and compares the output with the files in [`../tests/examples/`](../tests/examples/),
which also show what each example prints.

## Command-line tools

| Example | What it does | What it shows |
| --- | --- | --- |
| [`hello.gm`](hello.gm) | prints a greeting | `main`, `needs Out` |
| [`wordfreq.gm`](wordfreq.gm) | the most frequent words of standard input | `hash_map` and `entry`, `sort_by`, an arena, a `Yield` iterator, `std/cli`, exit statuses |
| [`search.gm`](search.gm) | lines that match a regular expression, matches highlighted (`-i`, `-n`, `-c`, `-o`) | `std/regex`, `std/term` painters that turn off for pipes and `NO_COLOR`, pattern errors with a caret |
| [`grep.gm`](grep.gm) | lines of files that contain a string (`-i`, `-n`, `-c`) | `std/fs`, results and `match` on them, tests on the in-memory file system |
| [`sha256sum.gm`](sha256sum.gm) | prints or checks SHA-256 digests | streaming `std/hash`, `std/encoding/hex`, reading in fixed-size pieces, a `fn` parameter as a reader |
| [`json_query.gm`](json_query.gm) | selects a value from a JSON document by a path like `.store.books[1].title` | `std/json`, errors with positions, `--pretty` printing |
| [`csv_to_json.gm`](csv_to_json.gm) | converts CSV to a JSON array of objects | `std/csv` with a header, `std/json` writing, numbers recognized with `str.parse_float` |
| [`colstats.gm`](colstats.gm) | summary statistics of a CSV column | `std/stats`: a `Summary`, quantiles, a confidence interval; aligned columns |
| [`sizes.gm`](sizes.gm) | the files that match glob patterns, with their sizes and the total | `std/glob` with `**` and alternatives, `Fs.stat`, a hash map as a set, `std/fmt` grouped digits and padding |
| [`factorial.gm`](factorial.gm) | the factorial of a number in full, with its digit count, trailing zeros and digit sum | `std/big`: an `Int` multiplied in place, `to_string`; checked against Legendre's formula |
| [`tidy.gm`](tidy.gm) | checks text files for long lines, trailing blanks, tabs and a final newline, by rules from a TOML file | `std/toml`: settings with defaults, `[[override]]` sections, errors at the setting's line and column, writing TOML |
| [`logscan.gm`](logscan.gm) | counts the levels of server logs, plain or gzip-compressed, and finds the slowest request | `std/compress` on a file read whole, errors with offsets, `str.lines` and `str.fields` |
| [`runlength.gm`](runlength.gm) | run-length compresses standard input, or restores it | `std/testing`: a round-trip property over random inputs, running out of memory at every allocation |
| [`montecarlo.gm`](montecarlo.gm) | estimates π from random points, with a confidence interval that narrows as they add up | `std/random` with a seeded generator as the `Rand` handler, `std/stats` running summaries |
| [`routes.gm`](routes.gm) | the shortest route between two places on a map of roads, or the distances to all of them | Dijkstra's algorithm on a `std/collections/heap` of tuples, a hash map from names to indices, adjacency lists |
| [`scheduler.gm`](scheduler.gm) | simulates one worker that runs jobs by priority as they arrive | two heaps, one ordered by `<` and one by its own comparison (`heap_by`), a discrete-event loop |
| [`readings.gm`](readings.gm) | the sensor readings of a CSV file between two moments, with their summary | `std/collections/ordered_map` range queries with open bounds, `std/time` RFC 3339 parsing and formatting |
| [`checks.gm`](checks.gm) | runs a list of commands and reports which succeeded, with their output | `std/process`: `output_within` captures output and exit status under a time limit; a missing program |
| [`tally.gm`](tally.gm) | files, lines and bytes under directories by extension, with a timestamped log | `std/log` with a handler of its own, `Clock` for times of day and durations, `fs.walk`, the fake clock in tests |
| [`csvtool.gm`](csvtool.gm) | `columns`, `head`, `select` and `sort` for CSV files | `std/cli` subcommands: a `Command` table, an option table per command, generated help |
| [`loan.gm`](loan.gm) | asks about a loan, checks each answer, and works out the payments | reading answers from `In`, re-asking with an explanation, `In.terminal`, tests that answer from a string |

## Starter programs

The standard library is meant to let a newcomer write a first real program in each of ten
domains with no package (specification §22.2). These are the reference implementations of
the domains' starter programs; a domain is complete when every row has one (§22.3), as
every domain now is.

| Domain | Starter program | Reference |
| --- | --- | --- |
| Text | word-frequency counter | [`wordfreq.gm`](wordfreq.gm) |
| Text | search with a regular expression, highlighting matches | [`search.gm`](search.gm) |
| Text | report with aligned, padded columns | [`colstats.gm`](colstats.gm) |
| Data formats | CSV to JSON | [`csv_to_json.gm`](csv_to_json.gm) |
| Data formats | a program configured by a TOML file | [`tidy.gm`](tidy.gm) |
| Data formats | compute and verify checksums | [`sha256sum.gm`](sha256sum.gm) |
| Data formats | read a gzip-compressed log | [`logscan.gm`](logscan.gm) |
| Numbers | summary statistics of a column | [`colstats.gm`](colstats.gm) |
| Numbers | Monte Carlo estimate with a confidence interval | [`montecarlo.gm`](montecarlo.gm) |
| Numbers | exact arithmetic beyond `u128` | [`factorial.gm`](factorial.gm) |
| Collections | shortest paths in a weighted graph | [`routes.gm`](routes.gm) |
| Collections | scheduler driven by a priority queue | [`scheduler.gm`](scheduler.gm) |
| Collections | index with ordered range queries | [`readings.gm`](readings.gm) |
| System | files matching a glob, with their total size | [`sizes.gm`](sizes.gm) |
| System | run a command, capture its output and status | [`checks.gm`](checks.gm) |
| System | timestamped log of events and durations | [`tally.gm`](tally.gm) |
| Command-line tools | subcommands, flags and `--help` | [`csvtool.gm`](csvtool.gm) |
| Command-line tools | colors that turn off when they should | [`search.gm`](search.gm) |
| Command-line tools | interactive questions with validated answers | [`loan.gm`](loan.gm) |
| Network and web | JSON API server | [`todo_api.gm`](todo_api.gm) |
| Network and web | fetch a resource over HTTP and decode its JSON | [`whereis.gm`](whereis.gm) |
| Network and web | line-based TCP chat server | [`chat.gm`](chat.gm) |
| Concurrency | process files in parallel on threads | [`threads.gm`](threads.gm) |
| Concurrency | producer-consumer pipeline over channels | [`fibers.gm`](fibers.gm) |
| Concurrency | generator streaming values lazily | [`generators.gm`](generators.gm) |
| Images | fractal rendered to an image file | [`fractal.gm`](fractal.gm) |
| Images | data plotted as a line chart image | [`plot.gm`](plot.gm) |
| Images | load, convert and save an image | [`imgconvert.gm`](imgconvert.gm) |
| Testing | a codec tested on random inputs, which shows the smallest that fails | [`runlength.gm`](runlength.gm) |
| Testing | a function tested with memory running out at each allocation | [`runlength.gm`](runlength.gm) |

## Effects and memory

| Example | What it does | What it shows |
| --- | --- | --- |
| [`logging.gm`](logging.gm) | an order-processing service that logs | a user-defined effect, handler literals and `handler … for` declarations, an `esc` operation for early exit, capturing a log in tests |
| [`generators.gm`](generators.gm) | Fibonacci numbers, primes and a tree walk as iterators | `Yield` and `for`, lazy adapters, `break` out of an iterator, a `ctl` coroutine with `resume` and `cancel` |
| [`allocators.gm`](allocators.gm) | the same work under different allocators | a tracking allocator as a `handler Alloc`, `std/arena`, `std/fixed_buffer`, containers that keep their allocator, the leak-checking test allocator |

## Concurrency and systems

| Example | What it does | What it shows |
| --- | --- | --- |
| [`fibers.gm`](fibers.gm) | a generate → square → sum pipeline | `std/fiber` schedulers with an effect set, channels between fibers, `Clock`, the fake clock in tests |
| [`threads.gm`](threads.gm) | counts primes on several threads | `std/thread`: `spawn`, `join`, `WaitGroup`, `Channel`, atomics |
| [`echo.gm`](echo.gm) | a TCP server that echoes lines in upper case, and its client | `std/net` on the loopback interface, a server thread, the in-memory network in tests |
| [`todo_api.gm`](todo_api.gm) | a JSON API over HTTP that keeps a to-do list in memory | `std/http` with a handler function, `std/json`, tests over the in-memory network |
| [`whereis.gm`](whereis.gm) | asks a web service where an internet address is | `std/http` `get`, `std/json` lookups, `url.encode`, tests against a canned service on the in-memory network |
| [`chat.gm`](chat.gm) | a line-based chat server for any number of clients | `std/net`, a thread per client, a `Mutex` around shared state, reading lines from a socket |
| [`c_interop.gm`](c_interop.gm) | calls `strlen`, `strtol`, `snprintf`, `qsort` and more | `foreign` blocks, `needs not`, callbacks into Gamma, C structs by value, `#bits` |

## Larger programs

| Example | What it does | What it shows |
| --- | --- | --- |
| [`calc/`](calc/) | a calculator with variables, reading lines from standard input | a module of several files: a lexer, a precedence-climbing parser and an evaluator; enums, exhaustive `match`, an AST in an arena, error positions |
| [`bank/`](bank/) | applies deposits, withdrawals and transfers and prints balances | a package (`gamma.toml`) with a submodule, `pub`, errors with payloads, a type that keeps its allocator |
| [`life.gm`](life.gm) | Conway's Game of Life on a torus | fixed-size arrays, tables computed at compile time, `@static_assert`, methods |
| [`mandelbrot.gm`](mandelbrot.gm) | the Mandelbrot set in ASCII | floating point, loops, `--backend=c` for speed |
| [`julia.gm`](julia.gm) | a Julia set in ASCII | `std/complex`: a generic library struct, `abs()` |
| [`fractal.gm`](fractal.gm) | the Mandelbrot set rendered to a PNG or Netpbm file | `std/image`: pixels set directly, a format chosen by the file name; smooth coloring with `std/math` |
| [`plot.gm`](plot.gm) | the columns of a CSV file drawn as a line chart | `std/image` drawing: lines, circles, a translucent grid; `std/csv`, `std/stats` |
| [`imgconvert.gm`](imgconvert.gm) | converts an image to grayscale, scales it and saves it in another format | `std/image`: reading PNG or Netpbm, `grayscale`, area-averaging `scale`, `write` |
| [`nbody.gm`](nbody.gm) | a leapfrog simulation of a sun and three planets | math vectors (`#vec [3]f64`): operators, `dot`, `norm` |
| [`rosetta.gm`](rosetta.gm) | classic small tasks in the style of Rosetta Code: FizzBuzz, a sieve, GCD, Ackermann, Hanoi, Levenshtein, Roman numerals, N-queens, Collatz, Caesar, binary search | everyday Gamma idioms side by side: generic functions with `where`, closures passed as `fn` parameters, recursion, bit sets, lists, `?T` results, one test per task |

Run a module directory or a package by naming the directory: `gamma run calc <
data/calc-input.txt`, `gamma test bank`.

To add an example, see "Examples" in [`../docs/contributing.md`](../docs/contributing.md).
