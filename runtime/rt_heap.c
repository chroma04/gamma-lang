/* ---- heap ------------------------------------------------------------------------ */

#ifdef GM_FREESTANDING
/* The program supplies its own allocators; the system heap does not exist. The Debug-build
 * records of which allocator owns a block are not kept. */
GM_API void *gm_heap_alloc(size_t size, size_t align) { (void)size; (void)align; return NULL; }
GM_API void gm_heap_free(void *p, size_t size, size_t align, const char *file, uint32_t line, uint32_t col) {
    (void)p; (void)size; (void)align; (void)file; (void)line; (void)col;
}
GM_API void *gm_heap_remap(void *p, size_t old, size_t new, size_t align) {
    (void)p; (void)old; (void)new; (void)align;
    return NULL;
}
GM_API void gm_alloc_tag(void *p, void *owner, void *vt, const uint8_t *file, size_t flen, uint32_t line, uint32_t col) {
    (void)p; (void)owner; (void)vt; (void)file; (void)flen; (void)line; (void)col;
}
GM_API void gm_alloc_check(void *p, void *owner, void *vt, const uint8_t *file, size_t flen, uint32_t line, uint32_t col,
                           const char *tfile, uint32_t tline, uint32_t tcol) {
    (void)p; (void)owner; (void)vt; (void)file; (void)flen; (void)line; (void)col;
    (void)tfile; (void)tline; (void)tcol;
}
#else

/* A block has a header only where it needs one: whoever frees a block gives its size and
 * alignment, which say how it was allocated.
 *
 *   - Debug builds (gm_debug), and blocks aligned to more than malloc guarantees: malloc's
 *     block, over-allocated and aligned by hand, with malloc's address just before the block.
 *   - Small blocks: cut from spans, below. Not with AddressSanitizer, which is to see each
 *     block.
 *   - The others: malloc's own. */
#define GM_MALLOC_ALIGN _Alignof(max_align_t)

/* ---- small blocks ------------------------------------------------------------------------
 *
 * Blocks of at most GM_SMALL_MAX bytes come in classes 16 bytes apart. They are cut from spans
 * of GM_SPAN bytes, aligned to their size, so that a block's address gives its span. A span
 * holds blocks of one class and belongs to one heap, and a heap to one thread, which allocates
 * from its own spans and frees into them without a lock or an atomic operation. When all the
 * blocks of a span are back, it serves any class, and past a reserve it returns to the system.
 *
 * A block freed by another thread goes into the mailbox of its heap, a list that any thread
 * may push to and that the owner empties when a class has no block left.
 *
 * As a thread ends, its heap waits for the next thread that needs one. Until then a block of it
 * is freed under gm_rt_lock (which is held over a fork), so that the spans of a thread's results
 * return to the system though the thread is gone. */
#define GM_SMALL_MAX 256
#define GM_SMALL_CLASSES (GM_SMALL_MAX / 16)
#define GM_SPAN ((size_t)64 << 10)

/* A free block. `mark` is GM_SMALL_FREE of its address, which a block in use holds only by
 * chance: the sign of a double free. */
typedef struct gm_small { struct gm_small *next; uintptr_t mark; } gm_small;
#define GM_SMALL_FREE(b) ((uintptr_t)(b) ^ (uintptr_t)0x9e3779b97f4a7c15ull)

typedef struct gm_small_heap gm_small_heap;
typedef struct gm_span {
    gm_small_heap *heap;            /* the same for as long as a block is out */
    gm_small *free;
    uint32_t out;                   /* the blocks in use, or in the mailbox */
    uint32_t cut, total;            /* the blocks ever cut, and those there is room for */
    uint32_t cls;
    struct gm_span *next, *prev;    /* the heap's spans of the class that have a block to give */
} gm_span;
#define GM_SPAN_HEAD ((sizeof(gm_span) + 15) & ~(size_t)15)
#define GM_SPAN_OF(b) ((gm_span *)((uintptr_t)(b) & ~(uintptr_t)(GM_SPAN - 1)))

struct gm_small_heap {
    gm_span *spans[GM_SMALL_CLASSES];
    gm_span *empty;                 /* the reserve, linked by `next` */
    size_t nempty, used;
    gm_small_heap *next;            /* the heaps without a thread (guarded by gm_rt_lock) */
    char apart[64];                 /* what other threads write, away from the owner's fields */
    gm_small *mail;                 /* atomic */
    int idle;                       /* atomic; changes under gm_rt_lock: without a thread */
};

