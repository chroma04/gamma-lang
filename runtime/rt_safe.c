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
 */

#ifdef GM_SAFE

#ifdef GM_FREESTANDING
static gm_cap gm_safe_static_chunk[1u << GM_CAP_CHUNK_BITS];
#endif

GM_API gm_cap *gm_safe_chunks[GM_CAP_MAX_CHUNKS];
static uint32_t gm_safe_nchunks;
static uint32_t gm_safe_next_idx = 1; /* slot 0 is reserved (never allocated) */
static int gm_safe_threaded;

/* Global free list of recycled slot indices (guarded by gm_rt_lock). */
#ifndef GM_FREESTANDING
static uint32_t *gm_safe_free_buf;
static size_t gm_safe_free_len, gm_safe_free_cap;

/* Thread-local slot cache for fast single-threaded stack/heap cap recycling. */
#define GM_SAFE_TLS_CACHE 64
static GM_TLS uint32_t gm_safe_tls_free[GM_SAFE_TLS_CACHE];
static GM_TLS uint32_t gm_safe_tls_n;

/* Multi-threaded quarantine: delays freeing payloads/aux and recycling slot indices so a
 * racing thread between gm_safe_check and its memory access never reads unmapped memory. */
typedef struct { uint32_t idx; void *payload; uint64_t *aux; size_t bytes; } gm_safe_qitem;
#define GM_SAFE_QMAX 8192
static gm_safe_qitem gm_safe_quarantine[GM_SAFE_QMAX];
static size_t gm_safe_qhead, gm_safe_qcount, gm_safe_qbytes;
#define GM_SAFE_QBYTES_MAX ((size_t)32 << 20)
#else
static uint32_t gm_safe_free_ring[GM_CAP_CHUNK_SIZE];
static size_t gm_safe_free_len;
#endif

/* Per-thread / per-fiber stack capability chain, FFI arg chain, and TLS capability chain. */
GM_API GM_TLS gm_safe_frame_cap *gm_safe_stack_top;
GM_API GM_TLS gm_safe_ffi_frame *gm_safe_ffi_top;
static GM_TLS uint64_t *gm_safe_tls_caps;
static GM_TLS size_t gm_safe_tls_caps_len, gm_safe_tls_caps_cap;

/* Striped spinlocks for atomic pointer operations (portable across all targets). */
static uint32_t gm_safe_atomic_locks[64];

static inline void gm_safe_ptr_lock(uintptr_t addr) {
    uint32_t *lk = &gm_safe_atomic_locks[(addr >> 3) & 63u];
    while (__atomic_exchange_n(lk, 1u, __ATOMIC_ACQUIRE) != 0) {}
}

static inline void gm_safe_ptr_unlock(uintptr_t addr) {
    uint32_t *lk = &gm_safe_atomic_locks[(addr >> 3) & 63u];
    __atomic_store_n(lk, 0u, __ATOMIC_RELEASE);
}

