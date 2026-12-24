/* ---- native Safe mode (GIMSO InvisiCaps runtime, §18.7) --------------------------------
 *
 * Every Gamma pointer in flight is a `gm_sptr` = { uintptr_t ptr; uint64_t cap; }.
 * - `ptr` is the untrusted integer address (arithmetic never causes UB and preserves `cap`).
 * - `cap` is an unforgeable 64-bit capability handle: 0 for null/forged, or
 *   (gen << GM_CAP_IDX_BITS) | idx, naming a slot in a two-level chunked table.
 *   Slot generations are 36 bits (~68.7 billion reuses per slot) and a slot reaching the
 *   maximum generation is permanently retired, so a handle can never be reused.
 * - Pointers at rest stay `sizeof(uintptr_t)` bytes in memory; their capability handles
 *   live in a lazily-allocated per-object `aux` shadow array, unreachable by any user
 *   capability. Non-pointer writes clear overlapping `aux` slots so bytes reinterpreted as
 *   a pointer grant access to nothing.
 *
 * Reclaiming memory. An access is a check of the capability and then a use of the memory,
 * and another thread may free the memory in between. So freed memory (with its shadow and
 * its slot) is reused only after every thread has been, since it was freed, at a point where
 * it is in the middle of no access: the head of a function, or of a loop that does more than
 * compute (GM_SAFE_POLL), or a system or foreign call, which counts as such a point for as long as it lasts. The memory
 * that such a call is using is counted (`uses`) and kept until it returns. This is
 * quiescent-state-based reclamation: `gm_safe_epoch` counts the batches of freed memory, and
 * a batch is free when every thread has seen its number. A local lives in a frame that cannot
 * be kept, so its thread waits for the others instead, but only for a local that another
 * thread has used (GM_CAP_SHARED).
 *
 * Memory of C. C keeps no capabilities, so a pointer that comes from C is given one from its
 * address (gm_safe_from_c): that of the object it points into, if the program has shown that
 * object to C before (gm_safe_expose), and otherwise the one capability of all of C's memory,
 * which knows no bounds. A pointer stored in C's memory is found again the same way.
 */

#ifdef GM_SAFE

/* What the runtime allocates for itself comes from libc directly: with glibc, `malloc` is
 * C's (rt_safe_heap.c). */
#if defined(__GLIBC__) && !defined(GM_FREESTANDING) && !defined(GM_ASAN) && UINTPTR_MAX > UINT32_MAX
#define GM_SAFE_C_HEAP 1
void *__libc_malloc(size_t);
void *__libc_calloc(size_t, size_t);
void *__libc_realloc(void *, size_t);
void __libc_free(void *);
#define GM_LIBC(f) __libc_##f
#else
#define GM_LIBC(f) f
#endif

#ifdef GM_FREESTANDING
GM_API gm_cap gm_safe_table[GM_SAFE_CAPS];
#else
GM_API gm_cap *gm_safe_chunks[GM_CAP_MAX_CHUNKS];
static uint32_t gm_safe_nchunks;
#endif
/* The next index never used (guarded by gm_rt_lock); 0 is never one, 1 is C's memory. */
static uint32_t gm_safe_next_idx;

/* Per-thread / per-fiber stack capability chain, FFI arg chain, and TLS capability chain. */
GM_API GM_TLS gm_safe_frame_cap *gm_safe_stack_top;
GM_API GM_TLS gm_safe_ffi_frame *gm_safe_ffi_top;
#ifndef GM_FREESTANDING
static GM_TLS uint64_t *gm_safe_tls_caps;
static GM_TLS size_t gm_safe_tls_caps_len, gm_safe_tls_caps_cap;
#endif

/* Striped spinlocks for atomic pointer operations (portable across all targets). */
static uint32_t gm_safe_atomic_locks[64];

static inline void gm_safe_ptr_lock(uintptr_t addr) {
    uint32_t *lk = &gm_safe_atomic_locks[(addr >> 3) & 63u];
    while (__atomic_exchange_n(lk, 1u, __ATOMIC_ACQUIRE) != 0) {}
}

static inline void gm_safe_ptr_unlock(uintptr_t addr) {
    uint32_t *lk = &gm_safe_atomic_locks[(addr >> 3) & 63u];
    GM_SAFE_STORE(lk, 0u, __ATOMIC_RELEASE);
}

static inline gm_cap *gm_safe_slot(uint32_t idx) { return GM_CAP_AT(idx); }

/* The capability that handle `h` names if it is live, or NULL. */
static gm_cap *gm_safe_live(uint64_t h) {
    if (h == 0) return NULL;
    gm_cap *c = gm_safe_slot((uint32_t)(h & GM_CAP_IDX_MASK));
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    return ((gf ^ h) & GM_CAP_GEN_MASK) == 0 && (gf & GM_CAP_FREED) == 0 ? c : NULL;
}

/* ---- trap reporting ------------------------------------------------------------------- */

GM_API _Noreturn void gm_safe_trap_null(uintptr_t addr, const char *file, uint32_t line, uint32_t col) {
    char msg[160];
    if (addr == 0) {
        snprintf(msg, sizeof msg, "safe memory error: dereference of null pointer");
    } else {
        snprintf(msg, sizeof msg, "safe memory error: pointer 0x%llx has no capability (forged or integer-to-pointer)",
                 (unsigned long long)addr);
    }
    gm_trap(msg, file, line, col);
}

GM_API _Noreturn void gm_safe_trap_uaf(gm_sptr p, size_t len, bool write, const char *file, uint32_t line, uint32_t col) {
    char msg[192];
    snprintf(msg, sizeof msg, "safe memory error: %s of %llu byte%s at 0x%llx through dangling pointer (use after free or dead local)",
             write ? "write" : "read", (unsigned long long)len, len == 1 ? "" : "s", (unsigned long long)p.ptr);
    gm_trap(msg, file, line, col);
}

GM_API _Noreturn void gm_safe_trap_oob(gm_sptr p, const gm_cap *c, size_t len, bool write, const char *file, uint32_t line, uint32_t col) {
    uint32_t flags = (uint32_t)(GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_RELAXED) & GM_CAP_IDX_MASK);
    char msg[256];
    if (flags & GM_CAP_FREED) {
        const char *what = (flags & GM_CAP_STACK) ? "dead local or fiber stack"
                         : (flags & GM_CAP_TLS) ? "exited thread's thread-local variable"
                         : "freed allocation";
        snprintf(msg, sizeof msg, "safe memory error: %s of %llu byte%s at 0x%llx in %s",
                 write ? "write" : "read", (unsigned long long)len, len == 1 ? "" : "s",
                 (unsigned long long)p.ptr, what);
    } else if (flags & GM_CAP_LENT) {
        snprintf(msg, sizeof msg, "safe memory error: %s of %llu byte%s at 0x%llx in memory that a fiber is using as its stack",
                 write ? "write" : "read", (unsigned long long)len, len == 1 ? "" : "s", (unsigned long long)p.ptr);
    } else if (flags & GM_CAP_FUNC) {
        snprintf(msg, sizeof msg, "safe memory error: cannot %s function pointer 0x%llx as data",
                 write ? "write" : "read", (unsigned long long)p.ptr);
    } else if (write && (flags & GM_CAP_READONLY)) {
        snprintf(msg, sizeof msg, "safe memory error: write of %llu byte%s to read-only memory at 0x%llx",
                 (unsigned long long)len, len == 1 ? "" : "s", (unsigned long long)p.ptr);
    } else if (len == SIZE_MAX) { /* gm_safe_bytes */
        snprintf(msg, sizeof msg, "safe memory error: out-of-bounds %s of a slice larger than any memory at 0x%llx (allocation is [0x%llx, 0x%llx))",
                 write ? "write" : "read", (unsigned long long)p.ptr, (unsigned long long)c->lo,
                 (unsigned long long)(c->lo + c->orig_size));
    } else {
        snprintf(msg, sizeof msg, "safe memory error: out-of-bounds %s of %llu byte%s at 0x%llx (allocation is [0x%llx, 0x%llx))",
                 write ? "write" : "read", (unsigned long long)len, len == 1 ? "" : "s",
                 (unsigned long long)p.ptr, (unsigned long long)c->lo,
                 (unsigned long long)(c->lo + c->orig_size));
    }
    gm_trap(msg, file, line, col);
}

GM_API _Noreturn void gm_safe_trap_fn(gm_sptr p, const char *why, const char *file, uint32_t line, uint32_t col) {
    char msg[192];
    snprintf(msg, sizeof msg, "safe memory error: invalid indirect function call to 0x%llx (%s)",
             (unsigned long long)p.ptr, why);
    gm_trap(msg, file, line, col);
}

/* ---- the shadow arrays ---------------------------------------------------------------- */

/* The words of the shadow of an object of `size` bytes: one for a last, partial word too,
 * which holds no pointer but which a write there clears. */
static inline size_t gm_safe_aux_words(size_t size) {
    return size / sizeof(uintptr_t) + (size % sizeof(uintptr_t) != 0);
}

#ifdef GM_FREESTANDING
/* Without a heap the shadows come from a static pool: blocks of a header word (the block's
 * words, header included, times two, plus one if in use) and the shadow, first fit. */
#ifndef GM_SAFE_SHADOW_WORDS
#define GM_SAFE_SHADOW_WORDS 4096
#endif
static uint64_t gm_safe_pool[GM_SAFE_SHADOW_WORDS];

static uint64_t *gm_safe_aux_new(size_t words) {
    if (gm_safe_pool[0] == 0) gm_safe_pool[0] = (uint64_t)GM_SAFE_SHADOW_WORDS * 2;
    size_t i = 0;
    while (i < GM_SAFE_SHADOW_WORDS) {
        size_t n = (size_t)(gm_safe_pool[i] / 2);
        if (gm_safe_pool[i] % 2 != 0) {
            i += n;
            continue;
        }
        /* Join the free blocks that follow. */
        while (i + n < GM_SAFE_SHADOW_WORDS && gm_safe_pool[i + n] % 2 == 0) n += (size_t)(gm_safe_pool[i + n] / 2);
        if (n > words) {
            if (n > words + 1) gm_safe_pool[i + words + 1] = (uint64_t)(n - words - 1) * 2;
            gm_safe_pool[i] = (uint64_t)(words + 1) * 2 + 1;
            memset(&gm_safe_pool[i + 1], 0, words * sizeof(uint64_t));
            return &gm_safe_pool[i + 1];
        }
        gm_safe_pool[i] = (uint64_t)n * 2;
        i += n;
    }
    gm_trap("out of memory for the shadows of pointers (GM_SAFE_SHADOW_WORDS)", NULL, 0, 0);
}
static void gm_safe_aux_free(uint64_t *aux) { if (aux != NULL) aux[-1] &= ~(uint64_t)1; }
#else
static uint64_t *gm_safe_aux_new(size_t words) {
    /* Small blocks come faster from malloc than from calloc, which skips glibc's
     * per-thread cache. */
    uint64_t *a = words <= 64 ? (uint64_t *)GM_LIBC(malloc)(words * sizeof(uint64_t)) : (uint64_t *)GM_LIBC(calloc)(words, sizeof(uint64_t));
    if (a == NULL) gm_trap("out of memory allocating capability shadow", NULL, 0, 0);
    if (words <= 64) memset(a, 0, words * sizeof(uint64_t));
    return a;
}
static void gm_safe_aux_free(uint64_t *aux) { GM_LIBC(free)(aux); }
#endif

#ifndef GM_FREESTANDING
/* A small block that may hold pointers comes with room for its shadow, zeroed, right after
 * it: one call of malloc instead of two for each node of a tree or list. */
#define GM_SAFE_ROOM_MAX 64
static inline size_t gm_safe_room_offset(size_t size) { return (size + 7) & ~(size_t)7; }
static inline uint64_t *gm_safe_room(const gm_cap *c) { return (uint64_t *)(c->lo + gm_safe_room_offset(c->orig_size)); }
#endif

