/* ---- the memory that C allocates (Safe builds, §18.7) -----------------------------------
 *
 * With glibc, the program takes the place of `malloc` and its relatives for all of C: a
 * program's definition of them comes before libc's, for shared libraries too. They pass the
 * requests on to libc and remember where the blocks are, so that a pointer into one that
 * comes to Gamma code (gm_safe_from_c) gets a capability of its own, which has the block's
 * bounds and ends when C frees it. Memory of C that is no such block (its variables, what it
 * maps itself), and every one on other systems, has the capability of all of C's memory.
 *
 * Where the blocks are is in a map with two bits for each 16 bytes of the address space: a
 * block that is in use starts there, one that Gamma code has seen does, or the last one has
 * ended. (Blocks are apart far enough for an end of their own: libc keeps a word before each,
 * and is asked for one more.) So a look at the map tells whether an address is in a block
 * without a look at the block, which another thread may be freeing. The size asked for is in
 * the block's last word, which C may write over (it may use what malloc_usable_size reports),
 * so it is kept mixed with the address: then the usable size counts. The runtime's own
 * memory, and Gamma's heap, come from libc directly and are not in the map. */

#ifdef GM_SAFE
#ifdef GM_SAFE_C_HEAP

#include <malloc.h>
#include <sys/mman.h>