_Static_assert(sizeof(gm_small) <= 16, "a free block fits in the smallest class");
_Static_assert(GM_SMALL_MAX % 16 == 0 && GM_SPAN_HEAD + GM_SMALL_MAX * 64 <= GM_SPAN, "a span has room for its blocks");

static GM_TLS gm_small_heap *gm_small_mine;
static gm_small_heap *gm_small_idle;    /* guarded by gm_rt_lock */

static inline size_t gm_small_class(size_t size) { return size == 0 ? 0 : (size - 1) >> 4; }

/* Memory for a span; NULL if there is none. */
static void *gm_span_map(void) {
#ifdef _WIN32
    return VirtualAlloc(NULL, GM_SPAN, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
    /* A little less than a span, for the C library's header of the next one: spans then lie
       side by side, without a gap that the alignment would leave. */
    void *p;
    return posix_memalign(&p, GM_SPAN, GM_SPAN - 64) == 0 ? p : NULL;
#endif
}
static void gm_span_unmap(void *p) {
#ifdef _WIN32
    VirtualFree(p, 0, MEM_RELEASE);
#else
    free(p);
#endif
}

static void gm_span_link(gm_small_heap *h, gm_span *s) {
    gm_span **head = &h->spans[s->cls];
    s->prev = NULL;
    s->next = *head;
    if (*head != NULL) (*head)->prev = s;
    *head = s;
}
static void gm_span_unlink(gm_small_heap *h, gm_span *s) {
    if (s->prev != NULL) s->prev->next = s->next;
    else h->spans[s->cls] = s->next;
    if (s->next != NULL) s->next->prev = s->prev;
}

static bool gm_small_is_idle(gm_small_heap *h) { return __atomic_load_n(&h->idle, __ATOMIC_ACQUIRE) != 0; }

/* No block of the linked span s is out: into the reserve, which is for a program that frees
 * much and allocates it again, or back to the system. */
static void gm_span_retire(gm_small_heap *h, gm_span *s) {
    gm_span_unlink(h, s);
    h->used--;
    if (h->nempty < 8 + h->used / 2 && !gm_small_is_idle(h)) {
        s->next = h->empty;
        h->empty = s;
        h->nempty++;
    } else gm_span_unmap(s);
}

/* Block b of span s is back, where that needs more than putting it on the span's list: the span
 * had no block to give, or has none out any more. */
static __attribute__((noinline)) void gm_span_turn(gm_small_heap *h, gm_span *s) {
    if (s->out + 1 == s->total) gm_span_link(h, s);
    /* The last span of its class stays, for a program that allocates and frees in turn. */
    if (s->out == 0 && (s->next != NULL || s->prev != NULL || gm_small_is_idle(h))) gm_span_retire(h, s);
}

static inline void gm_small_put(gm_small_heap *h, gm_span *s, gm_small *b) {
    b->next = s->free;
    b->mark = GM_SMALL_FREE(b);
    s->free = b;
    uint32_t out = --s->out;
    if (out == 0 || out + 1 == s->total) gm_span_turn(h, s);
}

/* Puts back the blocks that other threads freed. */
static void gm_small_open_mail(gm_small_heap *h) {
    if (__atomic_load_n(&h->mail, __ATOMIC_RELAXED) == NULL) return;
    gm_small *b = __atomic_exchange_n(&h->mail, NULL, __ATOMIC_ACQUIRE);
    while (b != NULL) {
        gm_small *next = b->next;
        gm_small_put(h, GM_SPAN_OF(b), b);
        b = next;
    }
}

/* As a thread ends (from a destructor, as a thread that C started may use the heap too), its
 * heap gives back what it can and waits for another thread. */
static void gm_small_end(void *arg) {
    (void)arg;
    gm_small_heap *h = gm_small_mine;
    if (h == NULL) return;
    gm_small_mine = NULL;
    gm_rt_acquire();
    __atomic_store_n(&h->idle, 1, __ATOMIC_RELEASE);
    gm_small_open_mail(h);
    for (size_t c = 0; c < GM_SMALL_CLASSES; c++) {
        for (gm_span *s = h->spans[c], *next; s != NULL; s = next) {
            next = s->next;
            if (s->out == 0) gm_span_retire(h, s);
        }
    }
    while (h->empty != NULL) {
        gm_span *s = h->empty;
        h->empty = s->next;
        gm_span_unmap(s);
    }
    h->nempty = 0;
    h->next = gm_small_idle;
    gm_small_idle = h;
    gm_rt_release();
}
#if defined(GM_WASI)
static void gm_small_note(gm_small_heap *h) { (void)h; }
#elif defined(_WIN32)
static DWORD gm_small_key = FLS_OUT_OF_INDEXES;
static INIT_ONCE gm_small_once = INIT_ONCE_STATIC_INIT;
static void WINAPI gm_small_fls(PVOID arg) { gm_small_end(arg); }
static BOOL CALLBACK gm_small_init(PINIT_ONCE o, PVOID p, PVOID *c) {
    (void)o; (void)p; (void)c;
    gm_small_key = FlsAlloc(gm_small_fls);
    return TRUE;
}
static void gm_small_note(gm_small_heap *h) {
    InitOnceExecuteOnce(&gm_small_once, gm_small_init, NULL, NULL);
    if (gm_small_key != FLS_OUT_OF_INDEXES) FlsSetValue(gm_small_key, h);
}
#else
static pthread_key_t gm_small_key;
static bool gm_small_keyed;
static void gm_small_init(void) { gm_small_keyed = pthread_key_create(&gm_small_key, gm_small_end) == 0; }
static void gm_small_note(gm_small_heap *h) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, gm_small_init);
    if (gm_small_keyed) pthread_setspecific(gm_small_key, h);
}
#endif