GM_API uint64_t *gm_safe_alloc_aux(gm_cap *c) {
    if ((c->gen_flags & GM_CAP_FOREIGN) != 0) return NULL;
    size_t words = gm_safe_aux_words(c->orig_size);
    uint64_t *exp = NULL;
#ifndef GM_FREESTANDING
    if ((c->gen_flags & GM_CAP_ROOM) != 0) {
        uint64_t *room = gm_safe_room(c);
        return __atomic_compare_exchange_n(&c->aux, &exp, room, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE) ? room : exp;
    }
#endif
#ifndef GM_FREESTANDING
    if ((c->gen_flags & GM_CAP_PART) != 0) {
        /* The shadow of a piece is a piece of the shadow. */
        gm_cap *whole = gm_safe_slot((uint32_t)(c->extra >> 32));
        uint64_t *all = GM_SAFE_LOAD(&whole->aux, __ATOMIC_ACQUIRE);
        if (all == NULL) all = gm_safe_alloc_aux(whole);
        uint64_t *part = all + (c->lo - whole->lo) / sizeof(uintptr_t);
        GM_SAFE_STORE(&c->aux, part, __ATOMIC_RELEASE);
        return part;
    }
#endif
    uint64_t *na = gm_safe_aux_new(words != 0 ? words : 1);
    if (__atomic_compare_exchange_n(&c->aux, &exp, na, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return na;
    gm_safe_aux_free(na);
    return exp;
}

/* ---- the capability table ------------------------------------------------------------- */

/* The free records are in lists (gm_safe_idxs) through `extra`, by index. */
static inline void gm_safe_push_idx(gm_safe_idxs *l, uint32_t idx) {
    gm_safe_slot(idx)->extra = l->first;
    l->first = idx;
    l->n++;
}

static inline uint32_t gm_safe_pop_idx(gm_safe_idxs *l) {
    uint32_t idx = l->first;
    l->first = (uint32_t)gm_safe_slot(idx)->extra;
    l->n--;
    return idx;
}

/* Under gm_rt_lock: an index never used, or 0 if the table is full or memory runs out. */
static uint32_t gm_safe_fresh_idx_locked(void) {
#ifdef GM_FREESTANDING
    bool first = gm_safe_next_idx == 0;
    if (first) gm_safe_next_idx = GM_SAFE_FOREIGN_IDX + 1;
    if (gm_safe_next_idx >= GM_SAFE_CAPS) return 0;
#else
    bool first = gm_safe_next_idx == 0;
    uint32_t chunk = gm_safe_next_idx >> GM_CAP_CHUNK_BITS;
    if (chunk >= GM_CAP_MAX_CHUNKS) return 0;
    if (chunk >= gm_safe_nchunks) {
        gm_cap *ch = (gm_cap *)GM_LIBC(calloc)(GM_CAP_CHUNK_SIZE, sizeof(gm_cap));
        if (ch == NULL) return 0;
        GM_SAFE_STORE(&gm_safe_chunks[chunk], ch, __ATOMIC_RELEASE);
        gm_safe_nchunks = chunk + 1;
    }
    if (first) gm_safe_next_idx = GM_SAFE_FOREIGN_IDX + 1;
#endif
    if (first) {
        gm_cap *f = gm_safe_slot(GM_SAFE_FOREIGN_IDX);
        f->lo = 4096;
        f->orig_size = f->r_size = f->w_size = UINTPTR_MAX - 4096;
        f->gen_flags = (1ULL << GM_CAP_IDX_BITS) | GM_CAP_LIVE | GM_CAP_FOREIGN;
    }
    return gm_safe_next_idx++;
}

static _Noreturn void gm_safe_table_full(void) {
#ifdef GM_FREESTANDING
    gm_trap("out of capabilities (GM_SAFE_LOCALS)", NULL, 0, 0);
#else
    gm_trap("safe memory error: capability table exhausted", NULL, 0, 0);
#endif
}

#ifdef GM_SAFE_THREADS
/* Each thread keeps two lists for itself, so that most capabilities take no lock. The others
 * are here (under gm_rt_lock), a list of lists: the first record of each has the first index
 * of the next list in `lo` and its own length in `orig_size`. */
static uint32_t gm_safe_free_lists;
#define GM_SAFE_IDX_LIST 512            /* the length of a full list */
#define GM_SAFE_IDX_FRESH 64            /* how many unused indices a thread takes at a time */

/* Under gm_rt_lock. */
static void gm_safe_give_idxs(gm_safe_idxs *l) {
    if (l->n == 0) return;
    gm_cap *c = gm_safe_slot(l->first);
    c->lo = gm_safe_free_lists;
    c->orig_size = l->n;
    gm_safe_free_lists = l->first;
    *l = (gm_safe_idxs){0, 0};
}

static __attribute__((noinline)) void gm_safe_more_idxs(gm_safe_thread *me) {
    if (me->spare.n != 0) {
        me->free = me->spare;
        me->spare = (gm_safe_idxs){0, 0};
        return;
    }
    gm_rt_acquire();
    if (gm_safe_free_lists != 0) {
        gm_cap *c = gm_safe_slot(gm_safe_free_lists);
        me->free = (gm_safe_idxs){gm_safe_free_lists, (uint32_t)c->orig_size};
        gm_safe_free_lists = (uint32_t)c->lo;
    } else {
        for (int i = 0; i < GM_SAFE_IDX_FRESH; i++) {
            uint32_t idx = gm_safe_fresh_idx_locked();
            if (idx == 0) break;
            gm_safe_push_idx(&me->free, idx);
        }
    }
    gm_rt_release();
    if (me->free.n == 0) gm_safe_table_full();
}

static inline uint32_t gm_safe_alloc_idx(void) {
    gm_safe_thread *me = &gm_safe_me;
    if (__builtin_expect(me->free.n == 0, 0)) gm_safe_more_idxs(me);
    return gm_safe_pop_idx(&me->free);
}

static inline void gm_safe_free_idx(uint32_t idx) {
    gm_safe_thread *me = &gm_safe_me;
    /* At the last generation the record is retired: its handles never come back. */
    if (gm_safe_slot(idx)->gen_flags >> GM_CAP_IDX_BITS >= GM_CAP_MAX_GEN) return;
    if (__builtin_expect(me->free.n == GM_SAFE_IDX_LIST, 0)) {
        if (me->spare.n != 0) {
            gm_rt_acquire();
            gm_safe_give_idxs(&me->spare);
            gm_rt_release();
        }
        me->spare = me->free;
        me->free = (gm_safe_idxs){0, 0};
    }
    gm_safe_push_idx(&me->free, idx);
}
#else
static gm_safe_idxs gm_safe_free;
static uint32_t gm_safe_alloc_idx(void) {
    if (gm_safe_free.n != 0) return gm_safe_pop_idx(&gm_safe_free);
    uint32_t idx = gm_safe_fresh_idx_locked();
    if (idx == 0) gm_safe_table_full();
    return idx;
}
static void gm_safe_free_idx(uint32_t idx) {
    if (gm_safe_slot(idx)->gen_flags >> GM_CAP_IDX_BITS >= GM_CAP_MAX_GEN) return;
    gm_safe_push_idx(&gm_safe_free, idx);
}
#endif

GM_API uint64_t gm_safe_cap_new(uintptr_t lo, size_t size, uint32_t flags, uint64_t extra) {
    uint32_t idx = gm_safe_alloc_idx();
    gm_cap *c = gm_safe_slot(idx);
    uint64_t gen = (c->gen_flags >> GM_CAP_IDX_BITS) + 1ULL;
    c->lo = lo;
    c->orig_size = size;
    c->r_size = (flags & GM_CAP_FUNC) ? 0 : size;
    c->w_size = (flags & (GM_CAP_FUNC | GM_CAP_READONLY)) ? 0 : size;
    c->aux = NULL;
    c->extra = extra;
    c->entry = 0;
    c->uses = c->parts = 0;
    uint64_t gf = (gen << GM_CAP_IDX_BITS) | ((uint64_t)(flags | GM_CAP_LIVE) & GM_CAP_IDX_MASK);
    GM_SAFE_STORE(&c->gen_flags, gf, __ATOMIC_RELEASE);
    /* A thread that finds the handle in memory, even in a race, finds the record as it is
     * here: it can only get to the record through the handle. */
    __atomic_thread_fence(__ATOMIC_RELEASE);
    return (gen << GM_CAP_IDX_BITS) | (uint64_t)idx;
}

/* ---- the objects C has been shown ----------------------------------------------------- */

/* A treap of the exposed objects by address (guarded by gm_rt_lock). Objects do not overlap,
 * but two capabilities may name the same one (a function counts as one byte). */
typedef struct { uintptr_t lo; size_t size; uint64_t h; uint32_t left, right, prio; } gm_safe_xnode;
#ifdef GM_FREESTANDING
static gm_safe_xnode gm_safe_xs[65];
static uint32_t gm_safe_xs_cap = 65;
#else
static gm_safe_xnode *gm_safe_xs;
static uint32_t gm_safe_xs_cap;
#endif
static uint32_t gm_safe_xs_len = 1, gm_safe_xs_free, gm_safe_xs_root;

/* Splits the tree `t` into the nodes below `lo` and the others. */
static void gm_safe_xsplit(uint32_t t, uintptr_t lo, uint32_t *a, uint32_t *b) {
    while (t != 0) {
        gm_safe_xnode *n = &gm_safe_xs[t];
        if (n->lo < lo) {
            *a = t;
            a = &n->right;
            t = n->right;
        } else {
            *b = t;
            b = &n->left;
            t = n->left;
        }
    }
    *a = *b = 0;
}

static uint32_t *gm_safe_xfind(uintptr_t lo) {
    uint32_t *at = &gm_safe_xs_root;
    while (*at != 0 && gm_safe_xs[*at].lo != lo) at = lo < gm_safe_xs[*at].lo ? &gm_safe_xs[*at].left : &gm_safe_xs[*at].right;
    return at;
}

/* Under gm_rt_lock: the object `h` has the `size` bytes at `lo`; false without room for it,
 * and then it is taken for memory of C if C returns it. */
static bool gm_safe_expose_locked(uintptr_t lo, size_t size, uint64_t h) {
    uint32_t *at = gm_safe_xfind(lo);
    uint32_t i = *at;
    if (i == 0) {
        if (gm_safe_xs_free != 0) {
            i = gm_safe_xs_free;
            gm_safe_xs_free = gm_safe_xs[i].left;
        } else {
#ifndef GM_FREESTANDING
            if (gm_safe_xs_len >= gm_safe_xs_cap) {
                uint32_t ncap = gm_safe_xs_cap != 0 ? gm_safe_xs_cap * 2 : 64;
                gm_safe_xnode *nx = (gm_safe_xnode *)GM_LIBC(realloc)(gm_safe_xs, ncap * sizeof *nx);
                if (nx != NULL) {
                    gm_safe_xs = nx;
                    gm_safe_xs_cap = ncap;
                }
            }
#endif
            if (gm_safe_xs_len >= gm_safe_xs_cap) {
                return false;
            }
            i = gm_safe_xs_len++;
        }
        static uint32_t seed = 2463534242u;
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        gm_safe_xnode *n = &gm_safe_xs[i];
        n->lo = lo;
        n->prio = seed;
        at = &gm_safe_xs_root;
        while (*at != 0 && gm_safe_xs[*at].prio >= seed) at = lo < gm_safe_xs[*at].lo ? &gm_safe_xs[*at].left : &gm_safe_xs[*at].right;
        uint32_t below = *at;
        *at = i;
        gm_safe_xsplit(below, lo, &n->left, &n->right);
    }
    gm_safe_xs[i].size = size;
    gm_safe_xs[i].h = h;
    return true;
}

/* Remembers the live object `h` as one whose address C has, to give a pointer that comes back
 * from C its capability. */
GM_API void gm_safe_expose(uint64_t h) {
    gm_cap *c = gm_safe_live(h);
    if (c == NULL || (GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_RELAXED) & (GM_CAP_EXPOSED | GM_CAP_FOREIGN)) != 0) return;
    gm_rt_acquire();
    bool ok = gm_safe_expose_locked(c->lo, (c->gen_flags & GM_CAP_FUNC) != 0 ? 1 : c->orig_size, h);
    gm_rt_release();
    if (ok) GM_SAFE_OR(&c->gen_flags, (uint64_t)GM_CAP_EXPOSED, __ATOMIC_ACQ_REL);
}

/* The object `h`, at `lo`, is no more. */
static void gm_safe_unexpose(uint64_t h, uintptr_t lo) {
    gm_rt_acquire();
    uint32_t *at = gm_safe_xfind(lo);
    uint32_t i = *at;
    if (i != 0 && gm_safe_xs[i].h == h) {
        uint32_t a = gm_safe_xs[i].left, b = gm_safe_xs[i].right;
        while (a != 0 && b != 0) {
            if (gm_safe_xs[a].prio >= gm_safe_xs[b].prio) {
                *at = a;
                at = &gm_safe_xs[a].right;
                a = *at;
            } else {
                *at = b;
                at = &gm_safe_xs[b].left;
                b = *at;
            }
        }
        *at = a != 0 ? a : b;
        gm_safe_xs[i].left = gm_safe_xs_free;
        gm_safe_xs_free = i;
    }
    gm_rt_release();
}

/* The exposed object that address `a` is in or (if in none) just past the end of; 0 if none. */
static uint64_t gm_safe_exposed_at(uintptr_t a) {
    gm_rt_acquire();
    uint32_t t = gm_safe_xs_root, best = 0;
    while (t != 0) {
        if (gm_safe_xs[t].lo <= a) {
            best = t;
            t = gm_safe_xs[t].right;
        } else {
            t = gm_safe_xs[t].left;
        }
    }
    uint64_t h = best != 0 && a - gm_safe_xs[best].lo <= gm_safe_xs[best].size ? gm_safe_xs[best].h : 0;
    gm_rt_release();
    return gm_safe_live(h) != NULL ? h : 0;
}

/* ---- reclaiming memory ---------------------------------------------------------------- */

/* Frees what a freed capability no longer needs. */
static void gm_safe_release(uint32_t idx, void *payload, uint64_t *aux) {
#ifndef GM_FREESTANDING
    GM_LIBC(free)(payload);
#else
    (void)payload;
#endif
    gm_safe_aux_free(aux);
    gm_safe_free_idx(idx);
}

#ifdef GM_SAFE_THREADS

GM_API GM_TLS gm_safe_thread gm_safe_me;
GM_API int gm_safe_waiting;
static uint64_t gm_safe_epoch = 1;
static gm_safe_thread *gm_safe_threads;     /* guarded by gm_rt_lock */
static int gm_safe_threaded;                /* a second thread has run Gamma code */

typedef struct { uint32_t idx; void *payload; uint64_t *aux; } gm_safe_retired;
#define GM_SAFE_BATCH 512
struct gm_safe_batch { gm_safe_batch *next; uint64_t epoch; size_t n, bytes; gm_safe_retired items[GM_SAFE_BATCH]; };

/* Freed memory without a thread to wait for it: what a system or foreign call still used
 * when its batch was free (epoch 0), and what threads left when they ended (both guarded by
 * gm_rt_lock). */
static gm_safe_batch *gm_safe_orphans;

/* Freed memory that a thread keeps waiting before it waits for the other threads itself. */
#define GM_SAFE_MAX_WAITING_BYTES ((size_t)64 << 20)
#define GM_SAFE_MAX_WAITING_BATCHES 1024

/* The thread uses memory again (it did not, or not since the epoch it has seen). Whoever reads
 * the epoch it stores knows of all that it did before, such as what a call has pinned. */
static inline void gm_safe_online(gm_safe_thread *me) {
    GM_SAFE_STORE(&me->epoch, GM_SAFE_LOAD(&gm_safe_epoch, __ATOMIC_RELAXED), __ATOMIC_RELEASE);
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
}

static inline void gm_safe_offline(gm_safe_thread *me) { GM_SAFE_STORE(&me->epoch, 0, __ATOMIC_RELEASE); }

GM_API void gm_safe_quiesce(void) {
    gm_safe_thread *me = &gm_safe_me;
    if (me->epoch == 0 || me->epoch == GM_SAFE_LOAD(&gm_safe_epoch, __ATOMIC_RELAXED)) return;
    gm_safe_online(me);
}

/* The oldest epoch that a thread has seen last, `self` aside. */
static uint64_t gm_safe_oldest(const gm_safe_thread *self) {
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    gm_rt_acquire();
    uint64_t now = GM_SAFE_LOAD(&gm_safe_epoch, __ATOMIC_RELAXED), min = now;
    for (gm_safe_thread *t = gm_safe_threads; t != NULL; t = t->next) {
        if (t == self) continue;
        uint64_t e = GM_SAFE_LOAD(&t->epoch, __ATOMIC_ACQUIRE);
        if (e != 0 && e < min) min = e;
    }
    /* All have caught up: they need not look any more, until the next batch. */
    GM_SAFE_STORE(&gm_safe_waiting, min != now, __ATOMIC_RELAXED);
    gm_rt_release();
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    return min;
}

/* Waits until every other thread has been at a point where it uses no memory. */
static void gm_safe_synchronize(void) {
    if (!GM_SAFE_LOAD(&gm_safe_threaded, __ATOMIC_SEQ_CST)) return;
    gm_safe_thread *me = &gm_safe_me;
    uint64_t mine = me->epoch;
    /* Two threads may wait for each other: this one uses no memory meanwhile. */
    gm_safe_offline(me);
    uint64_t target = __atomic_add_fetch(&gm_safe_epoch, 1, __ATOMIC_SEQ_CST);
    for (unsigned spins = 0; gm_safe_oldest(me) < target; spins++) {
        if (spins >= 16) gm_thread_yield();
    }
    if (mine != 0) gm_safe_online(me);
}

/* Frees the contents of a batch that no thread can be using; what a system or foreign call
 * is using goes to the orphans. */
static void gm_safe_batch_free(gm_safe_batch *b) {
    size_t kept = 0;
    for (size_t i = 0; i < b->n; i++) {
        gm_safe_retired r = b->items[i];
        if (GM_SAFE_LOAD(&gm_safe_slot(r.idx)->uses, __ATOMIC_ACQUIRE) != 0) b->items[kept++] = r;
        else gm_safe_release(r.idx, r.payload, r.aux);
    }
    if (kept == 0) {
        GM_LIBC(free)(b);
        return;
    }
    b->n = kept;
    b->epoch = 0;
    gm_rt_acquire();
    b->next = gm_safe_orphans;
    gm_safe_orphans = b;
    gm_rt_release();
}

static void gm_safe_adopt_orphans(uint64_t oldest) {
    if (GM_SAFE_LOAD(&gm_safe_orphans, __ATOMIC_ACQUIRE) == NULL) return;
    gm_rt_acquire();
    gm_safe_batch *all = gm_safe_orphans, *later = NULL, *ready = NULL;
    while (all != NULL) {
        gm_safe_batch *b = all;
        all = b->next;
        gm_safe_batch **to = b->epoch <= oldest ? &ready : &later;
        b->next = *to;
        *to = b;
    }
    gm_safe_orphans = later;
    gm_rt_release();
    while (ready != NULL) {
        gm_safe_batch *b = ready;
        ready = b->next;
        gm_safe_batch_free(b);
    }
}

/* Frees this thread's batches that no thread can be using. */
static void gm_safe_reclaim(gm_safe_thread *me) {
    /* This thread is freeing, so it is in the middle of no access itself. */
    uint64_t oldest = gm_safe_oldest(me);
    while (me->batches != NULL && me->batches->epoch <= oldest) {
        gm_safe_batch *b = me->batches;
        me->batches = b->next;
        if (b->next == NULL) me->batches_end = NULL;
        me->nbatches--;
        me->batch_bytes -= b->bytes;
        gm_safe_batch_free(b);
    }
    gm_safe_adopt_orphans(oldest);
}

/* What this thread has freed since the last batch waits for the others from now on. */
static void gm_safe_seal(gm_safe_thread *me) {
    gm_safe_batch *b = me->open;
    if (b == NULL) return;
    me->open = NULL;
    b->next = NULL;
    b->epoch = __atomic_add_fetch(&gm_safe_epoch, 1, __ATOMIC_SEQ_CST);
    GM_SAFE_STORE(&gm_safe_waiting, 1, __ATOMIC_RELAXED);
    if (me->batches_end != NULL) me->batches_end->next = b;
    else me->batches = b;
    me->batches_end = b;
    me->nbatches++;
    me->batch_bytes += b->bytes;
    gm_safe_reclaim(me);
    if (me->batch_bytes > GM_SAFE_MAX_WAITING_BYTES || me->nbatches > GM_SAFE_MAX_WAITING_BATCHES) {
        gm_safe_synchronize();
        gm_safe_reclaim(me);
    }
}

/* As gm_safe_retire, in a thread of C that runs no Gamma code and has freed memory which some
 * has seen: the threads that do see to it. */
static __attribute__((noinline)) void gm_safe_orphan(uint32_t idx, void *payload, uint64_t *aux, size_t bytes) {
    gm_safe_batch *b = (gm_safe_batch *)GM_LIBC(malloc)(offsetof(gm_safe_batch, items) + sizeof(gm_safe_retired));
    if (b == NULL) return;
    b->items[0] = (gm_safe_retired){idx, payload, aux};
    b->n = 1;
    b->bytes = bytes;
    uint64_t epoch = b->epoch = __atomic_add_fetch(&gm_safe_epoch, 1, __ATOMIC_SEQ_CST);
    GM_SAFE_STORE(&gm_safe_waiting, 1, __ATOMIC_RELAXED);
    gm_rt_acquire();
    b->next = gm_safe_orphans;
    gm_safe_orphans = b;
    gm_rt_release();
    if (epoch % 64 == 0) gm_safe_adopt_orphans(gm_safe_oldest(NULL));
}

/* The freed capability `idx` and its memory, to be reused once nothing uses them. */
static void gm_safe_retire(uint32_t idx, void *payload, uint64_t *aux, size_t bytes) {
    gm_safe_thread *me = &gm_safe_me;
    if (!GM_SAFE_LOAD(&gm_safe_threaded, __ATOMIC_SEQ_CST) && GM_SAFE_LOAD(&gm_safe_slot(idx)->uses, __ATOMIC_ACQUIRE) == 0) {
        gm_safe_release(idx, payload, aux);
        return;
    }
    if (!me->registered) {
        gm_safe_orphan(idx, payload, aux, bytes);
        return;
    }
    gm_safe_batch *b = me->open;
    if (b == NULL) {
        b = (gm_safe_batch *)GM_LIBC(malloc)(sizeof *b);
        if (b == NULL) {
            gm_safe_synchronize();
            /* (Memory in use by a call is lost, for want of memory to remember it.) */
            if (GM_SAFE_LOAD(&gm_safe_slot(idx)->uses, __ATOMIC_ACQUIRE) == 0) gm_safe_release(idx, payload, aux);
            return;
        }
        b->n = b->bytes = 0;
        me->open = b;
    }
    b->items[b->n++] = (gm_safe_retired){idx, payload, aux};
    b->bytes += bytes;
    if (b->n == GM_SAFE_BATCH || b->bytes > ((size_t)1 << 20)) gm_safe_seal(me);
}

static void gm_safe_register(gm_safe_thread *me) {
    gm_rt_acquire();
    me->registered = true;
    me->prev = NULL;
    me->next = gm_safe_threads;
    if (me->next != NULL) {
        me->next->prev = me;
        GM_SAFE_STORE(&gm_safe_threaded, 1, __ATOMIC_SEQ_CST);
    }
    gm_safe_threads = me;
    gm_rt_release();
}

/* The thread runs no more Gamma code: others see to what it freed. */
static void gm_safe_unregister(gm_safe_thread *me) {
    gm_safe_seal(me);
    gm_safe_offline(me);
    gm_rt_acquire();
    if (me->batches_end != NULL) {
        me->batches_end->next = gm_safe_orphans;
        gm_safe_orphans = me->batches;
    }
    me->batches = me->batches_end = NULL;
    me->nbatches = me->batch_bytes = 0;
    gm_safe_give_idxs(&me->free);
    gm_safe_give_idxs(&me->spare);
    if (me->prev != NULL) me->prev->next = me->next;
    else gm_safe_threads = me->next;
    if (me->next != NULL) me->next->prev = me->prev;
    me->registered = false;
    gm_rt_release();
}

GM_API int gm_safe_enter(void) {
    gm_safe_thread *me = &gm_safe_me;
    if (!me->registered) {
        gm_safe_register(me);
        gm_safe_online(me);
        return 2;
    }
    if (me->epoch != 0) return 0;
    gm_safe_online(me);
    return 1;
}

/* A thread that C started ends: its thread-local variables go, which its callbacks have
 * given capabilities. */
static void gm_safe_tls_end(void);
static void gm_safe_c_thread_end(void *arg) {
    (void)arg;
    gm_safe_tls_end();
    gm_rt_acquire();
    gm_safe_give_idxs(&gm_safe_me.free);
    gm_safe_give_idxs(&gm_safe_me.spare);
    gm_rt_release();
}

#ifdef _WIN32
static DWORD gm_safe_c_thread_key = FLS_OUT_OF_INDEXES;
static INIT_ONCE gm_safe_c_thread_once = INIT_ONCE_STATIC_INIT;
static void WINAPI gm_safe_c_thread_fls(PVOID arg) { gm_safe_c_thread_end(arg); }
static BOOL CALLBACK gm_safe_c_thread_init(PINIT_ONCE o, PVOID p, PVOID *c) {
    (void)o; (void)p; (void)c;
    gm_safe_c_thread_key = FlsAlloc(gm_safe_c_thread_fls);
    return TRUE;
}
static void gm_safe_c_thread_note(void) {
    InitOnceExecuteOnce(&gm_safe_c_thread_once, gm_safe_c_thread_init, NULL, NULL);
    if (gm_safe_c_thread_key != FLS_OUT_OF_INDEXES) FlsSetValue(gm_safe_c_thread_key, &gm_safe_me);
}
#else
static pthread_key_t gm_safe_c_thread_key;
static bool gm_safe_c_thread_keyed;
static void gm_safe_c_thread_init(void) {
    gm_safe_c_thread_keyed = pthread_key_create(&gm_safe_c_thread_key, gm_safe_c_thread_end) == 0;
}
static void gm_safe_c_thread_note(void) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, gm_safe_c_thread_init);
    if (gm_safe_c_thread_keyed) pthread_setspecific(gm_safe_c_thread_key, &gm_safe_me);
}
#endif

