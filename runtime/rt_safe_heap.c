/* ---- the memory that C allocates (Safe builds, §18.7) -----------------------------------
 *
 * The program sees the blocks that C allocates and frees. It passes the requests on to the C
 * library's heap (rt_c_heap.c) and remembers where the blocks are, so that a pointer into one
 * that comes to Gamma code (gm_safe_from_c) gets a capability of its own, which has the block's
 * bounds and ends when C frees it. Memory of C that is no such block (its variables, what it
 * maps itself), and every one on other systems, has the capability of all of C's memory.
 *
 * How the requests come here (at the end of this file) depends on the system. With an ELF libc
 * the program's definition of `malloc` and its relatives comes before libc's, for shared
 * libraries too. On macOS a zone of the program becomes the default one, from which every
 * library allocates. On Windows the program's definition counts for the C code linked into it;
 * a DLL uses its own C library directly, and may free a block unseen.
 *
 * Where the blocks are is in a map with two bits for each 16 bytes of the address space: a
 * block that is in use starts there, one that Gamma code has seen does, or the last one has
 * ended. (Blocks are apart far enough for an end of their own: gm_ch_request asks the heap for
 * as much.) So a look at the map tells whether an address is in a block
 * without a look at the block, which another thread may be freeing. The size asked for is in
 * the block's last word, which C may write over (it may use what malloc_usable_size reports),
 * so it is kept mixed with the address: then the usable size counts. The runtime's own
 * memory, and Gamma's heap, come from the C library's heap directly and are not in the map. */

#ifdef GM_SAFE
#ifdef GM_SAFE_C_HEAP

#ifndef _WIN32
#include <sys/mman.h>
#endif

/* The map: a table for each 4 GiB of addresses in which a block has been, in 64-bit words for
 * 512 bytes each. `some` has a bit for each word that has ever had a mark in it, and `any`
 * one for each word of `some`, which find the start of a large block. */
#define GM_CH_REGION_BITS 32
#define GM_CH_REGIONS ((size_t)1 << (47 - GM_CH_REGION_BITS))
#define GM_CH_WORDS ((size_t)1 << (GM_CH_REGION_BITS - 9))
typedef struct {
    uint64_t blocks[GM_CH_WORDS];
    uint64_t some[GM_CH_WORDS / 64];
    uint64_t any[GM_CH_WORDS / 64 / 64];
} gm_ch_region;
static gm_ch_region *gm_ch_regions[GM_CH_REGIONS];

#define GM_CH_START 1ULL
#define GM_CH_END 2ULL
#define GM_CH_SEEN 3ULL                 /* a start */
#define GM_CH_SHIFT(a) ((int)((a) >> 4 & 31) * 2)

static gm_ch_region *gm_ch_region_at(uintptr_t a) {
    size_t i = a >> GM_CH_REGION_BITS;
    return i < GM_CH_REGIONS ? __atomic_load_n(&gm_ch_regions[i], __ATOMIC_ACQUIRE) : NULL;
}