static inline gm_cap *gm_safe_slot(uint32_t idx) {
    return &gm_safe_chunks[idx >> GM_CAP_CHUNK_BITS][idx & GM_CAP_CHUNK_MASK];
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
    uint32_t flags = (uint32_t)(__atomic_load_n(&c->gen_flags, __ATOMIC_RELAXED) & GM_CAP_IDX_MASK);
    char msg[256];
    if (flags & GM_CAP_FREED) {
        const char *what = (flags & GM_CAP_STACK) ? "dead local or fiber stack"
                         : (flags & GM_CAP_TLS) ? "exited thread's thread-local variable"
                         : "freed allocation";
        snprintf(msg, sizeof msg, "safe memory error: %s of %llu byte%s at 0x%llx in %s",
                 write ? "write" : "read", (unsigned long long)len, len == 1 ? "" : "s",
                 (unsigned long long)p.ptr, what);
    } else if (flags & GM_CAP_FUNC) {
        snprintf(msg, sizeof msg, "safe memory error: cannot %s function pointer 0x%llx as data",
                 write ? "write" : "read", (unsigned long long)p.ptr);
    } else if (write && (flags & GM_CAP_READONLY)) {
        snprintf(msg, sizeof msg, "safe memory error: write of %llu byte%s to read-only memory at 0x%llx",
                 (unsigned long long)len, len == 1 ? "" : "s", (unsigned long long)p.ptr);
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

/* ---- capability table allocation & revocation ----------------------------------------- */

static void gm_safe_free_push_locked(uint32_t idx) {
    gm_cap *c = gm_safe_slot(idx);
    uint64_t gen = c->gen_flags >> GM_CAP_IDX_BITS;
    if (gen >= GM_CAP_MAX_GEN) return; /* permanently retire slot: wraparound is impossible */
#ifdef GM_FREESTANDING
    if (gm_safe_free_len < GM_CAP_CHUNK_SIZE) gm_safe_free_ring[gm_safe_free_len++] = idx;
#else
    if (gm_safe_free_len == gm_safe_free_cap) {
        size_t ncap = gm_safe_free_cap ? gm_safe_free_cap * 2 : 256;
        uint32_t *nb = (uint32_t *)realloc(gm_safe_free_buf, ncap * sizeof(uint32_t));
        if (nb == NULL) return; /* leak slot index rather than failing during free */
        gm_safe_free_buf = nb;
        gm_safe_free_cap = ncap;
    }
    gm_safe_free_buf[gm_safe_free_len++] = idx;
#endif
}

#ifndef GM_FREESTANDING
static void gm_safe_quarantine_push(uint32_t idx, void *payload, uint64_t *aux, size_t bytes) {
    gm_rt_acquire();
    while (gm_safe_qcount >= GM_SAFE_QMAX || (gm_safe_qcount > 64 && gm_safe_qbytes + bytes > GM_SAFE_QBYTES_MAX)) {
        gm_safe_qitem old = gm_safe_quarantine[gm_safe_qhead];
        gm_safe_qhead = (gm_safe_qhead + 1) % GM_SAFE_QMAX;
        gm_safe_qcount--;
        gm_safe_qbytes -= old.bytes;
        free(old.payload);
        free(old.aux);
        gm_safe_free_push_locked(old.idx);
    }
    size_t tail = (gm_safe_qhead + gm_safe_qcount) % GM_SAFE_QMAX;
    gm_safe_quarantine[tail] = (gm_safe_qitem){idx, payload, aux, bytes};
    gm_safe_qcount++;
    gm_safe_qbytes += bytes;
    gm_rt_release();
}
#endif

static uint32_t gm_safe_alloc_idx(void) {
#ifndef GM_FREESTANDING
    if (!gm_safe_threaded && gm_safe_tls_n > 0) {
        return gm_safe_tls_free[--gm_safe_tls_n];
    }
#endif
    gm_rt_acquire();
    if (gm_safe_free_len > 0) {
        uint32_t idx = 0;
#ifdef GM_FREESTANDING
        idx = gm_safe_free_ring[--gm_safe_free_len];
#else
        idx = gm_safe_free_buf[--gm_safe_free_len];
#endif
        gm_rt_release();
        return idx;
    }
    uint32_t idx = gm_safe_next_idx;
    uint32_t chunk = idx >> GM_CAP_CHUNK_BITS;
    if (chunk >= GM_CAP_MAX_CHUNKS) {
        gm_rt_release();
        gm_trap("safe memory error: capability table exhausted", NULL, 0, 0);
    }
    if (chunk >= gm_safe_nchunks) {
#ifdef GM_FREESTANDING
        gm_safe_chunks[0] = gm_safe_static_chunk;
        gm_safe_nchunks = 1;
#else
        gm_cap *ch = (gm_cap *)calloc(GM_CAP_CHUNK_SIZE, sizeof(gm_cap));
        if (ch == NULL) {
            gm_rt_release();
            gm_trap("out of memory allocating capability table", NULL, 0, 0);
        }
        __atomic_store_n(&gm_safe_chunks[chunk], ch, __ATOMIC_RELEASE);
        gm_safe_nchunks = chunk + 1;
#endif
    }
    gm_safe_next_idx = idx + 1;
    gm_rt_release();
    return idx;
}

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
    c->c_entry = 0;
    uint64_t gf = (gen << GM_CAP_IDX_BITS) | ((uint64_t)(flags | GM_CAP_LIVE) & GM_CAP_IDX_MASK);
    __atomic_store_n(&c->gen_flags, gf, __ATOMIC_RELEASE);
    return (gen << GM_CAP_IDX_BITS) | (uint64_t)idx;
}

static void gm_safe_recycle_cap(uint32_t idx, void *payload, uint64_t *aux, size_t bytes) {
#ifdef GM_FREESTANDING
    (void)payload;
    (void)aux;
    (void)bytes;
    gm_safe_free_push_locked(idx);
#else
    if (gm_safe_threaded) {
        gm_safe_quarantine_push(idx, payload, aux, bytes);
    } else {
        free(payload);
        free(aux);
        gm_cap *c = gm_safe_slot(idx);
        if ((c->gen_flags >> GM_CAP_IDX_BITS) < GM_CAP_MAX_GEN) {
            if (gm_safe_tls_n < GM_SAFE_TLS_CACHE) {
                gm_safe_tls_free[gm_safe_tls_n++] = idx;
            } else {
                gm_rt_acquire();
                gm_safe_free_push_locked(idx);
                gm_rt_release();
            }
        }
    }
#endif
}

/* Revokes a stack or TLS capability. */
GM_API void gm_safe_cap_revoke(uint64_t h) {
    if (h == 0) return;
    uint32_t idx = (uint32_t)(h & GM_CAP_IDX_MASK);
    gm_cap *c = gm_safe_slot(idx);
    uint64_t gf = __atomic_load_n(&c->gen_flags, __ATOMIC_ACQUIRE);
    if (((gf ^ h) & GM_CAP_GEN_MASK) != 0 || (gf & GM_CAP_FREED) != 0) return;
    uint64_t next = (gf & ~(uint64_t)GM_CAP_LIVE) | (uint64_t)GM_CAP_FREED;
    if (!__atomic_compare_exchange_n(&c->gen_flags, &gf, next, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) return;
    __atomic_store_n(&c->r_size, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&c->w_size, 0, __ATOMIC_RELEASE);
    uint64_t *aux = __atomic_exchange_n(&c->aux, NULL, __ATOMIC_ACQ_REL);
    gm_safe_recycle_cap(idx, NULL, aux, aux ? (c->orig_size / sizeof(uintptr_t) + 1) * sizeof(uint64_t) : 0);
}

/* ---- stack & TLS capability scopes ---------------------------------------------------- */

GM_API uint64_t gm_safe_stack_push(gm_safe_frame_cap *node, void *addr, size_t size) {
    uint64_t h = gm_safe_cap_new((uintptr_t)addr, size, GM_CAP_STACK, 0);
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

GM_API uint64_t gm_safe_reg_tls(void *addr, size_t size) {
    uint64_t h = gm_safe_cap_new((uintptr_t)addr, size, GM_CAP_TLS, 0);
#ifndef GM_FREESTANDING
    if (gm_safe_tls_caps_len == gm_safe_tls_caps_cap) {
        size_t ncap = gm_safe_tls_caps_cap ? gm_safe_tls_caps_cap * 2 : 16;
        uint64_t *nb = (uint64_t *)realloc(gm_safe_tls_caps, ncap * sizeof(uint64_t));
        if (nb == NULL) gm_trap("out of memory", NULL, 0, 0);
        gm_safe_tls_caps = nb;
        gm_safe_tls_caps_cap = ncap;
    }
    gm_safe_tls_caps[gm_safe_tls_caps_len++] = h;
#endif
    return h;
}

GM_API void gm_safe_tls_cleanup(void) {
#ifndef GM_FREESTANDING
    for (size_t i = 0; i < gm_safe_tls_caps_len; i++) gm_safe_cap_revoke(gm_safe_tls_caps[i]);
    free(gm_safe_tls_caps);
    gm_safe_tls_caps = NULL;
    gm_safe_tls_caps_len = gm_safe_tls_caps_cap = 0;
#endif
}

/* ---- InvisiCap aux array helpers ------------------------------------------------------ */

GM_API uint64_t *gm_safe_alloc_aux(gm_cap *c) {
    size_t words = c->orig_size / sizeof(uintptr_t);
    if (words == 0) words = 1;
#ifdef GM_FREESTANDING
    /* Freestanding targets have no libc heap for dynamic aux arrays; keep a small static pool. */
    static uint64_t gm_safe_fs_aux[4096];
    static size_t gm_safe_fs_aux_used;
    if (gm_safe_fs_aux_used + words > 4096) gm_trap("out of memory (safe aux table)", NULL, 0, 0);
    uint64_t *na = &gm_safe_fs_aux[gm_safe_fs_aux_used];
    gm_safe_fs_aux_used += words;
    memset(na, 0, words * sizeof(uint64_t));
    uint64_t *exp = NULL;
    if (__atomic_compare_exchange_n(&c->aux, &exp, na, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return na;
    return exp;
#else
    uint64_t *na = (uint64_t *)calloc(words, sizeof(uint64_t));
    if (na == NULL) gm_trap("out of memory allocating capability shadow", NULL, 0, 0);
    uint64_t *exp = NULL;
    if (__atomic_compare_exchange_n(&c->aux, &exp, na, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return na;
    free(na);
    return exp;
#endif
}

GM_API void gm_safe_clear_aux(uint64_t *aux, size_t off, size_t len) {
    if (len == 0) return;
    size_t pb = sizeof(uintptr_t);
    size_t w0 = off / pb;
    size_t w1 = (off + len - 1) / pb;
    for (size_t w = w0; w <= w1; w++) {
        __atomic_store_n(&aux[w], 0ULL, __ATOMIC_RELAXED);
    }
}

/* ---- static / constant initialization ------------------------------------------------- */

GM_API void gm_safe_init_statics(const gm_safe_static_desc *descs, size_t n) {
    for (size_t i = 0; i < n; i++) {
        uint64_t h = gm_safe_cap_new((uintptr_t)descs[i].addr, descs[i].size,
                                     descs[i].flags | GM_CAP_STATIC, descs[i].fn_sig);
        *descs[i].handle = h;
        if (descs[i].c_entry != NULL) {
            gm_cap *c = gm_safe_slot((uint32_t)(h & GM_CAP_IDX_MASK));
            c->c_entry = (uintptr_t)descs[i].c_entry;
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

/* ---- checked memory transfer & strings ------------------------------------------------ */

GM_API void gm_safe_load_sb(gm_sptr src, uint8_t *dst_b, uint64_t *dst_c, size_t size, size_t nwords,
                            const char *file, uint32_t line, uint32_t col) {
    if (size == 0) return;
    gm_cap *c = gm_safe_check_r(src, size, file, line, col);
    memcpy(dst_b, (const void *)src.ptr, size);
    uint64_t *aux = __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
    size_t off = (size_t)(src.ptr - c->lo);
    if (aux != NULL && (off & (sizeof(uintptr_t) - 1)) == 0) {
        size_t w0 = off / sizeof(uintptr_t);
        size_t full = size / sizeof(uintptr_t);
        for (size_t k = 0; k < full && k < nwords; k++) {
            dst_c[k] = __atomic_load_n(&aux[w0 + k], __ATOMIC_RELAXED);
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
    uint64_t *aux = any_cap ? gm_safe_ensure_aux(c) : __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
    if (aux == NULL) return;
    if (aligned) {
        size_t w0 = off / sizeof(uintptr_t);
        size_t full = size / sizeof(uintptr_t);
        for (size_t k = 0; k < full && k < nwords; k++) {
            __atomic_store_n(&aux[w0 + k], src_c[k], __ATOMIC_RELAXED);
        }
        if (size % sizeof(uintptr_t) != 0) {
            __atomic_store_n(&aux[w0 + full], 0ULL, __ATOMIC_RELAXED);
        }
    } else {
        gm_safe_clear_aux(aux, off, size);
    }
}

GM_API void gm_safe_memmove(gm_sptr dst, gm_sptr src, size_t len, const char *file, uint32_t line, uint32_t col) {
    if (len == 0) return;
    gm_cap *dc = gm_safe_check_w(dst, len, file, line, col);
    gm_cap *sc = gm_safe_check_r(src, len, file, line, col);
    memmove((void *)dst.ptr, (const void *)src.ptr, len);
    uint64_t *saux = __atomic_load_n(&sc->aux, __ATOMIC_ACQUIRE);
    uint64_t *daux = __atomic_load_n(&dc->aux, __ATOMIC_ACQUIRE);
    if (saux == NULL && daux == NULL) return;
    size_t pb = sizeof(uintptr_t);
    size_t doff = (size_t)(dst.ptr - dc->lo);
    size_t soff = (size_t)(src.ptr - sc->lo);
    if ((doff & (pb - 1)) != 0 || (soff & (pb - 1)) != 0) {
        if (daux != NULL) gm_safe_clear_aux(daux, doff, len);
        return;
    }
    size_t nw = len / pb;
    size_t dw0 = doff / pb;
    size_t sw0 = soff / pb;
    if (saux == NULL) {
        if (daux != NULL) gm_safe_clear_aux(daux, doff, len);
        return;
    }
    /* Copy capabilities only if any source word in range actually holds one (or dest already has aux). */
    bool any = daux != NULL;
    if (!any) {
        for (size_t k = 0; k < nw; k++) {
            if (__atomic_load_n(&saux[sw0 + k], __ATOMIC_RELAXED) != 0) { any = true; break; }
        }
    }
    if (!any) return;
    if (daux == NULL) daux = gm_safe_ensure_aux(dc);
    if (dc == sc && dw0 > sw0) {
        for (size_t k = nw; k > 0; k--) {
            uint64_t v = __atomic_load_n(&saux[sw0 + k - 1], __ATOMIC_RELAXED);
            __atomic_store_n(&daux[dw0 + k - 1], v, __ATOMIC_RELAXED);
        }
    } else {
        for (size_t k = 0; k < nw; k++) {
            uint64_t v = __atomic_load_n(&saux[sw0 + k], __ATOMIC_RELAXED);
            __atomic_store_n(&daux[dw0 + k], v, __ATOMIC_RELAXED);
        }
    }
    if ((len & (pb - 1)) != 0) {
        __atomic_store_n(&daux[dw0 + nw], 0ULL, __ATOMIC_RELAXED);
    }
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
    gm_safe_ptr_lock(p.ptr);
    uintptr_t v = __atomic_load_n((const uintptr_t *)p.ptr, __ATOMIC_SEQ_CST);
    uint64_t *aux = __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
    uint64_t cap = (aux != NULL && (off & (sizeof(uintptr_t) - 1)) == 0)
                 ? __atomic_load_n(&aux[off / sizeof(uintptr_t)], __ATOMIC_SEQ_CST) : 0;
    gm_safe_ptr_unlock(p.ptr);
    return (gm_sptr){v, cap};
}

GM_API void gm_safe_atomic_store_ptr(gm_sptr p, gm_sptr v, int ord, const char *file, uint32_t line, uint32_t col) {
    (void)ord;
    gm_cap *c = gm_safe_check_w(p, sizeof(uintptr_t), file, line, col);
    size_t off = (size_t)(p.ptr - c->lo);
    uint64_t *aux = (v.cap != 0 && (off & (sizeof(uintptr_t) - 1)) == 0)
                  ? gm_safe_ensure_aux(c) : __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
    gm_safe_ptr_lock(p.ptr);
    __atomic_store_n((uintptr_t *)p.ptr, v.ptr, __ATOMIC_SEQ_CST);
    if (aux != NULL) {
        if ((off & (sizeof(uintptr_t) - 1)) == 0) {
            __atomic_store_n(&aux[off / sizeof(uintptr_t)], v.cap, __ATOMIC_SEQ_CST);
        } else {
            gm_safe_clear_aux(aux, off, sizeof(uintptr_t));
        }
    }
    gm_safe_ptr_unlock(p.ptr);
}

GM_API gm_sptr gm_safe_atomic_swap_ptr(gm_sptr p, gm_sptr v, int ord, const char *file, uint32_t line, uint32_t col) {
    (void)ord;
    gm_cap *c = gm_safe_check_w(p, sizeof(uintptr_t), file, line, col);
    size_t off = (size_t)(p.ptr - c->lo);
    uint64_t *aux = (v.cap != 0 && (off & (sizeof(uintptr_t) - 1)) == 0)
                  ? gm_safe_ensure_aux(c) : __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
    gm_safe_ptr_lock(p.ptr);
    uintptr_t old_v = __atomic_load_n((const uintptr_t *)p.ptr, __ATOMIC_SEQ_CST);
    uint64_t old_c = (aux != NULL && (off & (sizeof(uintptr_t) - 1)) == 0)
                   ? __atomic_load_n(&aux[off / sizeof(uintptr_t)], __ATOMIC_SEQ_CST) : 0;
    __atomic_store_n((uintptr_t *)p.ptr, v.ptr, __ATOMIC_SEQ_CST);
    if (aux != NULL) {
        if ((off & (sizeof(uintptr_t) - 1)) == 0) {
            __atomic_store_n(&aux[off / sizeof(uintptr_t)], v.cap, __ATOMIC_SEQ_CST);
        } else {
            gm_safe_clear_aux(aux, off, sizeof(uintptr_t));
        }
    }
    gm_safe_ptr_unlock(p.ptr);
    return (gm_sptr){old_v, old_c};
}

GM_API bool gm_safe_atomic_cas_ptr(gm_sptr p, gm_sptr *exp, gm_sptr des, int ok_ord, int fail_ord,
                                   const char *file, uint32_t line, uint32_t col) {
    (void)ok_ord;
    (void)fail_ord;
    gm_cap *c = gm_safe_check_w(p, sizeof(uintptr_t), file, line, col);
    size_t off = (size_t)(p.ptr - c->lo);
    uint64_t *aux = (des.cap != 0 && (off & (sizeof(uintptr_t) - 1)) == 0)
                  ? gm_safe_ensure_aux(c) : __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
    gm_safe_ptr_lock(p.ptr);
    uintptr_t cur_v = __atomic_load_n((const uintptr_t *)p.ptr, __ATOMIC_SEQ_CST);
    uint64_t cur_c = (aux != NULL && (off & (sizeof(uintptr_t) - 1)) == 0)
                   ? __atomic_load_n(&aux[off / sizeof(uintptr_t)], __ATOMIC_SEQ_CST) : 0;
    bool eq = (cur_v == exp->ptr);
    if (eq) {
        __atomic_store_n((uintptr_t *)p.ptr, des.ptr, __ATOMIC_SEQ_CST);
        if (aux != NULL) {
            if ((off & (sizeof(uintptr_t) - 1)) == 0) {
                __atomic_store_n(&aux[off / sizeof(uintptr_t)], des.cap, __ATOMIC_SEQ_CST);
            } else {
                gm_safe_clear_aux(aux, off, sizeof(uintptr_t));
            }
        }
    } else {
        *exp = (gm_sptr){cur_v, cur_c};
    }
    gm_safe_ptr_unlock(p.ptr);
    return eq;
}

/* ---- foreign C boundary marshalling --------------------------------------------------- */

GM_API void *gm_safe_to_c(gm_sptr p, const char *file, uint32_t line, uint32_t col) {
    if (p.ptr == 0 && p.cap == 0) return NULL;
    if (p.cap == 0) gm_safe_trap_null(p.ptr, file, line, col);
    uint32_t idx = (uint32_t)(p.cap & GM_CAP_IDX_MASK);
    gm_cap *c = gm_safe_slot(idx);
    uint64_t gf = __atomic_load_n(&c->gen_flags, __ATOMIC_ACQUIRE);
    if (((gf ^ p.cap) & GM_CAP_GEN_MASK) != 0 || (gf & GM_CAP_FREED) != 0) {
        gm_safe_trap_uaf(p, 0, false, file, line, col);
    }
    if ((gf & GM_CAP_FUNC) != 0 && c->c_entry != 0) return (void *)c->c_entry;
    return (void *)p.ptr;
}

GM_API void *gm_safe_to_c_fn(gm_sptr p, const char *file, uint32_t line, uint32_t col) {
    if (p.ptr == 0 && p.cap == 0) return NULL;
    void *addr = gm_safe_check_fn(p, 0, file, line, col);
    gm_cap *c = gm_safe_slot((uint32_t)(p.cap & GM_CAP_IDX_MASK));
    return c->c_entry != 0 ? (void *)c->c_entry : addr;
}

static bool gm_safe_match_sptr_list(uintptr_t a, const gm_sptr *args, size_t nargs, gm_sptr *out) {
    uint64_t end_match = 0;
    for (size_t i = 0; i < nargs; i++) {
        uint64_t h = args[i].cap;
        if (h == 0) continue;
        gm_cap *c = gm_safe_slot((uint32_t)(h & GM_CAP_IDX_MASK));
        uint64_t gf = __atomic_load_n(&c->gen_flags, __ATOMIC_ACQUIRE);
        if (((gf ^ h) & GM_CAP_GEN_MASK) == 0 && (gf & (GM_CAP_FREED | GM_CAP_FUNC)) == 0) {
            if (a >= c->lo) {
                size_t d = (size_t)(a - c->lo);
                if (d < c->r_size) {
                    *out = (gm_sptr){a, h};
                    return true;
                }
                if (d == c->r_size && end_match == 0) end_match = h;
            }
        }
    }
    if (end_match != 0) {
        *out = (gm_sptr){a, end_match};
        return true;
    }
    return false;
}

GM_API gm_sptr gm_safe_from_c(void *raw, const gm_sptr *args, size_t nargs) {
    if (raw == NULL) return (gm_sptr){0, 0};
    uintptr_t a = (uintptr_t)raw;
    gm_sptr found;
    if (gm_safe_match_sptr_list(a, args, nargs, &found)) return found;
    for (gm_safe_ffi_frame *f = gm_safe_ffi_top; f != NULL; f = f->prev) {
        if (gm_safe_match_sptr_list(a, f->args, f->nargs, &found)) return found;
    }
    /* Fresh pointer from external C code: wrap in a foreign capability. */
    uint64_t h = gm_safe_cap_new(a, (size_t)(UINTPTR_MAX - a), GM_CAP_FOREIGN, 0);
    return (gm_sptr){a, h};
}

static int gm_safe_cap_contains(uint64_t h, uintptr_t a) {
    if (h == 0) return 0;
    gm_cap *c = gm_safe_slot((uint32_t)(h & GM_CAP_IDX_MASK));
    uint64_t gf = __atomic_load_n(&c->gen_flags, __ATOMIC_ACQUIRE);
    if (((gf ^ h) & GM_CAP_GEN_MASK) != 0 || (gf & (GM_CAP_FREED | GM_CAP_FUNC)) != 0) return 0;
    if (a < c->lo) return 0;
    size_t d = (size_t)(a - c->lo);
    if (d < c->r_size) return 2;
    if (d == c->r_size) return 1;
    return 0;
}

GM_API void gm_safe_ffi_begin(gm_safe_ffi_frame *f, const gm_sptr *args, size_t nargs) {
    f->prev = gm_safe_ffi_top;
    f->args = args;
    f->nargs = nargs;
    f->saved = f->saved_inline;
    f->nsaved = 0;
    size_t cap = 32;
    for (size_t i = 0; i < nargs; i++) {
        uint64_t h = args[i].cap;
        if (h == 0) continue;
        gm_cap *c = gm_safe_slot((uint32_t)(h & GM_CAP_IDX_MASK));
        uint64_t gf = __atomic_load_n(&c->gen_flags, __ATOMIC_ACQUIRE);
        if (((gf ^ h) & GM_CAP_GEN_MASK) != 0 || (gf & (GM_CAP_FREED | GM_CAP_FUNC | GM_CAP_READONLY)) != 0) continue;
        uint64_t *aux = __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
        if (aux == NULL) continue;
        size_t nwords = c->orig_size / sizeof(uintptr_t);
        for (size_t j = 0; j < nwords; j++) {
            uint64_t sh = __atomic_load_n(&aux[j], __ATOMIC_RELAXED);
            if (sh == 0) continue;
            if (f->nsaved == cap) {
#ifdef GM_FREESTANDING
                break;
#else
                size_t ncap = cap * 2;
                uint64_t *nb = (uint64_t *)malloc(ncap * sizeof(uint64_t));
                if (nb == NULL) break;
                memcpy(nb, f->saved, f->nsaved * sizeof(uint64_t));
                if (f->saved != f->saved_inline) free(f->saved);
                f->saved = nb;
                cap = ncap;
#endif
            }
            f->saved[f->nsaved++] = sh;
        }
    }
    gm_safe_ffi_top = f;
}

GM_API void gm_safe_ffi_sync(gm_safe_ffi_frame *f) {
    if (f == NULL) return;
    for (size_t i = 0; i < f->nargs; i++) {
        uint64_t h = f->args[i].cap;
        if (h == 0) continue;
        gm_cap *c = gm_safe_slot((uint32_t)(h & GM_CAP_IDX_MASK));
        uint64_t gf = __atomic_load_n(&c->gen_flags, __ATOMIC_ACQUIRE);
        if (((gf ^ h) & GM_CAP_GEN_MASK) != 0 || (gf & (GM_CAP_FREED | GM_CAP_FUNC | GM_CAP_READONLY)) != 0) continue;
        uint64_t *aux = __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
        if (aux == NULL) continue;
        size_t nwords = c->orig_size / sizeof(uintptr_t);
        for (size_t j = 0; j < nwords; j++) {
            uintptr_t raw = 0;
            memcpy(&raw, (const uint8_t *)c->lo + j * sizeof(uintptr_t), sizeof raw);
            uint64_t cur = __atomic_load_n(&aux[j], __ATOMIC_RELAXED);
            if (raw == 0) {
                if (cur != 0) __atomic_store_n(&aux[j], 0ULL, __ATOMIC_RELAXED);
                continue;
            }
            int cur_fit = gm_safe_cap_contains(cur, raw);
            if (cur_fit == 2) continue;
            uint64_t matched = 0;
            uint64_t end_match = cur_fit == 1 ? cur : 0;
            for (size_t k = 0; k < f->nsaved; k++) {
                int fit = gm_safe_cap_contains(f->saved[k], raw);
                if (fit == 2) {
                    matched = f->saved[k];
                    break;
                }
                if (fit == 1 && end_match == 0) end_match = f->saved[k];
            }
            uint64_t best = matched != 0 ? matched : end_match;
            if (best != cur) __atomic_store_n(&aux[j], best, __ATOMIC_RELAXED);
        }
    }
}

GM_API void gm_safe_ffi_end(gm_safe_ffi_frame *f) {
    gm_safe_ffi_sync(f);
    gm_safe_ffi_top = f->prev;
#ifndef GM_FREESTANDING
    if (f->saved != f->saved_inline) free(f->saved);
#endif
}

GM_API void gm_safe_refresh_out_ptr(gm_sptr out_p, const gm_sptr *args, size_t nargs) {
    uint64_t h = out_p.cap;
    if (h == 0) return;
    gm_cap *c = gm_safe_slot((uint32_t)(h & GM_CAP_IDX_MASK));
    uint64_t gf = __atomic_load_n(&c->gen_flags, __ATOMIC_ACQUIRE);
    if (((gf ^ h) & GM_CAP_GEN_MASK) != 0 || (gf & (GM_CAP_FREED | GM_CAP_FUNC | GM_CAP_READONLY)) != 0) return;
    uintptr_t off = out_p.ptr - c->lo;
    if (off > c->w_size || sizeof(uintptr_t) > c->w_size - off || (off & (sizeof(uintptr_t) - 1)) != 0) return;
    uintptr_t raw = 0;
    memcpy(&raw, (const void *)out_p.ptr, sizeof raw);
    if (raw == 0) {
        uint64_t *aux = __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
        if (aux != NULL) __atomic_store_n(&aux[off / sizeof(uintptr_t)], 0ULL, __ATOMIC_RELAXED);
        return;
    }
    gm_sptr sp = gm_safe_from_c((void *)raw, args, nargs);
    if (sp.cap != 0) {
        uint64_t *aux = gm_safe_ensure_aux(c);
        __atomic_store_n(&aux[off / sizeof(uintptr_t)], sp.cap, __ATOMIC_RELAXED);
    }
}

/* Validates a slice of strings (e.g., argv/env passed to gm_proc_launch) and checks every
 * element's capability before the OS sees the pointers. */
GM_API void gm_safe_check_str_slice(gm_sptr s, size_t count, const char *file, uint32_t line, uint32_t col) {
    if (count == 0) return;
    size_t stride = 2 * sizeof(uintptr_t);
    gm_cap *c = gm_safe_check_r(s, count * stride, file, line, col);
    uint64_t *aux = __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
    size_t off = (size_t)(s.ptr - c->lo);
    bool aligned = (off & (sizeof(uintptr_t) - 1)) == 0;
    for (size_t i = 0; i < count; i++) {
        const uint8_t *elem = (const uint8_t *)s.ptr + i * stride;
        uintptr_t sp = GM_LD(uintptr_t, elem);
        uintptr_t sl = GM_LD(uintptr_t, elem + sizeof(uintptr_t));
        if (sl == 0) continue;
        uint64_t sc = (aux != NULL && aligned)
                    ? __atomic_load_n(&aux[(off + i * stride) / sizeof(uintptr_t)], __ATOMIC_RELAXED) : 0;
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
    uint8_t *raw = (uint8_t *)malloc((size > 0 ? size : 1) + align + sizeof(void *));
    if (raw == NULL) return (gm_sptr){0, 0};
    uintptr_t a = ((uintptr_t)raw + sizeof(void *) + (align - 1)) & ~(uintptr_t)(align - 1);
    uint64_t h = gm_safe_cap_new(a, size, GM_CAP_HEAP, (uint64_t)(uintptr_t)raw);
    return (gm_sptr){a, h};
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
    uint64_t gf = __atomic_load_n(&c->gen_flags, __ATOMIC_ACQUIRE);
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
    uint64_t next = (gf & ~(uint64_t)GM_CAP_LIVE) | (uint64_t)GM_CAP_FREED;
    if (!__atomic_compare_exchange_n(&c->gen_flags, &gf, next, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) {
        char msg[160];
        snprintf(msg, sizeof msg, "safe memory error: double free of heap block 0x%llx",
                 (unsigned long long)p.ptr);
        gm_trap(msg, file, line, col);
    }
    __atomic_store_n(&c->r_size, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&c->w_size, 0, __ATOMIC_RELEASE);
    void *raw = (void *)(uintptr_t)c->extra;
    c->extra = 0;
    uint64_t *aux = __atomic_exchange_n(&c->aux, NULL, __ATOMIC_ACQ_REL);
    size_t qsz = c->orig_size + (aux ? (c->orig_size / sizeof(uintptr_t) + 1) * sizeof(uint64_t) : 0);
    gm_safe_recycle_cap(idx, raw, aux, qsz);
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
#endif /* GM_FREESTANDING */

#endif /* GM_SAFE */