GM_API void gm_safe_leave(int state) {
    if (state == 2) {
        gm_safe_unregister(&gm_safe_me);
        if (gm_safe_tls_caps_len != 0) gm_safe_c_thread_note();
    }
    else if (state == 1) gm_safe_offline(&gm_safe_me);
}

/* The one thread of a forked copy of the process: the others are not there (it holds
 * gm_rt_lock). */
static void gm_safe_after_fork(void) {
    gm_safe_thread *me = &gm_safe_me;
    if (me->registered) {
        me->next = me->prev = NULL;
        gm_safe_threads = me;
    } else {
        gm_safe_threads = NULL;
    }
    memset(gm_safe_atomic_locks, 0, sizeof gm_safe_atomic_locks);
}

/* Another thread uses this thread's local `c` (through `p`): from here on, the local's
 * thread waits for it before the frame goes. The flag and the revocation are changes of one
 * word, so either this sees that the local is dead or its thread sees the flag. */
GM_API void gm_safe_share(gm_cap *c, gm_sptr p, size_t len, bool write, const char *file, uint32_t line, uint32_t col) {
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    if ((gf & GM_CAP_SHARED) == 0) gf = GM_SAFE_OR(&c->gen_flags, (uint64_t)GM_CAP_SHARED, __ATOMIC_SEQ_CST);
    if (((gf ^ p.cap) & GM_CAP_GEN_MASK) != 0) gm_safe_trap_uaf(p, len, write, file, line, col);
    if ((gf & GM_CAP_FREED) != 0) gm_safe_trap_oob(p, c, len, write, file, line, col);
}

