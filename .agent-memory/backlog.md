# Open Work & Bugs

Delete items when finished (`git log` records history). Keep items concrete and actionable.

## Standing maintenance
- Keep `CHANGELOG.md` (`## Unreleased`) and `docs/primer.md` in sync with
  language/stdlib changes.
- Regenerate `docs/std` after stdlib API changes: `gamma doc lib/std --all -o docs/std`.
- Diagnostics follow `gamma-spec.md` ch. 23; run `cli/section_citations_name_sections` after
  spec edits.
- **Difftest:** add a generator area (`tools/difftest/program/`, own `rng.new(seed ~ K)` so
  other seeds keep their programs) for each new construct; covered: generics, strings,
  effects, fibers, memory, enums, control, vectors, edges (check removal), arrays (vectorized loops). Extend the
  `memory` oracle whenever §15.6/§15.7 dead-value rules grow.
- **Guide examples:** a block that builds on an earlier one is `gamma continued`; keep
  `gamma fragment` (33 left) for statement snippets, sketches and other-target code.

## Prioritized backlog

### Proofs (`proofs/`)
- **On demand:** `proofs/README.md` lists what the core leaves out (error types, `try`, structs,
  slices, threads) and what each theorem assumes. A change to `check/dead*.gm`, `lir/checks.gm` or
  the reclamation protocol needs the same change in its model.

### Native back end (`--backend=native`), by expected gain
- **Compile functions on several threads:** needs an arena per worker, inlining decided by the
  order rank, and deferred float constants, jump tables and externs to stay deterministic.
- Vectors still refused: counting down, steps other than 1, calls and loops without a counter (most of
  the compiler's own), conditional stores of elements that not every round reads (a race: never),
  floats' sums (order matters: never), checked 8- and 64-bit products, stores or sums with an early
  exit, conversions between ints and floats.
- Copies for function values (`spec.gm`): not for function pointers in structs, nor in Safe builds.
- Stack-slot sharing; atomic store is always `xchg`.
- SIMD lane by lane still: checked integer lane add, `LaneConvert`, float min/max, `u8` shifts,
  swizzle (`pshufb` needs SSSE3).
- AArch64 is opt-in (`prefers_native`): make it the Debug default there once CI's arm64 runner has
  been green for a while.
- WASI: `-g`: gdb under Wasmtime 25 lacks block locals (its translated units lose `low_pc`, so gdb rejects range lists; lldb is fine), `wasm-opt` loses locals of fiber programs; kernels take 0.88x of Clang's time under Wasmtime (0.96x with `-msimd128`; `words` 1.8, `vm` 1.6, `matmul` 1.5, `heap`, `sha` 1.4; `words` and `vm` also lag natively or have a switch in a loop). macOS speed: each thread-local use (stack check in every
  prologue) is a call through the variable's description.
- AArch64 code: TLS address is 3 instrs per use, no `ldp`/`stp` of neighbors, no `ccmp`/`csinc`.
- Safe mode speed left:
  `pidigits` 2x, `spectralnorm` 1.6x of C Safe; the record is opened once per polling iteration, and
  a type is known only for `Deref(temp)` places, not for `.Deref` projections (`whole`).
- Refused still: `#callconv(.Win64)` pointers.
- `-g` in optimized builds has lines and functions but no locals (needs location lists).
- An own linker: `cc` + `ld` are most of the ~0.1-0.2 s of a small build.

### Core sorts like Rust's `sort_unstable` (ipnsort; measured, not built)
- 500k random `u64`: `sort` 48.7 ms, Rust 8.8, a Gamma prototype 9.8 (16 distinct keys 24 -> 2.1,
  sorted 10.6 -> 0.4; 200k strings 40 -> 16.6, Rust 16; 48-byte rows 21 -> 10). It allocates nothing.
- Both halves are needed. *Inlined comparison*: `less` as a second-class parameter is an indirect
  call + `gm_unw` test per comparison (prototype 20 ms with it); as `const LESS: ^fn(…)` it is
  inlined. `sort` can pass its own; `sort_by(less)` with captures needs copies per closure (as
  `native/spec.gm`) or keeps ~20 ms. *Algorithm*: inlining alone gives 38 ms. Parts: a run check first;
  branch-free cyclic Lomuto partition (32-byte elements at most, else Hoare); recursive median of
  3; `s[lo-1]` as ancestor pivot, so equal keys are partitioned off; <= 32 elements by `sort4`,
  insertion and a merge from both ends through 1 KiB on the stack; heapsort as the limit.