/* Gives the thread a heap: one whose thread has ended, or a new one. */
static gm_small_heap *gm_small_begin(void) {
    gm_rt_acquire();
    gm_small_heap *h = gm_small_idle;
    if (h != NULL) {
        gm_small_idle = h->next;
        __atomic_store_n(&h->idle, 0, __ATOMIC_RELEASE);
    }
    gm_rt_release();
    if (h == NULL) {
        h = (gm_small_heap *)calloc(1, sizeof *h);
        if (h == NULL) return NULL;
    }
    gm_small_mine = h;
    gm_small_note(h);
    return h;
}

/* A block of class c where the class's first span has none, or the thread has no heap. */
static __attribute__((noinline)) void *gm_small_refill(size_t c) {
    gm_small_heap *h = gm_small_mine;
    if (h == NULL && (h = gm_small_begin()) == NULL) return NULL;
    size_t size = (c + 1) * 16;
    gm_span *s = h->spans[c];
    if (s == NULL) {
        gm_small_open_mail(h);
        s = h->spans[c];
    }
    if (s == NULL) {
        s = h->empty;
        if (s != NULL) {
            h->empty = s->next;
            h->nempty--;
        } else {
            s = (gm_span *)gm_span_map();
            if (s == NULL) return NULL;
        }
        h->used++;
        *s = (gm_span){.heap = h, .cls = (uint32_t)c, .total = (uint32_t)((GM_SPAN - 64 - GM_SPAN_HEAD) / size)};
        gm_span_link(h, s);
    }
    if (s->free == NULL) {
        /* A page's worth of blocks at a time, in the order of their addresses. */
        uint32_t n = (uint32_t)(4096 / size);
        if (n > s->total - s->cut) n = s->total - s->cut;
        gm_small **end = &s->free;
        for (uint32_t i = 0; i < n; i++) {
            gm_small *b = (gm_small *)((char *)s + GM_SPAN_HEAD + s->cut++ * size);
            b->mark = GM_SMALL_FREE(b);
            *end = b;
            end = &b->next;
        }
        *end = NULL;
    }
    gm_small *b = s->free;
    s->free = b->next;
    b->mark = 0;
    if (++s->out == s->total) gm_span_unlink(h, s);
    return b;
}

/* Frees block b of a heap that is not the thread's. (If the heap's thread ends just before the
 * block goes into its mailbox, the block waits there for the next that is freed so, or for the
 * heap's next thread.) */