void *__libc_malloc(size_t);
void *__libc_calloc(size_t, size_t);
void *__libc_realloc(void *, size_t);
void *__libc_memalign(size_t, size_t);
void __libc_free(void *);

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
    void *m = mmap(NULL, sizeof(gm_ch_region), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    errno = saved;
    if (m == MAP_FAILED) return NULL;
    gm_ch_region *none = NULL;
    if (__atomic_compare_exchange_n(&gm_ch_regions[i], &none, (gm_ch_region *)m, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return (gm_ch_region *)m;
    munmap(m, sizeof(gm_ch_region));
    return none;
}

static inline uint64_t *gm_ch_word(gm_ch_region *r, uintptr_t a) { return &r->blocks[(a & (((uintptr_t)1 << GM_CH_REGION_BITS) - 1)) >> 9]; }
static inline size_t *gm_ch_size_at(uintptr_t a) { return (size_t *)(a + malloc_usable_size((void *)a) - sizeof(size_t)); }
static inline size_t gm_ch_mix(uintptr_t a, size_t n) { return n ^ (size_t)(a * 0x9e3779b97f4a7c15ULL); }

/* The size C asked for of the block at `a`. */
static size_t gm_ch_size(uintptr_t a) {
    size_t all = malloc_usable_size((void *)a), n = gm_ch_mix(a, *gm_ch_size_at(a));
    return n <= all - sizeof(size_t) && all - n < 8192 ? n : all;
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

/* The block of `n` bytes at `p`, for which libc was asked for a word more, is C's. */
static inline void *gm_ch_add(void *p, size_t n) {
    uintptr_t a = (uintptr_t)p, end = gm_ch_end(a, n);
    if (p == NULL) return NULL;
    *gm_ch_size_at(a) = gm_ch_mix(a, n);
    if (a >> 9 == end >> 9) (void)gm_ch_set(a, GM_CH_START << GM_CH_SHIFT(a) | GM_CH_END << GM_CH_SHIFT(end));
    else if (gm_ch_set(end, GM_CH_END << GM_CH_SHIFT(end)) && !gm_ch_set(a, GM_CH_START << GM_CH_SHIFT(a))) (void)gm_ch_clear(end);
    return p;
}

/* The block at `a` is C's no more; whether it was, and whether Gamma code has seen it. */
static inline uint64_t gm_ch_remove(uintptr_t a) {
    if ((gm_ch_mark(a) & GM_CH_START) == 0) return 0;
    uintptr_t end = gm_ch_end(a, gm_ch_size(a));
    /* (The size may be lost.) */
    if (gm_ch_mark(end) != GM_CH_END) for (end = a + 16; gm_ch_mark(end) != GM_CH_END; end += 16) {}
    uint64_t was = gm_ch_clear(a);
    (void)gm_ch_clear(end);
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
    size_t size = gm_ch_size(lo);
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

/* C frees the block at `p`, which Gamma code has seen: pointers to it are dead, and libc gets
 * the memory once no thread can be using it. */
static __attribute__((noinline)) void gm_ch_free_seen(void *p) {
    uintptr_t lo = (uintptr_t)p;
    gm_rt_acquire();
    uint32_t i = *gm_safe_xfind(lo);
    uint64_t h = i != 0 ? gm_safe_xs[i].h : 0;
    gm_rt_release();
    gm_cap *c = gm_safe_live(h);
    if (c == NULL || (GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_RELAXED) & GM_CAP_FOREIGN) == 0) {
        __libc_free(p);
        return;
    }
    uint64_t gf = GM_SAFE_OR(&c->gen_flags, (uint64_t)GM_CAP_FREED, __ATOMIC_SEQ_CST);
    if ((gf & GM_CAP_FREED) != 0) return;
    size_t size = c->orig_size;
    GM_SAFE_STORE(&c->r_size, 0, __ATOMIC_RELEASE);
    GM_SAFE_STORE(&c->w_size, 0, __ATOMIC_RELEASE);
    gm_safe_unexpose(h, lo);
    int saved = errno;
    gm_safe_retire((uint32_t)(h & GM_CAP_IDX_MASK), p, NULL, size);
    errno = saved;
}

/* The block at `p`, which Gamma code has seen, stays in place with `n` bytes. */
static bool gm_ch_resize_seen(void *p, size_t n) {
    uintptr_t lo = (uintptr_t)p;
    size_t all = malloc_usable_size(p);
    if (n > all - sizeof(size_t) || n < all / 2) return false;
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

/* Weak: with a libc or an allocator linked statically, whose definitions are used instead, the
 * map stays empty, and C's memory is as on other systems. */
#define GM_CH_API __attribute__((weak, used, visibility("default"), noinline))
#define GM_CH_MAX ((size_t)PTRDIFF_MAX - 64)

GM_CH_API void *malloc(size_t n) {
    if (n > GM_CH_MAX) { errno = ENOMEM; return NULL; }
    return gm_ch_add(__libc_malloc(n + sizeof(size_t)), n);
}

GM_CH_API void *calloc(size_t k, size_t size) {
    size_t n;
    if (__builtin_mul_overflow(k, size, &n) || n > GM_CH_MAX) { errno = ENOMEM; return NULL; }
    return gm_ch_add(__libc_calloc(1, n + sizeof(size_t)), n);
}

GM_CH_API void free(void *p) {
    if (p == NULL) return;
    if (__builtin_expect(gm_ch_remove((uintptr_t)p) == GM_CH_SEEN, 0)) gm_ch_free_seen(p);
    else __libc_free(p);
}

GM_CH_API void *realloc(void *p, size_t n) {
    if (p == NULL) return malloc(n);
    if (n == 0) { free(p); return NULL; }
    if (n > GM_CH_MAX) { errno = ENOMEM; return NULL; }
    uintptr_t a = (uintptr_t)p;
    uint64_t mark = gm_ch_mark(a);
    if ((mark & GM_CH_START) == 0) return __libc_realloc(p, n);
    if (mark == GM_CH_SEEN) {
        if (gm_ch_resize_seen(p, n)) return p;
        size_t old = gm_ch_size(a);
        void *q = malloc(n);
        if (q == NULL) return NULL;
        memcpy(q, p, old < n ? old : n);
        free(p);
        return q;
    }
    size_t old = gm_ch_size(a);
    (void)gm_ch_remove(a);
    void *q = __libc_realloc(p, n + sizeof(size_t));
    if (q == NULL) {
        (void)gm_ch_add(p, old);
        return NULL;
    }
    return gm_ch_add(q, n);
}

GM_CH_API void *memalign(size_t align, size_t n) {
    if (n > GM_CH_MAX) { errno = ENOMEM; return NULL; }
    return gm_ch_add(__libc_memalign(align, n + sizeof(size_t)), n);
}
GM_CH_API void *aligned_alloc(size_t align, size_t n) { return memalign(align, n); }
GM_CH_API int posix_memalign(void **out, size_t align, size_t n) {
    if (align % sizeof(void *) != 0 || align == 0 || (align & (align - 1)) != 0) return EINVAL;
    int saved = errno;
    void *p = memalign(align, n);
    errno = saved;
    if (p == NULL) return ENOMEM;
    *out = p;
    return 0;
}

#else
static uint64_t gm_safe_c_block(uintptr_t a) { (void)a; return 0; }
#endif
#endif
