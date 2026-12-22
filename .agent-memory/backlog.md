# Open Work & Bugs

Delete items when finished (`git log` records history). Keep items concrete and actionable.

## Standing maintenance
- Keep `CHANGELOG.md` (start `## Unreleased` above `0.7.0`) and `docs/primer.md` in sync with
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

### Tooling & platforms
- **Safe mode allocator/quarantine throughput (on demand):** Compute/array/SIMD workloads
  run at 0.95×–1.63× Checked, but multi-threaded allocation of millions of tiny
  pointer-bearing objects (`binarytrees` with per-object arena blocks) is ~650× Checked due
  to global `gm_rt_lock` contention in `gm_safe_alloc_idx`/`gm_safe_quarantine_push` and
  per-node `calloc` for `c->aux`. Follow-ups: batch TLS free-list refills from the global
  free list, shard the quarantine per thread, and add small inline `aux` slots (e.g. 2–4
  capability words) or a per-thread slab for small allocations.
- **32-bit follow-ups (only on demand):** hosted 32-bit Arm/RISC-V Linux is untested (needs
  libgcc-less `__divti3` too; runtime defines it weak for any clang 32-bit target); 64-bit
  atomics on Cortex-M need `__atomic_*_8` from the firmware's toolchain; fibers have no Arm/rv32
  context switch (`cgen/gen.gm` refuses them).
- **Desktop-only / release items (user-owned):** tag `v0.7.0`; real Zed extension
  smoke test; package registry, hosted website, Homebrew, macOS signing, extension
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
  runtime records, per thread, the locks held and the order lock classes were taken in, and
  traps on a cycle. Waits for a real deadlock in Gamma code that `--backend=interp --seed=N`
  cannot already reproduce; the interpreter's single host thread makes it cheap to add there
  first (`interp/threads.gm` already sees every futex wait).

- **Recursion on compile-time value parameters:** `f(N - 1)` in `f`'s body is instantiated
  for every `N` and `when` may not test `N` (§16.7), so a recursive `const` function never
  bottoms out (error at the argument that overflows). Waits for a real use; the fix would be
  a `when` on compile-time value parameters evaluated per instance.

## Open bugs
(none known)

## Allowed backend differences
- `print("{}", bytes)` on `[]u8` writes raw bytes (§21.6.1).
- Stack-overflow backtrace depth differs between interpreter and C (different frame sizes).
- UB programs in Checked/Fast modes may exit with different signals (139 vs 134).
