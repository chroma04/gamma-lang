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
  effects, fibers, memory, enums, control, vectors, edges (check removal). Extend the
  `memory` oracle whenever §15.6/§15.7 dead-value rules grow.
- **Guide examples:** a block that builds on an earlier one is `gamma continued`; keep
  `gamma fragment` (33 left) for statement snippets, sketches and other-target code.

## Prioritized backlog

### Soundness (§18.7, `proofs/`)
- **Open bug: a Safe build misses a dangling pointer.** `proofs/compare.sh -s 63518 -n 1`: the
  machine traps, `--mode=safe` (and interp) print `value 85763`. Older than Dec 2026's work;
  reduce the program first, then see whether Safe or the machine is wrong. CI's rotating
  seeds hit it by chance, so a red "Soundness proof" may be this.
- **Core extensions, on demand:** loops, several operations per effect, structs of
  second-class fields, default handlers. `proofs/README.md` lists what is left out.

### Tooling & platforms
- **Safe mode (on demand):** bounds for C's `malloc` blocks exist with glibc only
  (`rt_safe_heap.c`): macOS (interposing), musl and Windows would each need their own hook.
  `@heap_part*` is core/std only; a public form would let users' arenas get per-object bounds.
  gcc's `spectralnorm` is much slower than Clang's in Safe.
- **32-bit follow-ups (only on demand):** hosted 32-bit Arm/RISC-V Linux is untested (needs
  libgcc-less `__divti3` too; runtime defines it weak for any clang 32-bit target); 64-bit
  atomics on Cortex-M need `__atomic_*_8` from the firmware's toolchain; fibers have no Arm/rv32
  context switch (`cgen/gen.gm` refuses them).
- **Desktop-only / release items (user-owned):** real Zed extension smoke test;
  package registry, hosted website, Homebrew, macOS signing, extension
  marketplaces, FreeBSD testing.

- **`etc` leaks when memory runs out:** `ffi`, `dotenv`, `ini`, `graph`, `union_find`, `trie`,
  `lineedit`, `tls` (alpn) and the C events of `yaml` are not swept yet with
  `testing.fail_each_allocation`; add a sweep test to each and fix what it finds (`std` and
  `etc/{xml,yaml,msgpack}` are done).
- **`HashMap` seed is a public constant** (documented, §16.8): a per-process secret seed needs
  randomness at construction without an effect in its signature; decide the design first.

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

- **Recursion on compile-time value parameters:** `f(N - 1)` in `f`'s body is instantiated
  for every `N` and `when` may not test `N` (§16.7), so a recursive `const` function never
  bottoms out (error at the argument that overflows). Waits for a real use; the fix would be
  a `when` on compile-time value parameters evaluated per instance.

## Open bugs
- `---` aggregates (arrays, structs) in optimized C builds are plain uninitialized C locals, so
  reading an unassigned part is a C-level indeterminate read (scalars are written as zero,
  `unspecified_as_zero` in `cgen/func.gm`). No miscompile seen with gcc/clang; an empty `asm`
  with an `"=m"` output would freeze the bytes, but may block SROA: measure first.

## Allowed backend differences
- `print("{}", bytes)` on `[]u8` writes raw bytes (§21.6.1).
- Stack-overflow backtrace depth differs between interpreter and C (different frame sizes).
- UB programs in Checked/Fast modes may exit with different signals (139 vs 134).