/* The capability `h` if its uses are counted. Freed memory counts while it is not reused,
 * which it is not while it is in use: another thread may free it at any moment. */
static gm_cap *gm_safe_countable(uint64_t h) {
    if (h == 0) return NULL;
    gm_cap *c = gm_safe_slot((uint32_t)(h & GM_CAP_IDX_MASK));
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    return ((gf ^ h) & GM_CAP_GEN_MASK) == 0 && (gf & (GM_CAP_STATIC | GM_CAP_FUNC)) == 0 && h != GM_SAFE_FOREIGN_CAP ? c : NULL;
}

/* What `c` is a piece of, or NULL. */
static gm_cap *gm_safe_whole(gm_cap *c) {
    return (GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_RELAXED) & GM_CAP_PART) != 0 ? gm_safe_slot((uint32_t)(c->extra >> 32)) : NULL;
}

/* Keeps the memory of `h` while a call uses it. */
static void gm_safe_pin(uint64_t h) {
    for (gm_cap *c = gm_safe_countable(h); c != NULL; c = gm_safe_whole(c)) __atomic_fetch_add(&c->uses, 1, __ATOMIC_SEQ_CST);
}

static void gm_safe_unpin(uint64_t h) {
    for (gm_cap *c = gm_safe_countable(h), *up; c != NULL; c = up) {
        up = gm_safe_whole(c);
        __atomic_fetch_sub(&c->uses, 1, __ATOMIC_SEQ_CST);
    }
}

GM_API void gm_safe_sys_begin(const gm_sptr *args, size_t nargs) {
    for (size_t i = 0; i < nargs; i++) gm_safe_pin(args[i].cap);
    gm_safe_offline(&gm_safe_me);
}

GM_API void gm_safe_sys_end(const gm_sptr *args, size_t nargs) {
    if (gm_safe_me.registered) gm_safe_online(&gm_safe_me);
    for (size_t i = 0; i < nargs; i++) gm_safe_unpin(args[i].cap);
}

#else

static void gm_safe_retire(uint32_t idx, void *payload, uint64_t *aux, size_t bytes) {
    (void)bytes;
    gm_safe_release(idx, payload, aux);
}
GM_API int gm_safe_enter(void) { return 0; }
GM_API void gm_safe_leave(int state) { (void)state; }
GM_API void gm_safe_sys_begin(const gm_sptr *args, size_t nargs) { (void)args; (void)nargs; }
GM_API void gm_safe_sys_end(const gm_sptr *args, size_t nargs) { (void)args; (void)nargs; }

#endif

/* Writes `len` bytes at `p` to the standard output or error. */
GM_API void gm_safe_write(void (*write)(const uint8_t *, size_t), gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col) {
    if (len == 0) return;
    (void)gm_safe_check_r(p, len, file, line, col);
    gm_safe_sys_begin(&p, 1);
    write((const uint8_t *)p.ptr, len);
    gm_safe_sys_end(&p, 1);
}

/* ---- stack & TLS capability scopes ---------------------------------------------------- */

/* The storage of the local (or thread-local) `h` is about to be reused: nothing may access
 * it any more, and no other thread is in the middle of doing so when this returns. */
static void gm_safe_kill(gm_cap *c, uint64_t h) {
    if ((GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_RELAXED) & GM_CAP_FREED) != 0) return;
    uint64_t gf = GM_SAFE_OR(&c->gen_flags, (uint64_t)GM_CAP_FREED, __ATOMIC_SEQ_CST);
    GM_SAFE_STORE(&c->r_size, 0, __ATOMIC_RELEASE);
    GM_SAFE_STORE(&c->w_size, 0, __ATOMIC_RELEASE);
#ifdef GM_SAFE_THREADS
    if (__builtin_expect((gf & GM_CAP_SHARED) != 0, 0)) {
        gm_safe_synchronize();
        while (GM_SAFE_LOAD(&c->uses, __ATOMIC_ACQUIRE) != 0) gm_thread_yield();
    }
#endif
#ifdef GM_FREESTANDING
    if ((gf & GM_CAP_LENT) != 0) gm_trap("safe memory error: a local's scope ended while a fiber was using it as its stack", NULL, 0, 0);
#endif
    if ((gf & GM_CAP_EXPOSED) != 0) gm_safe_unexpose(h, c->lo);
    uint64_t *aux = c->aux;
    if (aux != NULL) {
        c->aux = NULL;
        gm_safe_aux_free(aux);
    }
}

/* Revokes a stack or TLS capability. */
GM_API void gm_safe_cap_revoke(uint64_t h) {
    if (h == 0) return;
    uint32_t idx = (uint32_t)(h & GM_CAP_IDX_MASK);
    gm_cap *c = gm_safe_slot(idx);
    if (((GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE) ^ h) & GM_CAP_GEN_MASK) != 0) return;
    gm_safe_kill(c, h);
    gm_safe_free_idx(idx);
}

/* What tells the threads' locals apart. */
static inline uint64_t gm_safe_owner(void) {
#ifdef GM_SAFE_THREADS
    return (uint64_t)(uintptr_t)&gm_safe_me;
#else
    return 0;
#endif
}

GM_API uint64_t gm_safe_stack_push(gm_safe_frame_cap *node, void *addr, size_t size) {
    uint64_t h = gm_safe_cap_new((uintptr_t)addr, size, GM_CAP_STACK, gm_safe_owner());
    node->cap = h;
    node->prev = gm_safe_stack_top;
    gm_safe_stack_top = node;
    return h;
}

GM_API void gm_safe_stack_pop(gm_safe_frame_cap *mark) {
    gm_safe_frame_cap *cur = gm_safe_stack_top;
    while (cur != mark && cur != NULL) {
        gm_safe_frame_cap *prev = cur->prev;
        gm_safe_cap_revoke(cur->cap);
        cur = prev;
    }
    gm_safe_stack_top = mark;
}

/* The scope of the local of `node` ends: pointers to it are dead. */
GM_API void gm_safe_local_end(gm_safe_frame_cap *node) {
    gm_safe_kill(gm_safe_slot((uint32_t)(node->cap & GM_CAP_IDX_MASK)), node->cap);
}

/* The scope of the local of `node` begins again (in a loop): it is a new object. Returns its
 * capability. */
GM_API uint64_t gm_safe_local_begin(gm_safe_frame_cap *node) {
    uint64_t old = node->cap;
    uint32_t idx = (uint32_t)(old & GM_CAP_IDX_MASK);
    gm_cap *c = gm_safe_slot(idx);
    gm_safe_kill(c, old);
    uint64_t gen = (old >> GM_CAP_IDX_BITS) + 1;
    if (__builtin_expect(gen > GM_CAP_MAX_GEN, 0)) {
        node->cap = gm_safe_cap_new(c->lo, c->orig_size, GM_CAP_STACK, gm_safe_owner());
    } else {
        c->r_size = c->w_size = c->orig_size;
        GM_SAFE_STORE(&c->gen_flags, (gen << GM_CAP_IDX_BITS) | GM_CAP_LIVE | GM_CAP_STACK, __ATOMIC_RELEASE);
        node->cap = (gen << GM_CAP_IDX_BITS) | idx;
    }
    return node->cap;
}

GM_API uint64_t gm_safe_reg_tls(void *addr, size_t size) {
    uint64_t h = gm_safe_cap_new((uintptr_t)addr, size, GM_CAP_TLS, gm_safe_owner());
#ifndef GM_FREESTANDING
    if (gm_safe_tls_caps_len == gm_safe_tls_caps_cap) {
        size_t ncap = gm_safe_tls_caps_cap ? gm_safe_tls_caps_cap * 2 : 16;
        uint64_t *nb = (uint64_t *)GM_LIBC(realloc)(gm_safe_tls_caps, ncap * sizeof(uint64_t));
        if (nb == NULL) gm_trap("out of memory", NULL, 0, 0);
        gm_safe_tls_caps = nb;
        gm_safe_tls_caps_cap = ncap;
    }
    gm_safe_tls_caps[gm_safe_tls_caps_len++] = h;
#endif
    return h;
}

#ifndef GM_FREESTANDING
/* The calling thread starts and ends: it runs Gamma code in between. */
static void gm_safe_thread_begin(void) {
    (void)gm_safe_enter();
}

