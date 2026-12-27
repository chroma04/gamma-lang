/* ---- the C library's own heap (Safe builds, §18.7) ---------------------------------------
 *
 * In a Safe build the program sees every block that C allocates (rt_safe_heap.c). What is
 * underneath, and what the runtime allocates for itself, comes from here: `GM_LIBC(malloc)`,
 * `calloc`, `realloc`, `memalign`, `free` and `usable`.
 *
 * - glibc has other names for its functions, for programs that replace the usual ones.
 * - musl has none that a program can use, so there is a small allocator here.
 * - On macOS it is the zone that was the default when the program started.
 * - On Windows it is the C library that the program is linked with, looked up by name.
 *
 * On other systems, and with AddressSanitizer, whose allocator must stay in place, the names
 * mean the usual functions and C's blocks are not seen. */

#ifdef GM_SAFE

#if !defined(GM_FREESTANDING) && !defined(GM_ASAN) && UINTPTR_MAX > UINT32_MAX && \
    (defined(__linux__) || defined(__APPLE__) || defined(_WIN32))
#define GM_SAFE_C_HEAP 1
#define GM_LIBC(f) gm_cl_##f
#else
#define GM_LIBC(f) f
#endif

#if !defined(GM_SAFE_C_HEAP)

#elif defined(__GLIBC__)
#include <malloc.h>
void *__libc_malloc(size_t);
void *__libc_calloc(size_t, size_t);
void *__libc_realloc(void *, size_t);
void *__libc_memalign(size_t, size_t);
void __libc_free(void *);
#define gm_cl_malloc __libc_malloc
#define gm_cl_calloc __libc_calloc
#define gm_cl_realloc __libc_realloc
#define gm_cl_memalign __libc_memalign
#define gm_cl_free __libc_free
#define gm_cl_usable malloc_usable_size

#elif defined(__APPLE__)
#include <mach/mach.h>
#include <malloc/malloc.h>
static malloc_zone_t *gm_cl_first;
static inline malloc_zone_t *gm_cl_zone(void) {
    malloc_zone_t *z = __atomic_load_n(&gm_cl_first, __ATOMIC_ACQUIRE);
    return z != NULL ? z : malloc_default_zone();
}
static inline void *gm_cl_malloc(size_t n) { return malloc_zone_malloc(gm_cl_zone(), n); }
static inline void *gm_cl_calloc(size_t k, size_t n) { return malloc_zone_calloc(gm_cl_zone(), k, n); }
static inline void *gm_cl_realloc(void *p, size_t n) { return malloc_zone_realloc(gm_cl_zone(), p, n); }
static inline void *gm_cl_memalign(size_t al, size_t n) { return malloc_zone_memalign(gm_cl_zone(), al < sizeof(void *) ? sizeof(void *) : al, n); }
static inline void gm_cl_free(void *p) { if (p != NULL) malloc_zone_free(gm_cl_zone(), p); }
static inline size_t gm_cl_usable(void *p) { return gm_cl_zone()->size(gm_cl_zone(), p); }

#elif defined(_WIN32)
typedef struct {
    void *(__cdecl *malloc)(size_t);
    void *(__cdecl *calloc)(size_t, size_t);
    void *(__cdecl *realloc)(void *, size_t);
    void (__cdecl *free)(void *);
    size_t (__cdecl *msize)(void *);
    intptr_t (__cdecl *heap)(void);
} gm_cl_table;
static gm_cl_table gm_cl_fns;
/* What this thread is asking the heap about an address that may be no block of it (gm_ch_look),
 * for gm_veh: whether there is one, where the heap handles a fault itself, or its size, where a
 * fault makes the question start again at `back`, as failed. */
enum { GM_HEAP_ASKS_NOTHING, GM_HEAP_ASKS_VALID, GM_HEAP_ASKS_SIZE, GM_HEAP_FAILED };
static GM_TLS volatile int gm_heap_probe;
static GM_TLS CONTEXT *gm_heap_back;
static int gm_cl_ready;

/* The program's `malloc` may be called before anything else of it runs, and from several
 * threads, which then find the same. */