static __attribute__((noinline)) void gm_small_send(gm_small_heap *h, gm_small *b) {
    if (gm_small_is_idle(h)) {
        gm_rt_acquire();
        bool idle = gm_small_is_idle(h);
        if (idle) {
            gm_small_open_mail(h);
            gm_small_put(h, GM_SPAN_OF(b), b);
        }
        gm_rt_release();
        if (idle) return;
    }
    b->next = __atomic_load_n(&h->mail, __ATOMIC_RELAXED);
    while (!__atomic_compare_exchange_n(&h->mail, &b->next, b, true, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) {}
}

/* Block b carries the mark of a free block: traps if it is one. */
static __attribute__((noinline, cold)) void gm_small_freed(gm_small *b, const char *file, uint32_t line, uint32_t col) {
    gm_small *x = GM_SPAN_OF(b)->free;
    while (x != NULL && x != b) x = x->next;
    if (x == NULL) return;
    char msg[64];
    snprintf(msg, sizeof msg, "double free of heap block 0x%llx", (unsigned long long)(uintptr_t)b);
    gm_trap(msg, file, line, col);
}

#ifdef GM_ASAN
static bool gm_small_fits(size_t size, size_t align) { (void)size; (void)align; return false; }
#else
static inline bool gm_small_fits(size_t size, size_t align) { return size <= GM_SMALL_MAX && align <= 16; }
#endif

static inline void *gm_small_alloc(size_t size) {
    size_t c = gm_small_class(size);
    gm_small_heap *h = gm_small_mine;
    if (h == NULL) return gm_small_refill(c);
    gm_span *s = h->spans[c];
    if (s == NULL || s->free == NULL) return gm_small_refill(c);
    gm_small *b = s->free;
    s->free = b->next;
    b->mark = 0;
    if (++s->out == s->total) gm_span_unlink(h, s);
    return b;
}

static inline void gm_small_release(void *p, const char *file, uint32_t line, uint32_t col) {
    gm_small *b = (gm_small *)p;
    gm_span *s = GM_SPAN_OF(b);
    gm_small_heap *h = s->heap;
    if (h != gm_small_mine) {
        gm_small_send(h, b);
        return;
    }
    if (b->mark == GM_SMALL_FREE(b)) gm_small_freed(b, file, line, col);
    gm_small_put(h, s, b);
}

/* ---- the blocks of Debug builds ---------------------------------------------------------- */

/* In debug builds every block ever handed out is remembered: a hash table keyed by address
 * (open addressing; entries are never removed, a freed block is only marked) tells a double
 * free from a free of an address that was never a block. */
enum { GM_HB_EMPTY = 0, GM_HB_LIVE = 1, GM_HB_FREED = 2 };
typedef struct { uintptr_t addr; size_t size; uint8_t state; } gm_hblock;
static gm_hblock *gm_hb_tab;
static size_t gm_hb_cap, gm_hb_used;

static size_t gm_hb_index(uintptr_t addr, size_t cap) {
    uint64_t h = ((uint64_t)addr >> 3) * 0x9e3779b97f4a7c15ull;
    return (size_t)(h >> 29) & (cap - 1);
}

/* The slot for addr: its entry if it has one, else the empty slot where it belongs. */
static gm_hblock *gm_hb_slot(uintptr_t addr) {
    size_t i = gm_hb_index(addr, gm_hb_cap);
    while (gm_hb_tab[i].state != GM_HB_EMPTY && gm_hb_tab[i].addr != addr) i = (i + 1) & (gm_hb_cap - 1);
    return &gm_hb_tab[i];
}

static gm_hblock *gm_hb_find(uintptr_t addr) {
    if (gm_hb_cap == 0) return NULL;
    gm_hblock *s = gm_hb_slot(addr);
    return s->state == GM_HB_EMPTY ? NULL : s;
}

static void gm_hb_record(uintptr_t addr, size_t size) {
    if ((gm_hb_used + 1) * 2 > gm_hb_cap) {
        gm_hblock *old = gm_hb_tab;
        size_t old_cap = gm_hb_cap;
        size_t cap = old_cap == 0 ? 256 : old_cap * 2;
        gm_hblock *tab = (gm_hblock *)calloc(cap, sizeof(gm_hblock));
        if (tab == NULL) gm_trap("out of memory", NULL, 0, 0);
        gm_hb_tab = tab;
        gm_hb_cap = cap;
        for (size_t i = 0; i < old_cap; i++) {
            if (old[i].state != GM_HB_EMPTY) *gm_hb_slot(old[i].addr) = old[i];
        }
        free(old);
    }
    gm_hblock *s = gm_hb_slot(addr);
    if (s->state == GM_HB_EMPTY) gm_hb_used++;
    s->addr = addr;
    s->size = size;
    s->state = GM_HB_LIVE;
}

GM_API void *gm_heap_alloc(size_t size, size_t align) {
    if (gm_debug == 0) {
        if (gm_small_fits(size, align)) return gm_small_alloc(size);
        if (align <= GM_MALLOC_ALIGN) return malloc(size == 0 ? 1 : size);
    }
    if (align == 0) align = 1;
    if (size > SIZE_MAX - align - sizeof(void *)) return NULL;
    uint8_t *raw = (uint8_t *)malloc(size + align + sizeof(void *));
    if (raw == NULL) return NULL;
    uintptr_t a = ((uintptr_t)raw + sizeof(void *) + (align - 1)) & ~(uintptr_t)(align - 1);
    uint8_t *p = raw + (a - (uintptr_t)raw);
    memcpy(p - sizeof(void *), &raw, sizeof raw);
    if (gm_debug != 0) {
        memset(p, 0xAA, size);
        gm_rt_acquire();
        gm_hb_record(a, size);
        gm_rt_release();
    }
    return p;
}

static void gm_heap_release(void *p) {
    uint8_t *raw;
    memcpy(&raw, (uint8_t *)p - sizeof(void *), sizeof raw);
    free(raw);
}

/* ---- allocation tags (Debug builds, §18.3) ---------------------------------------------- */

typedef struct { void *p, *owner, *vt; char *site; } gm_atag;
static gm_atag *gm_atags;      /* open addressing; p == NULL is empty, p == 1 a deleted entry */
static size_t gm_atag_cap, gm_atag_used;

static size_t gm_atag_slot(void *p) {
    uintptr_t h = (uintptr_t)p * (uintptr_t)0x9E3779B97F4A7C15ull;
    return (size_t)(h >> 7) & (gm_atag_cap - 1);
}

static char *gm_site_str(const uint8_t *file, size_t flen, uint32_t line, uint32_t col) {
    char *s = (char *)malloc(flen + 32);
    if (s == NULL) gm_trap("out of memory", NULL, 0, 0);
    memcpy(s, file, flen);
    snprintf(s + flen, 32, ":%u:%u", (unsigned)line, (unsigned)col);
    return s;
}

static void gm_atag_grow(void) {
    gm_atag *old = gm_atags;
    size_t old_cap = gm_atag_cap;
    gm_atag_cap = old_cap ? old_cap * 2 : 256;
    gm_atags = (gm_atag *)calloc(gm_atag_cap, sizeof(gm_atag));
    if (gm_atags == NULL) gm_trap("out of memory", NULL, 0, 0);
    gm_atag_used = 0;
    for (size_t i = 0; i < old_cap; i++) {
        if ((uintptr_t)old[i].p > 1) {
            size_t j = gm_atag_slot(old[i].p);
            while (gm_atags[j].p != NULL) j = (j + 1) & (gm_atag_cap - 1);
            gm_atags[j] = old[i];
            gm_atag_used++;
        }
    }
    free(old);
}

/* The slot holding p, or NULL. */
static gm_atag *gm_atag_find(void *p) {
    if (gm_atag_cap == 0) return NULL;
    for (size_t j = gm_atag_slot(p);; j = (j + 1) & (gm_atag_cap - 1)) {
        if (gm_atags[j].p == NULL) return NULL;
        if (gm_atags[j].p == p) return &gm_atags[j];
    }
}

GM_API void gm_alloc_tag(void *p, void *owner, void *vt, const uint8_t *file, size_t flen, uint32_t line, uint32_t col) {
    char *site = gm_site_str(file, flen, line, col);
    gm_rt_acquire();
    gm_atag *t = gm_atag_find(p);
    if (t == NULL) {
        if (2 * (gm_atag_used + 1) > gm_atag_cap) gm_atag_grow();
        size_t j = gm_atag_slot(p);
        while ((uintptr_t)gm_atags[j].p > 1) j = (j + 1) & (gm_atag_cap - 1);
        t = &gm_atags[j];
        if (t->p == NULL) gm_atag_used++;
    } else {
        free(t->site);
    }
    *t = (gm_atag){p, owner, vt, site};
    gm_rt_release();
}

GM_API void gm_alloc_check(void *p, void *owner, void *vt, const uint8_t *file, size_t flen, uint32_t line, uint32_t col,
                           const char *tfile, uint32_t tline, uint32_t tcol) {
    gm_rt_acquire();
    gm_atag *t = gm_atag_find(p);
    if (t == NULL) {
        gm_rt_release();
        return;
    }
    if (t->owner != owner || t->vt != vt) {
        char *at = gm_site_str(file, flen, line, col);
        char msg[1024];
        snprintf(msg, sizeof msg, "memory allocated at %s is freed at %s through a different allocator", t->site, at);
        gm_rt_release();
        gm_trap(msg, tfile, tline, tcol);
    }
    free(t->site);
    *t = (gm_atag){(void *)1, NULL, NULL, NULL};
    gm_rt_release();
}

GM_API void gm_heap_free(void *p, size_t size, size_t align, const char *file, uint32_t line, uint32_t col) {
    if (gm_debug == 0) {
        if (p == NULL) return;
        if (gm_small_fits(size, align)) gm_small_release(p, file, line, col);
        else if (align <= GM_MALLOC_ALIGN) free(p);
        else gm_heap_release(p);
        return;
    }
    char msg[160];
    gm_rt_acquire();
    gm_hblock *b = gm_hb_find((uintptr_t)p);
    if (b != NULL && b->state == GM_HB_FREED) {
        snprintf(msg, sizeof msg, "double free of heap block 0x%llx", (unsigned long long)(uintptr_t)p);
        gm_rt_release();
        gm_trap(msg, file, line, col);
    }
    if (b != NULL && b->size != size) {
        snprintf(msg, sizeof msg, "invalid free of 0x%llx: the heap block there has %llu bytes, not %llu",
                 (unsigned long long)(uintptr_t)p, (unsigned long long)b->size, (unsigned long long)size);
        gm_rt_release();
        gm_trap(msg, file, line, col);
    }
    if (b == NULL) {
        snprintf(msg, sizeof msg, "invalid free of 0x%llx: not the start of a live heap block of %llu bytes",
                 (unsigned long long)(uintptr_t)p, (unsigned long long)size);
        gm_rt_release();
        gm_trap(msg, file, line, col);
    }
    b->state = GM_HB_FREED;
    gm_rt_release();
    memset(p, 0xDD, size);
    gm_heap_release(p);
}

/* Moves the block p of `old` bytes to one of `new` bytes with the same contents, through
 * realloc, which can grow a block in place or remap a large block's pages instead of
 * copying them. NULL if it cannot, with p as it was: for a small block, unless the new size
 * is of the same class, and always in Debug builds, which keep track of every block. */
GM_API void *gm_heap_remap(void *p, size_t old, size_t new, size_t align) {
    if (align == 0) align = 1;
    if (gm_debug != 0 || new > SIZE_MAX - align - sizeof(void *)) return NULL;
    if (gm_small_fits(old, align) || gm_small_fits(new, align)) {
        bool same = gm_small_fits(old, align) && gm_small_fits(new, align) && gm_small_class(old) == gm_small_class(new);
        return same ? p : NULL;
    }
    if (align <= GM_MALLOC_ALIGN) return realloc(p, new == 0 ? 1 : new);
    uint8_t *raw;
    memcpy(&raw, (uint8_t *)p - sizeof(void *), sizeof raw);
    size_t off = (size_t)((uint8_t *)p - raw);
    uint8_t *nraw = (uint8_t *)realloc(raw, new + align + sizeof(void *));
    if (nraw == NULL) return NULL;
    uintptr_t a = ((uintptr_t)nraw + sizeof(void *) + (align - 1)) & ~(uintptr_t)(align - 1);
    uint8_t *np = nraw + (a - (uintptr_t)nraw);
    /* The new block may be aligned differently from the old one. */
    if ((size_t)(np - nraw) != off) memmove(np, nraw + off, old < new ? old : new);
    memcpy(np - sizeof(void *), &nraw, sizeof nraw);
    return np;
}

#endif /* GM_FREESTANDING */