static void gm_safe_tls_end(void) {
    for (size_t i = 0; i < gm_safe_tls_caps_len; i++) gm_safe_cap_revoke(gm_safe_tls_caps[i]);
    GM_LIBC(free)(gm_safe_tls_caps);
    gm_safe_tls_caps = NULL;
    gm_safe_tls_caps_len = gm_safe_tls_caps_cap = 0;
}

static void gm_safe_thread_end(void) {
    gm_safe_tls_end();
#ifdef GM_SAFE_THREADS
    gm_safe_unregister(&gm_safe_me);
#endif
}
#endif

/* A read-only view of `size` bytes at `p` that stay as they are (an environment variable's
 * value): the same capability each time, so that asking again and again costs no memory. */
GM_API gm_sptr gm_safe_static_view(const void *p, size_t size) {
    uint64_t h = gm_safe_exposed_at((uintptr_t)p);
    gm_cap *c = gm_safe_live(h);
    if (c == NULL || c->lo != (uintptr_t)p || c->orig_size != size) {
        h = gm_safe_cap_new((uintptr_t)p, size, GM_CAP_STATIC | GM_CAP_READONLY, 0);
        gm_safe_expose(h);
    }
    return (gm_sptr){(uintptr_t)p, h};
}

/* ---- InvisiCap aux array helpers ------------------------------------------------------ */

GM_API void gm_safe_clear_aux(uint64_t *aux, size_t off, size_t len) {
    if (len == 0) return;
    size_t pb = sizeof(uintptr_t);
    size_t w0 = off / pb;
    size_t w1 = (off + len - 1) / pb;
    for (size_t w = w0; w <= w1; w++) {
        GM_SAFE_STORE(&aux[w], 0ULL, __ATOMIC_RELAXED);
    }
}

/* ---- static / constant initialization ------------------------------------------------- */

GM_API void gm_safe_init_statics(const gm_safe_static_desc *descs, size_t n) {
    /* The capability of C's memory is there from the start. */
    gm_safe_free_idx(gm_safe_alloc_idx());
    for (size_t i = 0; i < n; i++) {
        uint64_t h = gm_safe_cap_new((uintptr_t)descs[i].addr, descs[i].size,
                                     descs[i].flags | GM_CAP_STATIC, descs[i].fn_sig);
        *descs[i].handle = h;
        if (descs[i].entry != NULL) {
            gm_cap *c = gm_safe_slot((uint32_t)(h & GM_CAP_IDX_MASK));
            c->entry = (uintptr_t)descs[i].entry;
        }
    }
}

GM_API void gm_safe_init_aux_table(const gm_safe_aux_desc *descs, size_t n) {
    for (size_t i = 0; i < n; i++) {
        uint64_t oh = *descs[i].owner_handle;
        uint64_t th = *descs[i].target_handle;
        if (oh == 0 || th == 0) continue;
        gm_cap *c = gm_safe_slot((uint32_t)(oh & GM_CAP_IDX_MASK));
        if ((descs[i].offset & (sizeof(uintptr_t) - 1)) != 0) continue;
        uint64_t *aux = gm_safe_ensure_aux(c);
        aux[descs[i].offset / sizeof(uintptr_t)] = th;
    }
}

/* The whole accesses, for what a view does not hold. */
GM_API GM_SAFE_COLD void gm_safe_slow_r(gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col) { (void)gm_safe_check_r(p, len, file, line, col); }
GM_API GM_SAFE_COLD void gm_safe_slow_store(gm_sptr p, const void *src, size_t len, const char *file, uint32_t line, uint32_t col) {
    gm_safe_store_bytes(p, src, len, file, line, col);
}
GM_API GM_SAFE_COLD gm_sptr gm_safe_slow_load_ptr(gm_sptr p, const char *file, uint32_t line, uint32_t col) { return gm_safe_load_ptr(p, file, line, col); }
GM_API GM_SAFE_COLD void gm_safe_slow_store_ptr(gm_sptr p, gm_sptr v, const char *file, uint32_t line, uint32_t col) { gm_safe_store_ptr(p, v, file, line, col); }

/* ---- checked memory transfer & strings ------------------------------------------------ */

/* The capabilities of the `n` words at `p`, read from memory of C, to dst[0..n]. */
static void gm_safe_foreign_caps(uintptr_t p, uint64_t *dst, size_t n) {
    for (size_t k = 0; k < n; k++) dst[k] = gm_safe_from_c(GM_LD(void *, p + k * sizeof(uintptr_t)), NULL, 0).cap;
}

GM_API void gm_safe_load_sb(gm_sptr src, uint8_t *dst_b, uint64_t *dst_c, size_t size, size_t nwords,
                            const char *file, uint32_t line, uint32_t col) {
    if (size == 0) return;
    gm_cap *c = gm_safe_check_r(src, size, file, line, col);
    size_t off = (size_t)(src.ptr - c->lo);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_sync(c, off, size);
    memcpy(dst_b, (const void *)src.ptr, size);
    uint64_t *aux = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
    if (gm_safe_is_c(c)) {
        size_t n = size / sizeof(uintptr_t) < nwords ? size / sizeof(uintptr_t) : nwords;
        gm_safe_foreign_caps((uintptr_t)dst_b, dst_c, n);
        for (size_t k = n; k < nwords; k++) dst_c[k] = 0;
        return;
    }
    if (aux != NULL && (off & (sizeof(uintptr_t) - 1)) == 0) {
        size_t w0 = off / sizeof(uintptr_t);
        size_t full = size / sizeof(uintptr_t);
        for (size_t k = 0; k < full && k < nwords; k++) {
            dst_c[k] = GM_SAFE_LOAD(&aux[w0 + k], __ATOMIC_RELAXED);
        }
        for (size_t k = full; k < nwords; k++) dst_c[k] = 0;
    } else {
        memset(dst_c, 0, nwords * sizeof(uint64_t));
    }
}

GM_API void gm_safe_store_sb(gm_sptr dst, const uint8_t *src_b, const uint64_t *src_c, size_t size, size_t nwords,
                             const char *file, uint32_t line, uint32_t col) {
    if (size == 0) return;
    gm_cap *c = gm_safe_check_w(dst, size, file, line, col);
    memcpy((void *)dst.ptr, src_b, size);
    size_t off = (size_t)(dst.ptr - c->lo);
    bool aligned = (off & (sizeof(uintptr_t) - 1)) == 0;
    bool any_cap = false;
    if (aligned) {
        size_t full = size / sizeof(uintptr_t);
        for (size_t k = 0; k < full && k < nwords; k++) {
            if (src_c[k] != 0) { any_cap = true; break; }
        }
    }
    uint64_t *aux = any_cap ? gm_safe_ensure_aux(c) : GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
    if (aux == NULL) {
        for (size_t k = 0; any_cap && k < size / sizeof(uintptr_t) && k < nwords; k++) gm_safe_expose(src_c[k]);
        return;
    }
    if (aligned) {
        size_t w0 = off / sizeof(uintptr_t);
        size_t full = size / sizeof(uintptr_t);
        for (size_t k = 0; k < full && k < nwords; k++) {
            GM_SAFE_STORE(&aux[w0 + k], src_c[k], __ATOMIC_RELAXED);
        }
        if (size % sizeof(uintptr_t) != 0) {
            GM_SAFE_STORE(&aux[w0 + full], 0ULL, __ATOMIC_RELAXED);
        }
    } else {
        gm_safe_clear_aux(aux, off, size);
    }
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_stored(c, off, size);
}

/* Moves the shadow of `len` bytes from `soff` in `sc` to `doff` in `dc`. */
static void gm_safe_move_caps(gm_cap *dc, size_t doff, gm_cap *sc, size_t soff, size_t len) {
    uint64_t *saux = GM_SAFE_LOAD(&sc->aux, __ATOMIC_ACQUIRE);
    uint64_t *daux = GM_SAFE_LOAD(&dc->aux, __ATOMIC_ACQUIRE);
    if (saux == NULL && daux == NULL) return;
    size_t pb = sizeof(uintptr_t);
    if ((doff & (pb - 1)) != 0 || (soff & (pb - 1)) != 0 || saux == NULL) {
        if (daux != NULL) gm_safe_clear_aux(daux, doff, len);
        return;
    }
    size_t nw = len / pb;
    size_t dw0 = doff / pb;
    size_t sw0 = soff / pb;
    /* Copy capabilities only if any source word in range actually holds one (or dest already has aux). */
    bool any = daux != NULL;
    for (size_t k = 0; !any && k < nw; k++) any = GM_SAFE_LOAD(&saux[sw0 + k], __ATOMIC_RELAXED) != 0;
    if (!any) return;
    if (daux == NULL) daux = gm_safe_ensure_aux(dc);
    if (daux == NULL) {
        for (size_t k = 0; k < nw; k++) gm_safe_expose(GM_SAFE_LOAD(&saux[sw0 + k], __ATOMIC_RELAXED));
        return;
    }
    if (dc == sc && dw0 > sw0) {
        for (size_t k = nw; k > 0; k--) {
            uint64_t v = GM_SAFE_LOAD(&saux[sw0 + k - 1], __ATOMIC_RELAXED);
            GM_SAFE_STORE(&daux[dw0 + k - 1], v, __ATOMIC_RELAXED);
        }
    } else {
        for (size_t k = 0; k < nw; k++) {
            uint64_t v = GM_SAFE_LOAD(&saux[sw0 + k], __ATOMIC_RELAXED);
            GM_SAFE_STORE(&daux[dw0 + k], v, __ATOMIC_RELAXED);
        }
    }
    if ((len & (pb - 1)) != 0) GM_SAFE_STORE(&daux[dw0 + nw], 0ULL, __ATOMIC_RELAXED);
}

/* `pointers`: the elements moved may hold pointers. */
GM_API void gm_safe_memmove(gm_sptr dst, gm_sptr src, size_t len, bool pointers, const char *file, uint32_t line, uint32_t col) {
    if (len == 0) return;
    gm_cap *dc = gm_safe_check_w(dst, len, file, line, col);
    gm_cap *sc = gm_safe_check_r(src, len, file, line, col);
    size_t doff = (size_t)(dst.ptr - dc->lo);
    size_t soff = (size_t)(src.ptr - sc->lo);
    if (GM_SAFE_IN_C(sc)) gm_safe_ffi_sync(sc, soff, len);
    memmove((void *)dst.ptr, (const void *)src.ptr, len);
    if (pointers && gm_safe_is_c(sc) && !gm_safe_is_c(dc) && (doff & (sizeof(uintptr_t) - 1)) == 0) {
        gm_safe_foreign_caps(dst.ptr, gm_safe_ensure_aux(dc) + doff / sizeof(uintptr_t), len / sizeof(uintptr_t));
    } else {
        gm_safe_move_caps(dc, doff, sc, soff, len);
    }
    if (GM_SAFE_IN_C(dc)) gm_safe_ffi_stored(dc, doff, len);
}

GM_API uintptr_t gm_safe_cstr_len(gm_sptr p, const char *file, uint32_t line, uint32_t col) {
    gm_cap *c = gm_safe_check_r(p, 1, file, line, col);
    size_t avail = c->r_size - (size_t)(p.ptr - c->lo);
    const uint8_t *s = (const uint8_t *)p.ptr;
    for (size_t i = 0; i < avail; i++) {
        if (s[i] == 0) return (uintptr_t)i;
    }
    gm_safe_trap_oob(p, c, avail + 1, false, file, line, col);
}

/* ---- checked atomic pointer operations ------------------------------------------------ */

GM_API gm_sptr gm_safe_atomic_load_ptr(gm_sptr p, int ord, const char *file, uint32_t line, uint32_t col) {
    (void)ord;
    gm_cap *c = gm_safe_check_r(p, sizeof(uintptr_t), file, line, col);
    size_t off = (size_t)(p.ptr - c->lo);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_sync(c, off, sizeof(uintptr_t));
    gm_safe_ptr_lock(p.ptr);
    uintptr_t v = GM_SAFE_LOAD((const uintptr_t *)p.ptr, __ATOMIC_SEQ_CST);
    uint64_t *aux = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
    uint64_t cap = (aux != NULL && (off & (sizeof(uintptr_t) - 1)) == 0)
                 ? GM_SAFE_LOAD(&aux[off / sizeof(uintptr_t)], __ATOMIC_SEQ_CST) : 0;
    gm_safe_ptr_unlock(p.ptr);
    if (gm_safe_is_c(c)) return gm_safe_from_c((void *)v, NULL, 0);
    return (gm_sptr){v, cap};
}