static __attribute__((noinline, cold)) gm_ch_region *gm_ch_region_new(uintptr_t a) {
    size_t i = a >> GM_CH_REGION_BITS;
    if (i >= GM_CH_REGIONS) return NULL;
    int saved = errno;
#ifdef _WIN32
    void *m = VirtualAlloc(NULL, sizeof(gm_ch_region), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
    void *m = mmap(NULL, sizeof(gm_ch_region), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (m == MAP_FAILED) m = NULL;
#endif
    errno = saved;
    if (m == NULL) return NULL;
    gm_ch_region *none = NULL;
    if (__atomic_compare_exchange_n(&gm_ch_regions[i], &none, (gm_ch_region *)m, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return (gm_ch_region *)m;
#ifdef _WIN32
    VirtualFree(m, 0, MEM_RELEASE);
#else
    munmap(m, sizeof(gm_ch_region));
#endif
    return none;
}

static inline uint64_t *gm_ch_word(gm_ch_region *r, uintptr_t a) { return &r->blocks[(a & (((uintptr_t)1 << GM_CH_REGION_BITS) - 1)) >> 9]; }
static inline size_t *gm_ch_size_at(uintptr_t a) { return (size_t *)(a + GM_LIBC(usable)((void *)a) - sizeof(size_t)); }
static inline size_t gm_ch_mix(uintptr_t a, size_t n) { return n ^ (size_t)(a * 0x9e3779b97f4a7c15ULL); }

/* The size C asked for of the block at `a`. */
static size_t gm_ch_size(uintptr_t a) {
    size_t all = GM_LIBC(usable)((void *)a), n = gm_ch_mix(a, *gm_ch_size_at(a));
    return n <= all - sizeof(size_t) && all - n <= all / 4 + 65536 ? n : all;
}

static inline uint64_t gm_ch_mark(uintptr_t a) {
    gm_ch_region *r = gm_ch_region_at(a);
    return r != NULL ? __atomic_load_n(gm_ch_word(r, a), __ATOMIC_ACQUIRE) >> GM_CH_SHIFT(a) & 3 : 0;
}

/* Sets the bits `marks` of the word of `a`. */
static inline bool gm_ch_set(uintptr_t a, uint64_t marks) {
    gm_ch_region *r = gm_ch_region_at(a);
    if (__builtin_expect(r == NULL, 0) && (r = gm_ch_region_new(a)) == NULL) return false;
    uint64_t *w = gm_ch_word(r, a);
    if (__atomic_fetch_or(w, marks, __ATOMIC_ACQ_REL) == 0) {
        size_t i = (size_t)(w - r->blocks);
        uint64_t bit = 1ULL << (i % 64);
        if ((__atomic_load_n(&r->some[i / 64], __ATOMIC_RELAXED) & bit) == 0) {
            __atomic_fetch_or(&r->some[i / 64], bit, __ATOMIC_RELAXED);
            __atomic_fetch_or(&r->any[i / 64 / 64], 1ULL << (i / 64 % 64), __ATOMIC_RELEASE);
        }
    }
    return true;
}

static inline uint64_t gm_ch_clear(uintptr_t a) {
    gm_ch_region *r = gm_ch_region_at(a);
    int s = GM_CH_SHIFT(a);
    return r != NULL ? __atomic_fetch_and(gm_ch_word(r, a), ~(3ULL << s), __ATOMIC_ACQ_REL) >> s & 3 : 0;
}

/* Where the end of a block of `n` bytes at `a` is marked. */
static inline uintptr_t gm_ch_end(uintptr_t a, size_t n) { return a + (n == 0 ? 16 : (n + 15) & ~(size_t)15); }

#ifdef _WIN32
/* Forgets the block that started at `a`, whose memory may be gone. The mark of its end may be
 * gone too, to a new block there. If it is not, it does no harm: an end without a start before
 * it only says that what follows is in no block, and a new block there clears it. */
static void gm_ch_forget(uintptr_t a) { (void)gm_ch_clear(a); }

__attribute__((returns_twice)) void NTAPI RtlCaptureContext(PCONTEXT);

/* Whether a block of the C library's heap starts at `a` now, and the size C asked for: a DLL
 * may have freed the one that did. What was the heap's header of it can still be there, inside
 * another block or a free one, and be good enough for HeapValidate, but not for HeapSize, which
 * then reads anywhere. */
static __attribute__((noinline)) bool gm_ch_look(uintptr_t a, size_t *size) {
    HANDLE heap = gm_cl()->heap != NULL ? (HANDLE)gm_cl()->heap() : GetProcessHeap();
    gm_heap_probe = GM_HEAP_ASKS_VALID;
    bool ok = HeapValidate(heap, 0, (const void *)a) != 0;
    gm_heap_probe = GM_HEAP_ASKS_NOTHING;
    if (!ok) return false;
    CONTEXT back;
    gm_heap_back = &back;
    RtlCaptureContext(&back);
    /* (Here for the second time after a fault.) */
    if (gm_heap_probe == GM_HEAP_FAILED) {
        gm_heap_probe = GM_HEAP_ASKS_NOTHING;
        return false;
    }
    gm_heap_probe = GM_HEAP_ASKS_SIZE;
    size_t n = GM_LIBC(usable)((void *)a);
    ok = n != (size_t)-1;
    if (ok) *size = n < 2 * sizeof(size_t) ? n : gm_ch_size(a);
    gm_heap_probe = GM_HEAP_ASKS_NOTHING;
    return ok;
}

/* Whether a DLL seems to have a block at `a`, which is in the one at `lo` as far as the map
 * tells. It is not certain, for a block may have what was a header in it. */
static bool gm_ch_hidden(uintptr_t a, uintptr_t lo) {
    size_t size;
    return a != lo && a % 16 == 0 && gm_ch_look(a, &size);
}

static uintptr_t gm_ch_find(uintptr_t a);

/* Forgets the blocks that started or ended from `a` to `end`, where a new one is, and one that
 * started before `a` and did not end there. (The new one's end is in the memory it has, so a
 * start there is an old block's too.) */
static void gm_ch_wipe(uintptr_t a, uintptr_t end) {
    uintptr_t before = gm_ch_find(a - 1);
    if (before != 0) gm_ch_forget(before);
    for (uintptr_t at = a; at <= end;) {
        gm_ch_region *r = gm_ch_region_at(at);
        if (r == NULL) return;
        if (__atomic_load_n(gm_ch_word(r, at), __ATOMIC_ACQUIRE) >> GM_CH_SHIFT(at) == 0) {
            at = (at | 511) + 1;
            continue;
        }
        (void)gm_ch_clear(at);
        at += 16;
    }
}
#endif

/* What the heap is asked for when C asks for `n` bytes: room for the word with the size, and
 * for the end to be before the next block's start. (glibc keeps a word before each block.) */
static inline size_t gm_ch_request(size_t n) {
#ifdef __GLIBC__
    return n + sizeof(size_t);
#else
    return gm_ch_end(0, n) + 16;
#endif
}

/* The block of `n` bytes at `p`, which has gm_ch_request(n), is C's. */
static inline void *gm_ch_add(void *p, size_t n) {
    uintptr_t a = (uintptr_t)p, end = gm_ch_end(a, n);
    if (p == NULL) return NULL;
#ifdef _WIN32
    gm_ch_wipe(a, end);
#endif
    *gm_ch_size_at(a) = gm_ch_mix(a, n);
    if (a >> 9 == end >> 9) (void)gm_ch_set(a, GM_CH_START << GM_CH_SHIFT(a) | GM_CH_END << GM_CH_SHIFT(end));
    else if (gm_ch_set(end, GM_CH_END << GM_CH_SHIFT(end)) && !gm_ch_set(a, GM_CH_START << GM_CH_SHIFT(a))) (void)gm_ch_clear(end);
    return p;
}

/* The block at `a` is C's no more; whether it was, and whether Gamma code has seen it. */
static inline uint64_t gm_ch_remove(uintptr_t a) {
    if ((gm_ch_mark(a) & GM_CH_START) == 0) return 0;
    uintptr_t end = gm_ch_end(a, gm_ch_size(a)), last = a + GM_LIBC(usable)((void *)a);
    /* The size may be lost. On Windows there may be no end either: a DLL has freed the block
     * that started here and allocated this one. An end past this block is another one's. */
    if (gm_ch_mark(end) != GM_CH_END) for (end = a + 16; end <= last && gm_ch_mark(end) != GM_CH_END; end += 16) {}
    uint64_t was = gm_ch_clear(a);
    if (end <= last) (void)gm_ch_clear(end);
    return was;
}

/* The start of the block that `a` is in, up to 15 bytes past its end; 0 if there is none. */
static uintptr_t gm_ch_find(uintptr_t a) {
    uint64_t mask = ~0ULL >> (62 - GM_CH_SHIFT(a));
    for (uintptr_t at = a;;) {
        gm_ch_region *r = gm_ch_region_at(at);
        if (r == NULL) return 0;
        uintptr_t base = at >> GM_CH_REGION_BITS << GM_CH_REGION_BITS;
        size_t i = (size_t)(gm_ch_word(r, at) - r->blocks);
        for (;;) {
            uint64_t w = __atomic_load_n(&r->blocks[i], __ATOMIC_ACQUIRE) & mask;
            if (w != 0) {
                int g = (63 - __builtin_clzll(w)) / 2;
                return (w >> g * 2 & GM_CH_START) != 0 ? base + (i << 9) + ((uintptr_t)g << 4) : 0;
            }
            mask = ~0ULL;
            /* The last word before this one that has ever had a mark. */
            size_t j = i / 64;
            uint64_t s = __atomic_load_n(&r->some[j], __ATOMIC_ACQUIRE) & ((1ULL << (i % 64)) - 1);
            if (s == 0) {
                size_t k = j / 64;
                uint64_t t = __atomic_load_n(&r->any[k], __ATOMIC_ACQUIRE) & ((1ULL << (j % 64)) - 1);
                while (t == 0 && k > 0) t = __atomic_load_n(&r->any[--k], __ATOMIC_ACQUIRE);
                if (t == 0) break;
                j = k * 64 + (size_t)(63 - __builtin_clzll(t));
                s = __atomic_load_n(&r->some[j], __ATOMIC_ACQUIRE);
                if (s == 0) return 0;
            }
            i = j * 64 + (size_t)(63 - __builtin_clzll(s));
        }
        /* The block may start in the region before. */
        if (base == 0) return 0;
        at = base - 1;
    }
}

/* The capability of the block of C that `a` is in, or just past the end of; 0 if it is in
 * none that is known. */
static uint64_t gm_safe_c_block(uintptr_t a) {
    uintptr_t lo = gm_ch_find(a % 16 == 0 && gm_ch_mark(a) == GM_CH_END ? a - 1 : a);
    if (lo == 0) return 0;
    size_t size;
#ifdef _WIN32
    if (!gm_ch_look(lo, &size)) {
        gm_ch_forget(lo);
        return 0;
    }
    if (gm_ch_hidden(a, lo)) return 0;
#else
    size = gm_ch_size(lo);
#endif
    if (a - lo > size) return 0;
    uint64_t h = gm_safe_cap_new(lo, size, GM_CAP_FOREIGN | GM_CAP_EXPOSED, lo);
    uint64_t *w = gm_ch_word(gm_ch_region_at(lo), lo), old = __atomic_load_n(w, __ATOMIC_ACQUIRE);
    int s = GM_CH_SHIFT(lo);
    /* C frees a block that is seen under the lock (gm_ch_free_seen). */
    gm_rt_acquire();
    while ((old >> s & 3) == GM_CH_START && !__atomic_compare_exchange_n(w, &old, old | GM_CH_SEEN << s, 1, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {}
    bool mine = (old >> s & 3) == GM_CH_START && gm_safe_expose_locked(lo, size, h);
    gm_rt_release();
    if (mine) return h;
    /* Another thread was first, or the block is gone. */
    gm_cap *c = gm_safe_slot((uint32_t)(h & GM_CAP_IDX_MASK));
    c->r_size = c->w_size = 0;
    GM_SAFE_STORE(&c->gen_flags, (h & GM_CAP_GEN_MASK) | GM_CAP_FREED, __ATOMIC_RELEASE);
    gm_safe_free_idx((uint32_t)(h & GM_CAP_IDX_MASK));
    return (old >> s & 3) == GM_CH_SEEN ? gm_safe_exposed_at(a) : 0;
}

/* C frees the block at `p`, which Gamma code has seen: pointers to it are dead, and the heap
 * gets the memory once no thread can be using it (or never, if it `has` it already). */
static __attribute__((noinline)) void gm_ch_free_seen(void *p, bool has) {
    uintptr_t lo = (uintptr_t)p;
    gm_rt_acquire();
    uint32_t i = *gm_safe_xfind(lo);
    uint64_t h = i != 0 ? gm_safe_xs[i].h : 0;
    gm_rt_release();
    gm_cap *c = gm_safe_live(h);
    if (c == NULL || (GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_RELAXED) & GM_CAP_FOREIGN) == 0) {
        if (!has) GM_LIBC(free)(p);
        return;
    }
    uint64_t gf = GM_SAFE_OR(&c->gen_flags, (uint64_t)GM_CAP_FREED, __ATOMIC_SEQ_CST);
    if ((gf & GM_CAP_FREED) != 0) return;
    size_t size = c->orig_size;
    GM_SAFE_STORE(&c->r_size, 0, __ATOMIC_RELEASE);
    GM_SAFE_STORE(&c->w_size, 0, __ATOMIC_RELEASE);
    gm_safe_unexpose(h, lo);
    int saved = errno;
    gm_safe_retire((uint32_t)(h & GM_CAP_IDX_MASK), has ? NULL : p, NULL, size);
    errno = saved;
}

static bool gm_safe_c_current(gm_cap *c, uintptr_t a) {
#ifdef _WIN32
    if ((c->gen_flags & GM_CAP_FOREIGN) == 0 || c == gm_safe_slot(GM_SAFE_FOREIGN_IDX)) return true;
    uintptr_t lo = c->lo;
    size_t size;
    if (gm_ch_mark(lo) == GM_CH_SEEN && gm_ch_look(lo, &size) && size == c->orig_size) return !gm_ch_hidden(a, lo);
    /* A block that no one has seen yet is a new one in the place of the old, whose marks went
     * when it came (gm_ch_wipe). */
    if (gm_ch_mark(lo) == GM_CH_SEEN) gm_ch_forget(lo);
    gm_ch_free_seen((void *)lo, true);
    return false;
#else
    (void)c; (void)a;
    return true;
#endif
}

/* The block at `p`, which Gamma code has seen, stays in place with `n` bytes. */
static bool gm_ch_resize_seen(void *p, size_t n) {
    uintptr_t lo = (uintptr_t)p;
    size_t all = GM_LIBC(usable)(p);
    if (gm_ch_request(n) > all || n < all / 2) return false;
    gm_rt_acquire();
    uint32_t i = *gm_safe_xfind(lo);
    gm_cap *c = i != 0 ? gm_safe_live(gm_safe_xs[i].h) : NULL;
    if (c != NULL && c->lo == lo && (c->gen_flags & GM_CAP_FOREIGN) != 0) {
        (void)gm_ch_set(gm_ch_end(lo, n), GM_CH_END << GM_CH_SHIFT(gm_ch_end(lo, n)));
        uintptr_t end = gm_ch_end(lo, gm_ch_size(lo));
        if (end != gm_ch_end(lo, n) && gm_ch_mark(end) == GM_CH_END) (void)gm_ch_clear(end);
        gm_safe_xs[i].size = n;
        c->orig_size = n;
        GM_SAFE_STORE(&c->r_size, n, __ATOMIC_RELEASE);
        GM_SAFE_STORE(&c->w_size, n, __ATOMIC_RELEASE);
        *gm_ch_size_at(lo) = gm_ch_mix(lo, n);
    }
    gm_rt_release();
    return true;
}

#define GM_CH_MAX ((size_t)PTRDIFF_MAX - 64)

static void *gm_ch_malloc(size_t n) {
    if (n > GM_CH_MAX) { errno = ENOMEM; return NULL; }
    return gm_ch_add(GM_LIBC(malloc)(gm_ch_request(n)), n);
}

static void *gm_ch_calloc(size_t k, size_t size) {
    size_t n;
    if (__builtin_mul_overflow(k, size, &n) || n > GM_CH_MAX) { errno = ENOMEM; return NULL; }
    return gm_ch_add(GM_LIBC(calloc)(1, gm_ch_request(n)), n);
}

static __attribute__((used)) void gm_ch_free(void *p) {
    if (p == NULL) return;
    if (__builtin_expect(gm_ch_remove((uintptr_t)p) == GM_CH_SEEN, 0)) gm_ch_free_seen(p, false);
    else GM_LIBC(free)(p);
}

static void *gm_ch_realloc(void *p, size_t n) {
    if (p == NULL) return gm_ch_malloc(n);
    if (n == 0) { gm_ch_free(p); return NULL; }
    if (n > GM_CH_MAX) { errno = ENOMEM; return NULL; }
    uintptr_t a = (uintptr_t)p;
    uint64_t mark = gm_ch_mark(a);
    if ((mark & GM_CH_START) == 0) return GM_LIBC(realloc)(p, n);
    if (mark == GM_CH_SEEN) {
        if (gm_ch_resize_seen(p, n)) return p;
        size_t old = gm_ch_size(a);
        void *q = gm_ch_malloc(n);
        if (q == NULL) return NULL;
        memcpy(q, p, old < n ? old : n);
        gm_ch_free(p);
        return q;
    }
    size_t old = gm_ch_size(a);
    (void)gm_ch_remove(a);
    void *q = GM_LIBC(realloc)(p, gm_ch_request(n));
    if (q == NULL) {
        (void)gm_ch_add(p, old);
        return NULL;
    }
    return gm_ch_add(q, n);
}

#ifndef _WIN32
static void *gm_ch_memalign(size_t align, size_t n) {
    if (n > GM_CH_MAX) { errno = ENOMEM; return NULL; }
    return gm_ch_add(GM_LIBC(memalign)(align, gm_ch_request(n)), n);
}
#endif

#if defined(__APPLE__)
/* A zone in front of the one that was the default. The blocks from before it was there, which
 * are few, belong to the old one, and so does what the runtime allocates. */
static size_t gm_zone_size(malloc_zone_t *z, const void *p) {
    (void)z;
    if ((uintptr_t)p % 16 != 0 || (gm_ch_mark((uintptr_t)p) & GM_CH_START) == 0) return 0;
    return GM_LIBC(usable)((void *)(uintptr_t)p) - sizeof(size_t);
}
static void *gm_zone_malloc(malloc_zone_t *z, size_t n) { (void)z; return gm_ch_malloc(n); }
static void *gm_zone_calloc(malloc_zone_t *z, size_t k, size_t n) { (void)z; return gm_ch_calloc(k, n); }
static void *gm_zone_valloc(malloc_zone_t *z, size_t n) { (void)z; return gm_ch_memalign((size_t)getpagesize(), n); }
static void gm_zone_free(malloc_zone_t *z, void *p) { (void)z; gm_ch_free(p); }
static void gm_zone_free_sized(malloc_zone_t *z, void *p, size_t n) { (void)z; (void)n; gm_ch_free(p); }
static void *gm_zone_realloc(malloc_zone_t *z, void *p, size_t n) { (void)z; return gm_ch_realloc(p, n); }
static void *gm_zone_memalign(malloc_zone_t *z, size_t al, size_t n) { (void)z; return gm_ch_memalign(al, n); }
static void gm_zone_destroy(malloc_zone_t *z) { (void)z; }
static size_t gm_zone_relief(malloc_zone_t *z, size_t goal) { (void)z; (void)goal; return 0; }
static unsigned gm_zone_batch_malloc(malloc_zone_t *z, size_t n, void **out, unsigned k) {
    unsigned i = 0;
    while (i < k && (out[i] = gm_zone_malloc(z, n)) != NULL) i++;
    return i;
}
static void gm_zone_batch_free(malloc_zone_t *z, void **ps, unsigned k) {
    for (unsigned i = 0; i < k; i++) {
        gm_zone_free(z, ps[i]);
        ps[i] = NULL;
    }
}
static size_t gm_zone_good_size(malloc_zone_t *z, size_t n) { (void)z; return n; }
static kern_return_t gm_zone_enumerate(task_t t, void *c, unsigned m, vm_address_t z, memory_reader_t r, vm_range_recorder_t f) {
    (void)t; (void)c; (void)m; (void)z; (void)r; (void)f;
    return KERN_SUCCESS;
}
static boolean_t gm_zone_check(malloc_zone_t *z) { (void)z; return 1; }
static void gm_zone_print(malloc_zone_t *z, boolean_t v) { (void)z; (void)v; }
static void gm_zone_log(malloc_zone_t *z, void *p) { (void)z; (void)p; }
/* (Around a fork: the old zone has the only lock.) */
static void gm_zone_lock(malloc_zone_t *z) { (void)z; }
static void gm_zone_statistics(malloc_zone_t *z, malloc_statistics_t *s) { (void)z; memset(s, 0, sizeof *s); }
static boolean_t gm_zone_locked(malloc_zone_t *z) { (void)z; return 0; }

static malloc_introspection_t gm_zone_introspect = {
    .enumerator = gm_zone_enumerate, .good_size = gm_zone_good_size, .check = gm_zone_check, .print = gm_zone_print,
    .log = gm_zone_log, .force_lock = gm_zone_lock, .force_unlock = gm_zone_lock, .statistics = gm_zone_statistics,
    .zone_locked = gm_zone_locked, .reinit_lock = gm_zone_lock,
};
static malloc_zone_t gm_zone = {
    .size = gm_zone_size, .malloc = gm_zone_malloc, .calloc = gm_zone_calloc, .valloc = gm_zone_valloc, .free = gm_zone_free,
    .realloc = gm_zone_realloc, .destroy = gm_zone_destroy, .zone_name = "GammaSafeZone", .batch_malloc = gm_zone_batch_malloc,
    .batch_free = gm_zone_batch_free, .introspect = &gm_zone_introspect, .version = 9, .memalign = gm_zone_memalign,
    .free_definite_size = gm_zone_free_sized, .pressure_relief = gm_zone_relief,
};

static malloc_zone_t *gm_zone_default(void) {
    vm_address_t *zones = NULL;
    unsigned n = 0;
    if (malloc_get_all_zones(mach_task_self(), NULL, &zones, &n) != KERN_SUCCESS || n == 0) return NULL;
    return (malloc_zone_t *)zones[0];
}

/* The first of the registered zones is the default one. Taking a zone away puts the last one
 * in its place, so the new zone gets there by taking the old one away and adding it again. */
static __attribute__((constructor)) void gm_zone_install(void) {
    malloc_zone_t *old = gm_zone_default();
    /* (Another allocator's zone may already be there: then C's blocks are not seen.) */
    if (old == NULL || old->zone_name == NULL || strcmp(old->zone_name, "DefaultMallocZone") != 0) return;
    __atomic_store_n(&gm_cl_first, old, __ATOMIC_RELEASE);
    malloc_zone_t *purgeable = malloc_default_purgeable_zone();
    malloc_zone_register(&gm_zone);
    for (int i = 0; i < 64 && gm_zone_default() != &gm_zone; i++) {
        malloc_zone_t *first = gm_zone_default();
        malloc_zone_unregister(first);
        malloc_zone_register(first);
        if (purgeable != NULL && purgeable != first) {
            malloc_zone_unregister(purgeable);
            malloc_zone_register(purgeable);
        }
    }
}

#else
#ifdef _WIN32
#define GM_CH_API __attribute__((used, noinline)) __cdecl
#else
#define GM_CH_API __attribute__((weak, used, visibility("default"), noinline))
#endif
#ifdef _WIN32
void GM_CH_API free(void *p) { gm_ch_free(p); }
#else
void free(void *p) __attribute__((weak, used, visibility("default"), alias("gm_ch_free")));
#endif
#ifdef _WIN32
void *GM_CH_API malloc(size_t n) { return gm_ch_malloc(n); }
void *GM_CH_API calloc(size_t k, size_t size) { return gm_ch_calloc(k, size); }
void *GM_CH_API realloc(void *p, size_t n) { return gm_ch_realloc(p, n); }
#else
/* The definitions are weak: where the program is linked statically with glibc, or with another
 * allocator, some or all of theirs count instead. A block that `free` would not see the end of
 * must not be in the map, which then stays empty: C's memory is as on other systems. */
static inline bool gm_ch_ours(void) {
    void (*volatile f)(void *) = free;
    return f == gm_ch_free;
}
void *GM_CH_API malloc(size_t n) { return gm_ch_ours() ? gm_ch_malloc(n) : GM_LIBC(malloc)(n); }
void *GM_CH_API calloc(size_t k, size_t size) { return gm_ch_ours() ? gm_ch_calloc(k, size) : GM_LIBC(calloc)(k, size); }
void *GM_CH_API realloc(void *p, size_t n) { return gm_ch_ours() ? gm_ch_realloc(p, n) : GM_LIBC(realloc)(p, n); }
static void *gm_ch_aligned(size_t align, size_t n) { return gm_ch_ours() ? gm_ch_memalign(align, n) : GM_LIBC(memalign)(align, n); }
void *GM_CH_API memalign(size_t align, size_t n) { return gm_ch_aligned(align, n); }
void *GM_CH_API aligned_alloc(size_t align, size_t n) { return gm_ch_aligned(align, n); }
int GM_CH_API posix_memalign(void **out, size_t align, size_t n) {
    if (align % sizeof(void *) != 0 || align == 0 || (align & (align - 1)) != 0) return EINVAL;
    int saved = errno;
    void *p = gm_ch_aligned(align, n);
    errno = saved;
    if (p == NULL) return ENOMEM;
    *out = p;
    return 0;
}
#ifndef __GLIBC__
size_t GM_CH_API malloc_usable_size(void *p) { return p == NULL ? 0 : GM_LIBC(usable)(p); }
#endif
#endif
#endif

#else
static uint64_t gm_safe_c_block(uintptr_t a) { (void)a; return 0; }
static bool gm_safe_c_current(gm_cap *c, uintptr_t a) { (void)c; (void)a; return true; }
#endif
#endif
