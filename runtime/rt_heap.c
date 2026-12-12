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

/* Blocks are over-allocated and aligned by hand so that any power-of-two alignment works on
 * every libc; the address of the underlying allocation is stored just before the block. */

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
    if (align == 0) align = 1;
#ifdef __FILC__
    /* Under Fil-C a block is an allocation of its own, so the capability of the pointer
       covers exactly the block, and freeing it revokes every pointer into it. */
    /* Fil-C stops the program on a request larger than it can ever serve; no address
       space holds 2^47 bytes, so such a request fails like any other. */
    if ((uint64_t)size >= ((uint64_t)1 << 47)) return NULL;
    uint8_t *p = (uint8_t *)zgc_aligned_alloc(align, size);
    if (p == NULL) return NULL;
    uintptr_t a = (uintptr_t)p;
#else
    if (size > SIZE_MAX - align - sizeof(void *)) return NULL;
    uint8_t *raw = (uint8_t *)malloc(size + align + sizeof(void *));
    if (raw == NULL) return NULL;
    uintptr_t a = ((uintptr_t)raw + sizeof(void *) + (align - 1)) & ~(uintptr_t)(align - 1);
    uint8_t *p = raw + (a - (uintptr_t)raw);
    memcpy(p - sizeof(void *), &raw, sizeof raw);
#endif
    if (gm_debug != 0) {
        memset(p, 0xAA, size);
        gm_rt_acquire();
        gm_hb_record(a, size);
        gm_rt_release();
    }
    return p;
}

static void gm_heap_release(void *p) {
#ifdef __FILC__
    free(p);
#else
    uint8_t *raw;
    memcpy(&raw, (uint8_t *)p - sizeof(void *), sizeof raw);
    free(raw);
#endif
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
    (void)align;
    if (gm_debug == 0) {
        if (p != NULL) gm_heap_release(p);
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
 * copying them. NULL if it cannot, with p as it was, and always in Debug builds, which
 * keep track of every block, and under Fil-C. */
GM_API void *gm_heap_remap(void *p, size_t old, size_t new, size_t align) {
#ifdef __FILC__
    (void)p; (void)old; (void)new; (void)align;
    return NULL;
#else
    if (align == 0) align = 1;
    if (gm_debug != 0 || new > SIZE_MAX - align - sizeof(void *)) return NULL;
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
#endif
}

#endif /* GM_FREESTANDING */