GM_API void gm_safe_atomic_store_ptr(gm_sptr p, gm_sptr v, int ord, const char *file, uint32_t line, uint32_t col) {
    (void)ord;
    gm_cap *c = gm_safe_check_w(p, sizeof(uintptr_t), file, line, col);
    size_t off = (size_t)(p.ptr - c->lo);
    uint64_t *aux = (v.cap != 0 && (off & (sizeof(uintptr_t) - 1)) == 0)
                  ? gm_safe_ensure_aux(c) : GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
    if (gm_safe_is_c(c)) gm_safe_expose(v.cap);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_sync(c, off, sizeof(uintptr_t));
    gm_safe_ptr_lock(p.ptr);
    GM_SAFE_STORE((uintptr_t *)p.ptr, v.ptr, __ATOMIC_SEQ_CST);
    if (aux != NULL) {
        if ((off & (sizeof(uintptr_t) - 1)) == 0) {
            GM_SAFE_STORE(&aux[off / sizeof(uintptr_t)], v.cap, __ATOMIC_SEQ_CST);
        } else {
            gm_safe_clear_aux(aux, off, sizeof(uintptr_t));
        }
    }
    gm_safe_ptr_unlock(p.ptr);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_stored(c, off, sizeof(uintptr_t));
}

GM_API gm_sptr gm_safe_atomic_swap_ptr(gm_sptr p, gm_sptr v, int ord, const char *file, uint32_t line, uint32_t col) {
    (void)ord;
    gm_cap *c = gm_safe_check_w(p, sizeof(uintptr_t), file, line, col);
    size_t off = (size_t)(p.ptr - c->lo);
    uint64_t *aux = (v.cap != 0 && (off & (sizeof(uintptr_t) - 1)) == 0)
                  ? gm_safe_ensure_aux(c) : GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
    if (gm_safe_is_c(c)) gm_safe_expose(v.cap);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_sync(c, off, sizeof(uintptr_t));
    gm_safe_ptr_lock(p.ptr);
    uintptr_t old_v = GM_SAFE_LOAD((const uintptr_t *)p.ptr, __ATOMIC_SEQ_CST);
    uint64_t old_c = (aux != NULL && (off & (sizeof(uintptr_t) - 1)) == 0)
                   ? GM_SAFE_LOAD(&aux[off / sizeof(uintptr_t)], __ATOMIC_SEQ_CST) : 0;
    GM_SAFE_STORE((uintptr_t *)p.ptr, v.ptr, __ATOMIC_SEQ_CST);
    if (aux != NULL) {
        if ((off & (sizeof(uintptr_t) - 1)) == 0) {
            GM_SAFE_STORE(&aux[off / sizeof(uintptr_t)], v.cap, __ATOMIC_SEQ_CST);
        } else {
            gm_safe_clear_aux(aux, off, sizeof(uintptr_t));
        }
    }
    gm_safe_ptr_unlock(p.ptr);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_stored(c, off, sizeof(uintptr_t));
    if (gm_safe_is_c(c)) return gm_safe_from_c((void *)old_v, NULL, 0);
    return (gm_sptr){old_v, old_c};
}

GM_API bool gm_safe_atomic_cas_ptr(gm_sptr p, gm_sptr *exp, gm_sptr des, int ok_ord, int fail_ord,
                                   const char *file, uint32_t line, uint32_t col) {
    (void)ok_ord;
    (void)fail_ord;
    gm_cap *c = gm_safe_check_w(p, sizeof(uintptr_t), file, line, col);
    size_t off = (size_t)(p.ptr - c->lo);
    uint64_t *aux = (des.cap != 0 && (off & (sizeof(uintptr_t) - 1)) == 0)
                  ? gm_safe_ensure_aux(c) : GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
    if (gm_safe_is_c(c)) gm_safe_expose(des.cap);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_sync(c, off, sizeof(uintptr_t));
    gm_safe_ptr_lock(p.ptr);
    uintptr_t cur_v = GM_SAFE_LOAD((const uintptr_t *)p.ptr, __ATOMIC_SEQ_CST);
    uint64_t cur_c = (aux != NULL && (off & (sizeof(uintptr_t) - 1)) == 0)
                   ? GM_SAFE_LOAD(&aux[off / sizeof(uintptr_t)], __ATOMIC_SEQ_CST) : 0;
    bool eq = (cur_v == exp->ptr);
    if (eq) {
        GM_SAFE_STORE((uintptr_t *)p.ptr, des.ptr, __ATOMIC_SEQ_CST);
        if (aux != NULL) {
            if ((off & (sizeof(uintptr_t) - 1)) == 0) {
                GM_SAFE_STORE(&aux[off / sizeof(uintptr_t)], des.cap, __ATOMIC_SEQ_CST);
            } else {
                gm_safe_clear_aux(aux, off, sizeof(uintptr_t));
            }
        }
    } else {
        *exp = (gm_sptr){cur_v, cur_c};
    }
    gm_safe_ptr_unlock(p.ptr);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_stored(c, off, sizeof(uintptr_t));
    if (!eq && gm_safe_is_c(c)) *exp = gm_safe_from_c((void *)cur_v, NULL, 0);
    return eq;
}

/* The capability of the block that C has allocated and `a` is in (rt_safe_heap.c), or 0. */
static uint64_t gm_safe_c_block(uintptr_t a);

/* ---- foreign C boundary marshalling --------------------------------------------------- */

GM_API void *gm_safe_to_c(gm_sptr p, const char *file, uint32_t line, uint32_t col) {
    if (GM_SAFE_NO_ADDR(p.ptr) || gm_safe_is_foreign(p)) return (void *)p.ptr;
    if (p.cap == 0) gm_safe_trap_null(p.ptr, file, line, col);
    gm_cap *c = gm_safe_live(p.cap);
    if (c == NULL) gm_safe_trap_uaf(p, 0, false, file, line, col);
    gm_safe_expose(p.cap);
    return (void *)((c->gen_flags & GM_CAP_FUNC) != 0 ? c->lo : p.ptr);
}

GM_API void *gm_safe_to_c_fn(gm_sptr p, const char *file, uint32_t line, uint32_t col) {
    if (GM_SAFE_NO_ADDR(p.ptr) || gm_safe_is_foreign(p)) return (void *)p.ptr;
    (void)gm_safe_check_fn(p, 0, file, line, col);
    gm_safe_expose(p.cap);
    return (void *)gm_safe_slot((uint32_t)(p.cap & GM_CAP_IDX_MASK))->lo;
}

/* 2 if address `a` is in the live object `h`, 1 if it is just past its end, else 0. */
static int gm_safe_cap_contains(uint64_t h, uintptr_t a) {
    gm_cap *c = gm_safe_live(h);
    if (c == NULL || (c->gen_flags & GM_CAP_FUNC) != 0 || h == GM_SAFE_FOREIGN_CAP || a < c->lo) return 0;
    size_t d = (size_t)(a - c->lo);
    return d < c->r_size ? 2 : d == c->r_size ? 1 : 0;
}

/* The object among `args` that `a` is in; *end is set to one that it is just past. */
static uint64_t gm_safe_match(uintptr_t a, const gm_sptr *args, size_t nargs, uint64_t *end) {
    for (size_t i = 0; i < nargs; i++) {
        int fit = gm_safe_cap_contains(args[i].cap, a);
        if (fit == 2) return args[i].cap;
        if (fit == 1 && *end == 0) *end = args[i].cap;
    }
    return 0;
}

/* The pointer `raw` from C, with the capability of the object it points to: one of the
 * arguments of the call it comes from or of a call in progress, another that C has seen, or
 * else memory of C. An address in an object is preferred to one past the end of another. */
GM_API gm_sptr gm_safe_from_c(void *raw, const gm_sptr *args, size_t nargs) {
    uintptr_t a = (uintptr_t)raw;
    if (GM_SAFE_NO_ADDR(a)) return (gm_sptr){a, 0};
    uint64_t end = 0;
    uint64_t h = gm_safe_match(a, args, nargs, &end);
    for (gm_safe_ffi_frame *f = gm_safe_ffi_top; h == 0 && f != NULL; f = f->prev) h = gm_safe_match(a, f->args, f->nargs, &end);
    if (h == 0) {
        h = gm_safe_exposed_at(a);
        gm_cap *c = gm_safe_live(h);
        if (c != NULL && (c->gen_flags & GM_CAP_FUNC) != 0) {
            if (a == c->lo) return (gm_sptr){a, h};
            h = 0;
        }
        if (gm_safe_cap_contains(h, a) != 2) {
            uint64_t b = gm_safe_c_block(a);
            if (b != 0) h = b;
            else if (end != 0) h = end;
        }
    }
    return (gm_sptr){a, h != 0 ? h : GM_SAFE_FOREIGN_CAP};
}

/* Sorts the n pointers `raw` with their capabilities (heapsort: C's comparison callbacks may
 * be what is running). */
static void gm_safe_ffi_sort(uintptr_t *raw, uint64_t *caps, size_t n) {
    size_t start = n / 2, end = n;
    while (end > 1) {
        if (start > 0) {
            start--;
        } else {
            end--;
            uintptr_t r = raw[0];
            uint64_t c = caps[0];
            raw[0] = raw[end];
            caps[0] = caps[end];
            raw[end] = r;
            caps[end] = c;
        }
        size_t i = start;
        uintptr_t r = raw[i];
        uint64_t c = caps[i];
        for (;;) {
            size_t k = 2 * i + 1;
            if (k >= end) break;
            if (k + 1 < end && raw[k + 1] > raw[k]) k++;
            if (raw[k] <= r) break;
            raw[i] = raw[k];
            caps[i] = caps[k];
            i = k;
        }
        raw[i] = r;
        caps[i] = c;
    }
}

/* Memory for a foreign call's records: from the frame while there is room. */
static void *gm_safe_ffi_words(gm_safe_ffi_frame *f, size_t words) {
    if (words <= GM_SAFE_FFI_INLINE_WORDS - f->words_used) {
        void *p = &f->words_inline[f->words_used];
        f->words_used += words;
        return p;
    }
#ifdef GM_FREESTANDING
    return gm_safe_aux_new(words);
#else
    void *p = words <= SIZE_MAX / sizeof(uint64_t) ? GM_LIBC(malloc)(words * sizeof(uint64_t)) : NULL;
    if (p == NULL) gm_trap("out of memory for a foreign call", NULL, 0, 0);
    return p;
#endif
}

static void gm_safe_ffi_words_free(gm_safe_ffi_frame *f, void *p) {
    if (p == NULL || ((uintptr_t)p >= (uintptr_t)f->words_inline && (uintptr_t)p < (uintptr_t)(f->words_inline + GM_SAFE_FFI_INLINE_WORDS))) return;
    gm_safe_aux_free((uint64_t *)p);
}

/* Records words [first, first + n) of `o` as they are now. */
static void gm_safe_ffi_record(gm_safe_ffi_obj *o, size_t first, size_t n) {
    size_t a = first > o->first ? first : o->first;
    size_t b = first + n < o->first + o->count ? first + n : o->first + o->count;
    uint64_t *aux = GM_SAFE_LOAD(&o->cap->aux, __ATOMIC_ACQUIRE);
    for (size_t w = a; w < b; w++) {
        memcpy(&o->raw[w - o->first], (const uint8_t *)o->cap->lo + w * sizeof(uintptr_t), sizeof(uintptr_t));
        o->caps[w - o->first] = aux != NULL ? GM_SAFE_LOAD(&aux[w], __ATOMIC_RELAXED) : 0;
    }
}