static __attribute__((noinline, cold)) void gm_cl_load(void) {
#ifdef _UCRT
    HMODULE m = GetModuleHandleW(L"ucrtbase.dll");
#else
    HMODULE m = GetModuleHandleW(L"msvcrt.dll");
#endif
    if (m == NULL) abort();
#define GM_CL_FIND(field, name) __atomic_store_n((void **)&gm_cl_fns.field, (void *)GetProcAddress(m, name), __ATOMIC_RELAXED)
    GM_CL_FIND(malloc, "malloc");
    GM_CL_FIND(calloc, "calloc");
    GM_CL_FIND(realloc, "realloc");
    GM_CL_FIND(free, "free");
    GM_CL_FIND(msize, "_msize");
    GM_CL_FIND(heap, "_get_heap_handle");
#undef GM_CL_FIND
    if (gm_cl_fns.malloc == NULL || gm_cl_fns.calloc == NULL || gm_cl_fns.realloc == NULL || gm_cl_fns.free == NULL || gm_cl_fns.msize == NULL) abort();
    __atomic_store_n(&gm_cl_ready, 1, __ATOMIC_RELEASE);
}
static inline gm_cl_table *gm_cl(void) {
    if (__builtin_expect(__atomic_load_n(&gm_cl_ready, __ATOMIC_ACQUIRE) == 0, 0)) gm_cl_load();
    return &gm_cl_fns;
}
static inline void *gm_cl_malloc(size_t n) { return gm_cl()->malloc(n); }
static inline void *gm_cl_calloc(size_t k, size_t n) { return gm_cl()->calloc(k, n); }
static inline void *gm_cl_realloc(void *p, size_t n) { return gm_cl()->realloc(p, n); }
static inline void gm_cl_free(void *p) { gm_cl()->free(p); }
static inline size_t gm_cl_usable(void *p) { return gm_cl()->msize(p); }

#else
/* A plain allocator. Memory is in chunks aligned to GM_CL_CHUNK that begin with a header, by
 * which a block's address leads to its size. A chunk is of blocks of one size, which go from
 * and to a list, or is a single large block, which goes back to the system. */
#include <sys/mman.h>
#define GM_CL_CHUNK ((size_t)1 << 20)
#define GM_CL_HEADER ((size_t)4096)
#define GM_CL_SMALL ((size_t)1 << 16)   /* the largest size with a list */
#define GM_CL_CLASSES 64
typedef struct {
    size_t block;                       /* the size of each block, or of the one */
    void *map;                          /* a large block's memory; NULL for others */
    size_t map_len;
} gm_cl_header;
typedef struct gm_cl_free_block { struct gm_cl_free_block *next; } gm_cl_free_block;

static pthread_mutex_t gm_cl_lock = PTHREAD_MUTEX_INITIALIZER;
static gm_cl_free_block *gm_cl_lists[GM_CL_CLASSES];
static uint8_t *gm_cl_next[GM_CL_CLASSES], *gm_cl_end[GM_CL_CLASSES];   /* the newest chunk's unused part */

static void gm_cl_fork_lock(void) { pthread_mutex_lock(&gm_cl_lock); }
static void gm_cl_fork_unlock(void) { pthread_mutex_unlock(&gm_cl_lock); }
static __attribute__((constructor)) void gm_cl_at_fork(void) { pthread_atfork(gm_cl_fork_lock, gm_cl_fork_unlock, gm_cl_fork_unlock); }

/* Sizes are multiples of 16 up to 256, and then four between each power of two and the next. */
static inline size_t gm_cl_class(size_t n, size_t *block) {
    size_t u = n <= 16 ? 1 : (n + 15) / 16;
    if (u <= 16) {
        *block = u * 16;
        return u - 1;
    }
    size_t shift = (size_t)(61 - __builtin_clzll((unsigned long long)(u - 1)));   /* u - 1 has shift + 3 bits */
    size_t q = ((u - 1) >> shift) + 1;                                            /* 5 to 8 */
    *block = (q << shift) * 16;
    return 16 + (shift - 2) * 4 + (q - 5);
}

/* The header of the chunk that `p` is a block of. A block at the start of a chunk's place has
 * so large an alignment that its header is right before it instead. */
static inline gm_cl_header *gm_cl_header_of(const void *p) {
    uintptr_t a = (uintptr_t)p;
    return (gm_cl_header *)(a % GM_CL_CHUNK == 0 ? a - GM_CL_HEADER : a & ~(uintptr_t)(GM_CL_CHUNK - 1));
}

static void *gm_cl_map(size_t n) {
    void *m = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    return m == MAP_FAILED ? NULL : m;
}