- Obstacles met: `buf: [32]T = ---` needs a plain `T` and `[N * @size_of(T)]u8` is not
  a type, so the scratch is a fixed `[128]u64` cast to `[^]T`; a `fn(a, b) => not less(b, a)` wrapper
  captures `less` and forces it into memory (use a `const` flag); inconsistent `less` stays in bounds
  (tested in Safe) but loses or repeats elements (40 of 2,000 runs), which today's sort never does: decide that first.

### Tooling & platforms
- Tree-sitter grammar: the statement `if c => a else { … }` needs a `;` there, though rule A.7.8 lets
  it be left out (`arrow_if_expression` is not in `_block_like`; adding it must not double the parser).
- **Desktop-only / release items (user-owned):** real Zed extension smoke test;
  package registry, hosted website, Homebrew, macOS signing, extension
  marketplaces, FreeBSD testing.


### Evidence-gated (do NOT build without real usage demand)
Triaged Dec 2026 on intrinsic merit (correctness, coherence, maintainability); what was worth
doing is shipped. Left, each with the reason it waits:
- **Memory safety phase 4:** `#keeps`, wrong-allocator `free`, `with … on` fiber-stack kills,
  and merging `escape.gm`/`dangling.gm`. Reasons in `docs/design/compile-time-memory-safety.md`
  (phase 4): lint/Debug/Safe already cover them; the merge changes no verdict.
- **`std/big` subquadratic division** (Burnikel–Ziegler on Karatsuba): `to_string`/`div`
  stay O(n²) (split `to_string` is 3.5× faster but still divides with Knuth D). Build only
  for division-heavy users of numbers past ~10^5 digits.
- **`std/http` keep-alive and a threaded server:** one request per connection with
  `Connection: close` is compliant; concurrency is `handle_connection` on the caller's own
  threads/fibers (module docs say so).
- **Lock ordering check** (lockdep-like, after Rattle's `Mutex<T, Leveled>`): Debug/Safe
  record, per thread, the locks held and the order locks were taken in, and trap on a cycle.
  Waits for an inversion in Gamma code written for its own sake (none here nests two
  mutexes). Three purpose-written programs (Dec 2026: a 3-lock cycle, the same plus a
  sleeping thread, a 64-account ledger) show what `--backend=interp --seed=N` leaves: the
  ledger deadlocks under 8 of seeds 1..200, and while any thread sleeps or is in a host call
  `switch_thread` always has a deadline, so a real deadlock is a silent hang. A prototype
  over `std/thread` caught all three at once, also in their single-threaded tests.
  If built:
  - Hook `lock`/`try_lock`/`unlock`, not `@futex_wait`: an uncontended lock never gets there.
    `try_lock` and `unlock` need no `Sys`, so the hook is an intrinsic, not a `#global`.
    `try_lock` marks the lock held but adds no edge to it (it cannot block).
  - Key by mutex address: by class, ordering many locks of one kind by id looks like a cycle.
    Addresses must be forgotten when the memory is freed or goes out of scope (`Mutex` has
    no `deinit`); without that the prototype reported a false inversion on a reused block.
    The interpreter sees every free, so start there.

- **Recursion on compile-time value parameters:** works when the argument reaches a fixed
  point (`f(N -| 1)`, §16.7); `f(N - 1)` overflows at 0, since every call in a body is
  instantiated and `when` may not test `N`. A per-instance `when` waits for a real use.
- **A function literal that names a compile-time parameter as a compile-time argument**
  (`app(fn(y) => y + N, x)`) is an error ("whose value is not known here"); a generic
  function's instance (`app(add(N), x)`) works. `computed_arg` would have to copy the literal
  per instance, as `mono_fn` does for nested functions.
- **Time of the exhaustiveness check:** exponential in the worst case by nature (`check/exhaust.gm`;
  memory is bounded). Seen only in purpose-made matches (133 arms over 42 `bool`s: 5 s).

## Open bugs
- None currently tracked.

## Allowed backend differences
- `print("{}", bytes)` on `[]u8` writes raw bytes (§21.6.1).
- Stack-overflow backtrace depth differs between interpreter and C (different frame sizes).
- UB programs in Checked/Fast modes may exit with different signals (139 vs 134).