/* A pointer that an object of the calls in progress held at address `raw`. */
static uint64_t gm_safe_ffi_find(gm_safe_ffi_frame *f, uintptr_t raw) {
    uint64_t end = 0;
    for (; f != NULL; f = f->prev) {
        for (size_t i = 0; i < f->nobjs; i++) {
            gm_safe_ffi_obj *o = &f->objs[i];
            size_t lo = 0, hi = o->nsorted;
            while (lo < hi) {
                size_t mid = lo + (hi - lo) / 2;
                if (o->sorted_raw[mid] < raw) lo = mid + 1;
                else hi = mid;
            }
            for (; lo < o->nsorted && o->sorted_raw[lo] == raw; lo++) {
                int fit = gm_safe_cap_contains(o->sorted_caps[lo], raw);
                if (fit == 2 || (fit == 0 && gm_safe_live(o->sorted_caps[lo]) != NULL)) return o->sorted_caps[lo];
                if (fit == 1 && end == 0) end = o->sorted_caps[lo];
            }
        }
    }
    return end;
}

/* C may have moved the pointers of `o`: gives the words [first, first + n) the capabilities
 * of what they point to now. */
static void gm_safe_ffi_sync_obj(gm_safe_ffi_frame *f, gm_safe_ffi_obj *o, size_t first, size_t n) {
    size_t a = first > o->first ? first : o->first;
    size_t b = first + n < o->first + o->count ? first + n : o->first + o->count;
    uint64_t *aux = GM_SAFE_LOAD(&o->cap->aux, __ATOMIC_ACQUIRE);
    for (size_t w = a; w < b; w++) {
        uintptr_t raw;
        memcpy(&raw, (const uint8_t *)o->cap->lo + w * sizeof(uintptr_t), sizeof raw);
        if (raw == o->raw[w - o->first]) continue;
        uint64_t cur = aux != NULL ? GM_SAFE_LOAD(&aux[w], __ATOMIC_RELAXED) : 0;
        uint64_t h = 0;
        if (!GM_SAFE_NO_ADDR(raw)) {
            h = gm_safe_ffi_find(f, raw);
            if (gm_safe_cap_contains(h, raw) != 2 && gm_safe_cap_contains(cur, raw) == 2) h = cur;
            if (h == 0) h = gm_safe_from_c((void *)raw, NULL, 0).cap;
        }
        if (h != cur) {
            if (aux == NULL) aux = gm_safe_ensure_aux(o->cap);
            GM_SAFE_STORE(&aux[w], h, __ATOMIC_RELAXED);
        }
        o->raw[w - o->first] = raw;
        o->caps[w - o->first] = h;
    }
}

/* Gamma code that C called reads (sync) or has written (stored) `len` bytes at `off` of `c`. */
GM_API void gm_safe_ffi_sync(gm_cap *c, size_t off, size_t len) {
    size_t first = off / sizeof(uintptr_t), n = (off + len - 1) / sizeof(uintptr_t) - first + 1;
    for (gm_safe_ffi_frame *f = gm_safe_ffi_top; f != NULL; f = f->prev) {
        for (size_t i = 0; i < f->nobjs; i++) {
            if (f->objs[i].cap == c) gm_safe_ffi_sync_obj(f, &f->objs[i], first, n);
        }
    }
}

GM_API void gm_safe_ffi_stored(gm_cap *c, size_t off, size_t len) {
    size_t first = off / sizeof(uintptr_t), n = (off + len - 1) / sizeof(uintptr_t) - first + 1;
    for (gm_safe_ffi_frame *f = gm_safe_ffi_top; f != NULL; f = f->prev) {
        for (size_t i = 0; i < f->nobjs; i++) {
            if (f->objs[i].cap == c) gm_safe_ffi_record(&f->objs[i], first, n);
        }
    }
}

/* How much of an array of a type that holds pointers C is taken to put pointers in, or to
 * follow them in, if the program has not put any there. */
#define GM_SAFE_FFI_SOME 4096

/* Starts a foreign call with the pointers `args`, whose memory it may change as `effect`
 * says (GM_FFI_*). The pointers it may move are recorded, so that their capabilities can
 * follow them (gm_safe_ffi_sync): when the call ends, or before Gamma code that C calls
 * meanwhile reads them. */
GM_API void gm_safe_ffi_begin(gm_safe_ffi_frame *f, const gm_sptr *args, const size_t *effect, size_t nargs) {
    f->args = args;
    f->nargs = nargs;
    f->objs = f->objs_inline;
    f->nobjs = 0;
    f->words_used = 0;
    for (size_t i = 0; i < nargs; i++) {
        size_t e = effect[i], range = e | 3;
        gm_cap *c = e != GM_FFI_NONE ? gm_safe_live(args[i].cap) : NULL;
        if (c == NULL || (c->gen_flags & (GM_CAP_FUNC | GM_CAP_FOREIGN)) != 0) continue;
        size_t from = args[i].ptr - c->lo;
        if (from >= c->orig_size) continue;
        size_t left = c->orig_size - from;
        bool pointers = (e & GM_FFI_PTRS) != 0;
        uint64_t *aux = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
        size_t some = range / 4 < left ? range / 4 : left;
        if (some > GM_SAFE_FFI_SOME) some = GM_SAFE_FFI_SOME;
        if (pointers && aux != NULL) {
            /* C can follow them, and hand them back. */
            for (size_t w = gm_safe_aux_words(from); w < (from + some) / sizeof(uintptr_t); w++) gm_safe_expose(GM_SAFE_LOAD(&aux[w], __ATOMIC_RELAXED));
        }
        if ((e & GM_FFI_CONST) != 0 || (c->gen_flags & GM_CAP_READONLY) != 0) continue;
        /* Memory that has held no pointer, and is not of a type that does. */
        if (aux == NULL && !pointers) continue;
        size_t len = range != SIZE_MAX ? (range / 4 < left ? range / 4 : left) : aux != NULL ? left : some;
        size_t first = gm_safe_aux_words(from), end = (from + len) / sizeof(uintptr_t);
        if (end <= first) continue;
        if (f->objs == f->objs_inline && f->nobjs == GM_SAFE_FFI_INLINE_OBJS) {
            f->objs = (gm_safe_ffi_obj *)gm_safe_ffi_words(f, nargs * (sizeof(gm_safe_ffi_obj) / sizeof(uint64_t) + 1));
            memcpy(f->objs, f->objs_inline, sizeof f->objs_inline);
        }
        gm_safe_ffi_obj *o = &f->objs[f->nobjs];
        *o = (gm_safe_ffi_obj){.cap = c, .first = first, .count = end - first};
        o->nested = GM_SAFE_IN_C(c);
        if (o->nested) gm_safe_ffi_sync(c, first * sizeof(uintptr_t), o->count * sizeof(uintptr_t));
        else GM_SAFE_OR(&c->gen_flags, (uint64_t)GM_CAP_IN_C, __ATOMIC_ACQ_REL);
        o->caps = (uint64_t *)gm_safe_ffi_words(f, o->count);
        o->raw = (uintptr_t *)gm_safe_ffi_words(f, (o->count * sizeof(uintptr_t) + sizeof(uint64_t) - 1) / sizeof(uint64_t));
        gm_safe_ffi_record(o, first, o->count);
        size_t held = 0;
        for (size_t k = 0; k < o->count; k++) held += o->caps[k] != 0;
        if (held != 0) {
            o->sorted_caps = (uint64_t *)gm_safe_ffi_words(f, held);
            o->sorted_raw = (uintptr_t *)gm_safe_ffi_words(f, (held * sizeof(uintptr_t) + sizeof(uint64_t) - 1) / sizeof(uint64_t));
            for (size_t k = 0; k < o->count; k++) {
                if (o->caps[k] == 0) continue;
                o->sorted_raw[o->nsorted] = o->raw[k];
                o->sorted_caps[o->nsorted++] = o->caps[k];
            }
            bool in_order = true;
            for (size_t k = 1; k < held; k++) in_order = in_order && o->sorted_raw[k - 1] <= o->sorted_raw[k];
            if (!in_order) gm_safe_ffi_sort(o->sorted_raw, o->sorted_caps, held);
        }
        f->nobjs++;
    }
    f->prev = gm_safe_ffi_top;
    gm_safe_ffi_top = f;
    gm_safe_sys_begin(args, nargs);
}

GM_API void gm_safe_ffi_end(gm_safe_ffi_frame *f) {
#ifdef GM_SAFE_THREADS
    if (gm_safe_me.registered) gm_safe_online(&gm_safe_me);
#endif
    for (size_t i = 0; i < f->nobjs; i++) {
        gm_safe_ffi_obj *o = &f->objs[i];
        /* (A callback may have freed it.) */
        if ((GM_SAFE_LOAD(&o->cap->gen_flags, __ATOMIC_ACQUIRE) & GM_CAP_FREED) == 0) gm_safe_ffi_sync_obj(f, o, o->first, o->count);
    }
    gm_safe_ffi_top = f->prev;
    for (size_t i = 0; i < f->nobjs; i++) {
        gm_safe_ffi_obj *o = &f->objs[i];
        bool freed = (GM_SAFE_LOAD(&o->cap->gen_flags, __ATOMIC_ACQUIRE) & GM_CAP_FREED) != 0;
        if (o->nested) {
            if (!freed) gm_safe_ffi_stored(o->cap, o->first * sizeof(uintptr_t), o->count * sizeof(uintptr_t));
        } else {
            GM_SAFE_AND(&o->cap->gen_flags, ~(uint64_t)GM_CAP_IN_C, __ATOMIC_ACQ_REL);
        }
        gm_safe_ffi_words_free(f, o->caps);
        gm_safe_ffi_words_free(f, o->raw);
        gm_safe_ffi_words_free(f, o->sorted_caps);
        gm_safe_ffi_words_free(f, o->sorted_raw);
    }
    if (f->objs != f->objs_inline) gm_safe_ffi_words_free(f, f->objs);
#ifdef GM_SAFE_THREADS
    for (size_t i = 0; i < f->nargs; i++) gm_safe_unpin(f->args[i].cap);
#endif
}

GM_API void gm_safe_refresh_out_ptr(gm_sptr out_p, const gm_sptr *args, size_t nargs) {
    uint64_t h = out_p.cap;
    if (h == 0) return;
    gm_cap *c = gm_safe_slot((uint32_t)(h & GM_CAP_IDX_MASK));
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    if (((gf ^ h) & GM_CAP_GEN_MASK) != 0 || (gf & (GM_CAP_FREED | GM_CAP_FUNC | GM_CAP_READONLY)) != 0) return;
    uintptr_t off = out_p.ptr - c->lo;
    if (off > c->w_size || sizeof(uintptr_t) > c->w_size - off || (off & (sizeof(uintptr_t) - 1)) != 0) return;
    uintptr_t raw = 0;
    memcpy(&raw, (const void *)out_p.ptr, sizeof raw);
    if (raw == 0) {
        uint64_t *aux = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
        if (aux != NULL) GM_SAFE_STORE(&aux[off / sizeof(uintptr_t)], 0ULL, __ATOMIC_RELAXED);
        return;
    }
    gm_sptr sp = gm_safe_from_c((void *)raw, args, nargs);
    if (gm_safe_is_c(c)) return;
    if (sp.cap != 0) {
        uint64_t *aux = gm_safe_ensure_aux(c);
        GM_SAFE_STORE(&aux[off / sizeof(uintptr_t)], sp.cap, __ATOMIC_RELAXED);
    }
}

/* Validates a slice of strings (e.g., argv/env passed to gm_proc_launch) and checks every
 * element's capability before the OS sees the pointers. */
GM_API void gm_safe_check_str_slice(gm_sptr s, size_t count, const char *file, uint32_t line, uint32_t col) {
    if (count == 0) return;
    size_t stride = 2 * sizeof(uintptr_t);
    gm_cap *c = gm_safe_check_r(s, gm_safe_bytes(count, stride), file, line, col);
    uint64_t *aux = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
    size_t off = (size_t)(s.ptr - c->lo);
    bool aligned = (off & (sizeof(uintptr_t) - 1)) == 0;
    for (size_t i = 0; i < count; i++) {
        const uint8_t *elem = (const uint8_t *)s.ptr + i * stride;
        uintptr_t sp = GM_LD(uintptr_t, elem);
        uintptr_t sl = GM_LD(uintptr_t, elem + sizeof(uintptr_t));
        if (sl == 0) continue;
        uint64_t sc = (aux != NULL && aligned)
                    ? GM_SAFE_LOAD(&aux[(off + i * stride) / sizeof(uintptr_t)], __ATOMIC_RELAXED) : 0;
        gm_safe_check_r((gm_sptr){sp, sc}, sl, file, line, col);
    }
}