static void *gm_cl_large(size_t align, size_t n) {
    size_t lead = align < GM_CL_HEADER ? GM_CL_HEADER : align;
    if (n > PTRDIFF_MAX || align > PTRDIFF_MAX / 4 || n > PTRDIFF_MAX - 2 * lead - 2 * GM_CL_CHUNK) { errno = ENOMEM; return NULL; }
    size_t room = lead + (align > GM_CL_CHUNK ? align : GM_CL_CHUNK), page = GM_CL_HEADER, all = (n + room + page - 1) & ~(page - 1);
    uint8_t *m = (uint8_t *)gm_cl_map(all);
    if (m == NULL) { errno = ENOMEM; return NULL; }
    uintptr_t base = ((uintptr_t)m + GM_CL_CHUNK - 1) & ~(uintptr_t)(GM_CL_CHUNK - 1);
    uintptr_t p = align < GM_CL_CHUNK ? base + lead : ((uintptr_t)m + GM_CL_HEADER + align - 1) & ~(uintptr_t)(align - 1);
    /* What is before the header and after the block goes back. (Pages may be larger here.) */
    gm_cl_header *h = gm_cl_header_of((void *)p);
    uintptr_t lo = (uintptr_t)h, hi = (p + n + page - 1) & ~(uintptr_t)(page - 1), sys = (uintptr_t)sysconf(_SC_PAGESIZE);
    lo &= ~(sys - 1);
    hi = (hi + sys - 1) & ~(sys - 1);
    if (hi > (uintptr_t)m + all) hi = (uintptr_t)m + all;
    if (lo > (uintptr_t)m) munmap(m, lo - (uintptr_t)m);
    if (hi < (uintptr_t)m + all && hi % sys == 0) munmap((void *)hi, (uintptr_t)m + all - hi);
    *h = (gm_cl_header){hi - p, (void *)lo, hi - lo};
    return (void *)p;
}

static void *gm_cl_malloc(size_t n) {
    if (n > GM_CL_SMALL) return gm_cl_large(16, n);
    size_t block, c = gm_cl_class(n, &block);
    pthread_mutex_lock(&gm_cl_lock);
    gm_cl_free_block *b = gm_cl_lists[c];
    if (b != NULL) {
        gm_cl_lists[c] = b->next;
    } else {
        if ((size_t)(gm_cl_end[c] - gm_cl_next[c]) < block) {
            uint8_t *m = (uint8_t *)gm_cl_map(2 * GM_CL_CHUNK);
            if (m == NULL) {
                pthread_mutex_unlock(&gm_cl_lock);
                errno = ENOMEM;
                return NULL;
            }
            uint8_t *base = (uint8_t *)(((uintptr_t)m + GM_CL_CHUNK - 1) & ~(uintptr_t)(GM_CL_CHUNK - 1));
            if (base > m) munmap(m, (size_t)(base - m));
            if (base + GM_CL_CHUNK < m + 2 * GM_CL_CHUNK) munmap(base + GM_CL_CHUNK, (size_t)(m + GM_CL_CHUNK - base));
            *(gm_cl_header *)base = (gm_cl_header){block, NULL, 0};
            gm_cl_next[c] = base + 64;
            gm_cl_end[c] = base + GM_CL_CHUNK;
        }
        b = (gm_cl_free_block *)gm_cl_next[c];
        gm_cl_next[c] += block;
    }
    pthread_mutex_unlock(&gm_cl_lock);
    return b;
}

static size_t gm_cl_usable(void *p) { return gm_cl_header_of(p)->block; }

static void gm_cl_free(void *p) {
    if (p == NULL) return;
    gm_cl_header *h = gm_cl_header_of(p);
    if (h->map != NULL) {
        int saved = errno;
        munmap(h->map, h->map_len);
        errno = saved;
        return;
    }
    size_t block, c = gm_cl_class(h->block, &block);
    pthread_mutex_lock(&gm_cl_lock);
    ((gm_cl_free_block *)p)->next = gm_cl_lists[c];
    gm_cl_lists[c] = (gm_cl_free_block *)p;
    pthread_mutex_unlock(&gm_cl_lock);
}

static void *gm_cl_calloc(size_t k, size_t size) {
    size_t n;
    if (__builtin_mul_overflow(k, size, &n)) { errno = ENOMEM; return NULL; }
    void *p = gm_cl_malloc(n);
    if (p != NULL && n <= GM_CL_SMALL) memset(p, 0, n);
    return p;
}

static void *gm_cl_realloc(void *p, size_t n) {
    if (p == NULL) return gm_cl_malloc(n);
    size_t all = gm_cl_usable(p);
    if (n <= all && n >= all / 2) return p;
    void *q = gm_cl_malloc(n);
    if (q == NULL) return NULL;
    memcpy(q, p, all < n ? all : n);
    gm_cl_free(p);
    return q;
}

static void *gm_cl_memalign(size_t align, size_t n) {
    if (align == 0 || (align & (align - 1)) != 0) { errno = EINVAL; return NULL; }
    return align <= 16 ? gm_cl_malloc(n) : gm_cl_large(align, n);
}
#endif

#endif