/* ---- safe heap (replaces plain gm_heap_* in Safe mode) -------------------------------- */

#ifndef GM_FREESTANDING
GM_API gm_sptr gm_safe_heap_alloc(size_t size, size_t align) {
    if (align == 0) align = 1;
    if (size > SIZE_MAX - align - sizeof(void *) || (uint64_t)size >= ((uint64_t)1 << 47)) {
        return (gm_sptr){0, 0};
    }
    if (align <= _Alignof(max_align_t)) {
        /* malloc's own alignment will do. */
        bool room = size >= sizeof(uintptr_t) && size <= GM_SAFE_ROOM_MAX && align >= sizeof(uintptr_t);
        size_t at = gm_safe_room_offset(size), words = room ? gm_safe_aux_words(size) : 0;
        uint8_t *block = (uint8_t *)GM_LIBC(malloc)(room ? at + words * sizeof(uint64_t) : size > 0 ? size : 1);
        if (block == NULL) return (gm_sptr){0, 0};
        if (room) memset(block + at, 0, words * sizeof(uint64_t));
        return (gm_sptr){(uintptr_t)block, gm_safe_cap_new((uintptr_t)block, size, GM_CAP_HEAP | (room ? GM_CAP_ROOM : 0), (uint64_t)(uintptr_t)block)};
    }
    uint8_t *raw = (uint8_t *)GM_LIBC(malloc)((size > 0 ? size : 1) + align + sizeof(void *));
    if (raw == NULL) return (gm_sptr){0, 0};
    uintptr_t a = ((uintptr_t)raw + sizeof(void *) + (align - 1)) & ~(uintptr_t)(align - 1);
    uint64_t h = gm_safe_cap_new(a, size, GM_CAP_HEAP, (uint64_t)(uintptr_t)raw);
    return (gm_sptr){a, h};
}

/* ---- pieces of a block ----
 * An allocator that cuts one block into many objects gives each a capability of its own, with
 * its own bounds and lifetime. The pieces of a block are in a list, and end with it at the
 * latest. A piece's memory may be handed out again as soon as the piece ends, without waiting
 * for other threads: it stays part of the block, so an access that is late by a race cannot
 * leave the memory of the allocator. */
#define GM_SAFE_NO_PARTS 0xffffffffu    /* the block has ended: it gets no more pieces */
#define GM_SAFE_PART_NEXT(c) ((uint32_t)(c)->extra)

static void gm_safe_end_parts(gm_cap *whole, uint32_t then);

/* Ends the piece `idx` (and its pieces); false if it had ended. */
static bool gm_safe_end_part(gm_cap *c, uint32_t idx) {
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    while ((gf & GM_CAP_FREED) == 0 && !GM_SAFE_CAS(&c->gen_flags, &gf, (gf & ~(uint64_t)GM_CAP_LIVE) | (uint64_t)GM_CAP_FREED)) {}
    if ((gf & GM_CAP_FREED) != 0) return false;
    GM_SAFE_STORE(&c->r_size, 0, __ATOMIC_RELEASE);
    GM_SAFE_STORE(&c->w_size, 0, __ATOMIC_RELEASE);
    if ((gf & GM_CAP_EXPOSED) != 0) gm_safe_unexpose((gf & GM_CAP_GEN_MASK) | idx, c->lo);
    gm_safe_end_parts(c, GM_SAFE_NO_PARTS);
    return true;
}

/* Ends the pieces of `whole`, whose list is `then` from here on. */
static void gm_safe_end_parts(gm_cap *whole, uint32_t then) {
    uint32_t i = __atomic_exchange_n(&whole->parts, then, __ATOMIC_ACQ_REL);
    while (i != 0 && i != GM_SAFE_NO_PARTS) {
        gm_cap *c = gm_safe_slot(i);
        uint32_t next = GM_SAFE_PART_NEXT(c);
        (void)gm_safe_end_part(c, i);
        gm_safe_retire(i, NULL, NULL, 0);
        i = next;
    }
}

/* The `size` bytes at `p`, inside a heap block, as an object of their own. (In a block of
 * another kind, such as a buffer that is a local, they stay part of the block.) */
GM_API gm_sptr gm_safe_heap_part(gm_sptr p, size_t size, const char *file, uint32_t line, uint32_t col) {
    uint32_t in = (uint32_t)(p.cap & GM_CAP_IDX_MASK);
    gm_cap *whole = gm_safe_slot(in);
    uint64_t gf = GM_SAFE_LOAD(&whole->gen_flags, __ATOMIC_ACQUIRE);
    if (((gf ^ p.cap) & GM_CAP_GEN_MASK) != 0 || (gf & (GM_CAP_HEAP | GM_CAP_PART)) == 0) return p;
    size_t off = (size_t)(p.ptr - whole->lo), all = whole->w_size;
    if (off > all || size > all - off || off % sizeof(uintptr_t) != 0) return p;
    uint64_t h = gm_safe_cap_new(p.ptr, size, GM_CAP_PART, 0);
    uint32_t idx = (uint32_t)(h & GM_CAP_IDX_MASK), first = GM_SAFE_LOAD(&whole->parts, __ATOMIC_RELAXED);
    gm_cap *c = gm_safe_slot(idx);
    uint64_t *aux = GM_SAFE_LOAD(&whole->aux, __ATOMIC_ACQUIRE);
    if (aux != NULL) c->aux = aux + off / sizeof(uintptr_t);
    do {
        if (first == GM_SAFE_NO_PARTS) gm_trap("safe memory error: allocation from a freed block", file, line, col);
        c->extra = ((uint64_t)in << 32) | first;
    } while (!__atomic_compare_exchange_n(&whole->parts, &first, idx, 1, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED));
    return (gm_sptr){p.ptr, h};
}

/* Ends the piece at `p`, if it is one. */
GM_API void gm_safe_heap_part_end(gm_sptr p, const char *file, uint32_t line, uint32_t col) {
    uint32_t idx = (uint32_t)(p.cap & GM_CAP_IDX_MASK);
    gm_cap *c = gm_safe_slot(idx);
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    bool ended = ((gf ^ p.cap) & GM_CAP_GEN_MASK) != 0 || (gf & GM_CAP_FREED) != 0;
    if (!ended && (gf & GM_CAP_PART) == 0) return;
    if (ended || !gm_safe_end_part(c, idx)) {
        char msg[160];
        snprintf(msg, sizeof msg, "safe memory error: double free of heap block 0x%llx", (unsigned long long)p.ptr);
        gm_trap(msg, file, line, col);
    }
    /* The newest piece leaves the list at once; the others when the list ends. */
    uint32_t next = GM_SAFE_PART_NEXT(c), at = idx;
    if (__atomic_compare_exchange_n(&gm_safe_slot((uint32_t)(c->extra >> 32))->parts, &at, next, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) {
        gm_safe_retire(idx, NULL, NULL, 0);
    }
}

/* Ends all pieces of the block at `whole`. */
GM_API void gm_safe_heap_parts_end(gm_sptr whole, const char *file, uint32_t line, uint32_t col) {
    gm_cap *c = gm_safe_check_w(whole, 1, file, line, col);
    if ((c->gen_flags & (GM_CAP_HEAP | GM_CAP_PART)) != 0) gm_safe_end_parts(c, 0);
}

GM_API void gm_safe_heap_free(gm_sptr p, size_t size, size_t align, const char *file, uint32_t line, uint32_t col) {
    (void)size;
    (void)align;
    if (p.ptr == 0 && p.cap == 0) return;
    if (p.cap == 0) {
        gm_trap("safe memory error: invalid free of pointer without capability", file, line, col);
    }
    uint32_t idx = (uint32_t)(p.cap & GM_CAP_IDX_MASK);
    gm_cap *c = gm_safe_slot(idx);
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    if (((gf ^ p.cap) & GM_CAP_GEN_MASK) != 0 || (gf & GM_CAP_FREED) != 0) {
        char msg[160];
        snprintf(msg, sizeof msg, "safe memory error: double free of heap block 0x%llx",
                 (unsigned long long)p.ptr);
        gm_trap(msg, file, line, col);
    }
    if ((gf & GM_CAP_HEAP) == 0) {
        char msg[160];
        snprintf(msg, sizeof msg, "safe memory error: invalid free of non-heap pointer 0x%llx",
                 (unsigned long long)p.ptr);
        gm_trap(msg, file, line, col);
    }
    if (p.ptr != c->lo) {
        char msg[192];
        snprintf(msg, sizeof msg, "safe memory error: invalid free of interior pointer 0x%llx (block starts at 0x%llx)",
                 (unsigned long long)p.ptr, (unsigned long long)c->lo);
        gm_trap(msg, file, line, col);
    }
    /* (Another thread may be freeing it too, or exposing it to C.) */
    while ((gf & GM_CAP_FREED) == 0 && !GM_SAFE_CAS(&c->gen_flags, &gf, (gf & ~(uint64_t)GM_CAP_LIVE) | (uint64_t)GM_CAP_FREED)) {}
    if ((gf & GM_CAP_FREED) != 0) {
        char msg[160];
        snprintf(msg, sizeof msg, "safe memory error: double free of heap block 0x%llx",
                 (unsigned long long)p.ptr);
        gm_trap(msg, file, line, col);
    }
    GM_SAFE_STORE(&c->r_size, 0, __ATOMIC_RELEASE);
    GM_SAFE_STORE(&c->w_size, 0, __ATOMIC_RELEASE);
    if (GM_SAFE_LOAD(&c->parts, __ATOMIC_RELAXED) != 0) gm_safe_end_parts(c, GM_SAFE_NO_PARTS);
    else GM_SAFE_STORE(&c->parts, GM_SAFE_NO_PARTS, __ATOMIC_RELAXED);
    void *raw = (void *)(uintptr_t)c->extra;
    c->extra = 0;
    uint64_t *aux = __atomic_exchange_n(&c->aux, NULL, __ATOMIC_ACQ_REL);
    if ((gf & GM_CAP_ROOM) != 0) aux = NULL;
    if ((gf & GM_CAP_EXPOSED) != 0) gm_safe_unexpose(p.cap, c->lo);
    gm_safe_retire(idx, raw, aux, c->orig_size + (aux != NULL ? gm_safe_aux_words(c->orig_size) * sizeof(uint64_t) : 0));
}

GM_API gm_sptr gm_safe_heap_remap(gm_sptr p, size_t old_sz, size_t new_sz, size_t align) {
    /* Never remap in place in Safe mode: growing allocates a fresh capability and frees
     * the old one, so stale pointers into the old buffer trap. */
    (void)p; (void)old_sz; (void)new_sz; (void)align;
    return (gm_sptr){0, 0};
}
#else
GM_API gm_sptr gm_safe_heap_alloc(size_t size, size_t align) {
    (void)size; (void)align;
    return (gm_sptr){0, 0};
}
GM_API void gm_safe_heap_free(gm_sptr p, size_t size, size_t align, const char *file, uint32_t line, uint32_t col) {
    (void)p; (void)size; (void)align; (void)file; (void)line; (void)col;
}
GM_API gm_sptr gm_safe_heap_remap(gm_sptr p, size_t old_sz, size_t new_sz, size_t align) {
    (void)p; (void)old_sz; (void)new_sz; (void)align;
    return (gm_sptr){0, 0};
}
GM_API gm_sptr gm_safe_heap_part(gm_sptr p, size_t size, const char *file, uint32_t line, uint32_t col) {
    (void)size; (void)file; (void)line; (void)col;
    return p;
}
GM_API void gm_safe_heap_part_end(gm_sptr p, const char *file, uint32_t line, uint32_t col) { (void)p; (void)file; (void)line; (void)col; }
GM_API void gm_safe_heap_parts_end(gm_sptr whole, const char *file, uint32_t line, uint32_t col) { (void)whole; (void)file; (void)line; (void)col; }
#endif /* GM_FREESTANDING */

#endif /* GM_SAFE */
