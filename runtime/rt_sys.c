/* ---- ambient effects ---------------------------------------------------------- */

#ifdef GM_FREESTANDING
/* No ambient handlers exist on a freestanding target (spec 3.7.1), so the generated code's
 * branches for them never run; these keep it compilable. */
GM_API void gm_write_out(const uint8_t *p, size_t len) { (void)p; (void)len; __builtin_trap(); }
GM_API void gm_write_err(const uint8_t *p, size_t len) { (void)p; (void)len; __builtin_trap(); }
GM_API void gm_flush(void) {}
#ifdef GM_SAFE
GM_API gm_sptr gm_args(size_t *count) { *count = 0; return GM_SPTR_NULL; }
GM_API bool gm_env_var(const uint8_t *name, size_t len, gm_sptr *value, size_t *value_len) {
    (void)name; (void)len; (void)value; (void)value_len;
    return false;
}
#else
GM_API const void *gm_args(size_t *count) { *count = 0; return NULL; }
GM_API bool gm_env_var(const uint8_t *name, size_t len, const uint8_t **value, size_t *value_len) {
    (void)name; (void)len; (void)value; (void)value_len;
    return false;
}
#endif
#else

/* The first failure to write the standard output or error (an errno value; a closed pipe is
 * not one: its reader has gone away), which makes the process end with status 1. */
static int gm_out_errno, gm_err_errno;

static void gm_note_failure(int *slot, int e) {
    if (e != EPIPE && *slot == 0) *slot = e != 0 ? e : EIO;
}

GM_API void gm_write_out(const uint8_t *p, size_t len) {
    if (len > 0 && fwrite(p, 1, len, stdout) != len) gm_note_failure(&gm_out_errno, errno);
}

GM_API void gm_write_err(const uint8_t *p, size_t len) {
    if (len > 0 && fwrite(p, 1, len, stderr) != len) gm_note_failure(&gm_err_errno, errno);
    if (fflush(stderr) != 0) gm_note_failure(&gm_err_errno, errno);
}

GM_API void gm_flush(void) {
    if (fflush(stdout) != 0) gm_note_failure(&gm_out_errno, errno);
}

/* The exit status of a program whose entry returned `status`: 1 if writing the standard output
 * or error failed, after flushing what is buffered, and saying so. */
static int gm_finish_main(int status) {
    gm_flush();
    if (gm_out_errno != 0) {
        fprintf(stderr, "gamma: cannot write the standard output: %s\n", strerror(gm_out_errno));
        if (status == 0) status = 1;
    }
    if (gm_err_errno != 0 && status == 0) status = 1;
    fflush(stderr);
    return status;
}

/* ---- statement coverage (`gamma test --coverage`) ------------------------------- */

GM_API uint32_t *gm_cover_counts;
static uint32_t gm_cover_n;
static const char *gm_cover_path;

/* Writes the counters to `gm_cover_path`, as decimal numbers one per line: the test runner
 * adds up those of every test it runs. */
static void gm_cover_dump(void) {
    FILE *f = fopen(gm_cover_path, "w");
    if (f == NULL) return;
    for (uint32_t i = 0; i < gm_cover_n; i++)
        fprintf(f, "%u\n", (unsigned)__atomic_load_n(&gm_cover_counts[i], __ATOMIC_RELAXED));
    fclose(f);
}

GM_API void gm_cover_init(uint32_t n, const char *path) {
    if (path == NULL) return;
    gm_cover_path = path;
    gm_cover_counts = (uint32_t *)calloc(n > 0 ? n : 1, sizeof(uint32_t));
    if (gm_cover_counts == NULL) return;
    gm_cover_n = n;
    /* Also when a trap ends the program, which exits through `exit`. */
    atexit(gm_cover_dump);
}

typedef struct { const uint8_t *ptr; uintptr_t len; } gm_rt_str;

#ifdef _WIN32
static char *gm_utf8_arg(const wchar_t *w, size_t *len) {
    int wn = (int)wcslen(w);
    int n = wn ? WideCharToMultiByte(CP_UTF8, 0, w, wn, NULL, 0, NULL, NULL) : 0;
    char *s = (char *)malloc((size_t)n + 1);
    if (s == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (n) WideCharToMultiByte(CP_UTF8, 0, w, wn, s, n, NULL, NULL);
    s[n] = 0;
    *len = (size_t)n;
    return s;
}
#endif
static gm_rt_str *gm_rt_args;
static size_t gm_rt_argc;
#ifdef GM_SAFE
static uint64_t gm_rt_args_cap;
#endif

GM_API long gm_test_index(int argc, char **argv) {
    if (argc < 2) {
        fputs("usage: test-binary INDEX\n", stderr);
        return -1;
    }
    return strtol(argv[1], NULL, 10);
}

GM_API void gm_set_args(int argc, char **argv) {
    if (gm_rt_args != NULL || argc <= 0) return;
#ifdef _WIN32
    /* The arguments as UTF-8, from the command line (argv is in the ANSI code page). */
    int wc = 0;
    wchar_t **wv = CommandLineToArgvW(GetCommandLineW(), &wc);
    if (wv != NULL && wc > 0) {
        if (wc > argc) wc = argc;
        gm_rt_args = (gm_rt_str *)malloc((size_t)wc * sizeof(gm_rt_str));
        if (gm_rt_args == NULL) gm_trap("out of memory", NULL, 0, 0);
        for (int i = 0; i < wc; i++) {
            size_t len;
            gm_rt_args[i].ptr = (const uint8_t *)gm_utf8_arg(wv[i], &len);
            gm_rt_args[i].len = len;
        }
        gm_rt_argc = (size_t)wc;
        LocalFree(wv);
        return;
    }
#endif
    gm_rt_args = (gm_rt_str *)malloc((size_t)argc * sizeof(gm_rt_str));
    if (gm_rt_args == NULL) gm_trap("out of memory", NULL, 0, 0);
    for (int i = 0; i < argc; i++) {
        gm_rt_args[i].ptr = (const uint8_t *)argv[i];
        gm_rt_args[i].len = strlen(argv[i]);
    }
    gm_rt_argc = (size_t)argc;
}

#ifdef GM_SAFE
GM_API gm_sptr gm_args(size_t *count) {
    *count = gm_rt_argc;
    if (gm_rt_argc == 0 || gm_rt_args == NULL) return GM_SPTR_NULL;
    uint64_t h = __atomic_load_n(&gm_rt_args_cap, __ATOMIC_ACQUIRE);
    while (h == 0 || h == 1) {
        if (h == 0) {
            uint64_t expected = 0;
            if (__atomic_compare_exchange_n(&gm_rt_args_cap, &expected, 1ULL, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
                uint64_t nh = gm_safe_cap_new((uintptr_t)gm_rt_args, gm_rt_argc * sizeof(gm_rt_str),
                                              GM_CAP_STATIC | GM_CAP_READONLY, 0);
                gm_cap *c = &gm_safe_chunks[(uint32_t)(nh & GM_CAP_IDX_MASK) >> GM_CAP_CHUNK_BITS]
                                           [(uint32_t)(nh & GM_CAP_IDX_MASK) & GM_CAP_CHUNK_MASK];
                uint64_t *aux = gm_safe_ensure_aux(c);
                for (size_t i = 0; i < gm_rt_argc; i++) {
                    uint64_t sh = gm_safe_cap_new((uintptr_t)gm_rt_args[i].ptr, gm_rt_args[i].len + 1,
                                                  GM_CAP_STATIC | GM_CAP_READONLY, 0);
                    aux[i * 2] = sh;
                }
                __atomic_store_n(&gm_rt_args_cap, nh, __ATOMIC_RELEASE);
                h = nh;
                break;
            }
        }
        h = __atomic_load_n(&gm_rt_args_cap, __ATOMIC_ACQUIRE);
    }
    return (gm_sptr){(uintptr_t)gm_rt_args, h};
}

GM_API bool gm_env_var(const uint8_t *name, size_t len, gm_sptr *value, size_t *value_len) {
    const uint8_t *raw = NULL;
    size_t vl = 0;
#ifdef _WIN32
    if (len > 0x7fffffff || (len > 0 && memchr(name, 0, len) != NULL)) return false;
    int wn = len ? MultiByteToWideChar(CP_UTF8, 0, (const char *)name, (int)len, NULL, 0) : 0;
    wchar_t *wk = (wchar_t *)malloc(((size_t)wn + 1) * sizeof(wchar_t));
    if (wk == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (wn) MultiByteToWideChar(CP_UTF8, 0, (const char *)name, (int)len, wk, wn);
    wk[wn] = 0;
    DWORD need = GetEnvironmentVariableW(wk, NULL, 0);
    if (need == 0) { free(wk); return false; }
    wchar_t *wv = (wchar_t *)malloc((size_t)need * sizeof(wchar_t));
    if (wv == NULL) gm_trap("out of memory", NULL, 0, 0);
    DWORD got = GetEnvironmentVariableW(wk, wv, need);
    free(wk);
    if (got >= need) { free(wv); return false; }
    raw = (const uint8_t *)gm_utf8_arg(wv, &vl);
    free(wv);
#else
    char *key = (char *)malloc(len + 1);
    if (key == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (len > 0) memcpy(key, name, len);
    key[len] = '\0';
    const char *v = getenv(key);
    free(key);
    if (v == NULL) return false;
    raw = (const uint8_t *)v;
    vl = strlen(v);
#endif
    uint64_t h = gm_safe_cap_new((uintptr_t)raw, vl + 1, GM_CAP_STATIC | GM_CAP_READONLY, 0);
    *value = (gm_sptr){(uintptr_t)raw, h};
    *value_len = vl;
    return true;
}
#else
GM_API const void *gm_args(size_t *count) {
    *count = gm_rt_argc;
    return gm_rt_args;
}

GM_API bool gm_env_var(const uint8_t *name, size_t len, const uint8_t **value, size_t *value_len) {
#ifdef _WIN32
    if (len > 0x7fffffff || (len > 0 && memchr(name, 0, len) != NULL)) return false;
    int wn = len ? MultiByteToWideChar(CP_UTF8, 0, (const char *)name, (int)len, NULL, 0) : 0;
    wchar_t *wk = (wchar_t *)malloc(((size_t)wn + 1) * sizeof(wchar_t));
    if (wk == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (wn) MultiByteToWideChar(CP_UTF8, 0, (const char *)name, (int)len, wk, wn);
    wk[wn] = 0;
    DWORD need = GetEnvironmentVariableW(wk, NULL, 0);
    if (need == 0) {
        free(wk);
        return false;
    }
    wchar_t *wv = (wchar_t *)malloc((size_t)need * sizeof(wchar_t));
    if (wv == NULL) gm_trap("out of memory", NULL, 0, 0);
    DWORD got = GetEnvironmentVariableW(wk, wv, need);
    free(wk);
    if (got >= need) {
        free(wv);
        return false;
    }
    size_t vl;
    *value = (const uint8_t *)gm_utf8_arg(wv, &vl);   /* lives for the rest of the process */
    *value_len = vl;
    free(wv);
    return true;
#else
    char *key = (char *)malloc(len + 1);
    if (key == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (len > 0) memcpy(key, name, len);
    key[len] = '\0';
    const char *v = getenv(key);
    free(key);
    if (v == NULL) return false;
    *value = (const uint8_t *)v;
    *value_len = strlen(v);
    return true;
#endif
}
#endif

/* Ends the process with `code` after flushing buffered output (`Env.exit` on a thread, once its
 * body has unwound). */
GM_API void gm_env_exit(uint8_t code) {
    gm_flush();
    fflush(stderr);
    exit(code);
}

/* ---- system services ---------------------------------------------------------------- */

GM_API int64_t gm_io_error(int err) {
    switch (err) {
    case ENOENT: return -1;
    case EACCES: case EPERM: return -2;
    case EEXIST: return -3;
    case EAGAIN: return -4;
    case EINTR: return -5;
    case EPIPE: return -6;
    case ECONNRESET: return -7;
    case EINVAL: return -8;
    case ENOSPC: return -10;
    case ECONNREFUSED: return -11;
    case ETIMEDOUT: return -12;
    case ENOSYS: case ENOTSUP: return -13;
    default: return -1000 - (int64_t)err;
    }
}

/* Tables of the live objects that the system services hand out (directories, child
 * processes, threads). A handle is the slot index plus one in the low 32 bits and the
 * slot's generation in the next 31, so it is positive, and a handle that has been closed
 * never names a newer object that took over its slot. The caller holds the runtime lock,
 * except in gm_table_add. */
typedef struct {
    void **item;
    uint32_t *gen;   /* per slot; advanced when the slot is vacated */
    size_t n;
} gm_table;

/* Puts p in the lowest free slot and returns its handle; 0 if memory is exhausted. */
static inline int64_t gm_table_add(gm_table *t, void *p) {
    gm_rt_acquire();
    size_t i = 0;
    while (i < t->n && t->item[i] != NULL) i++;
    if (i == t->n) {
        size_t m = t->n * 2 + 4;
        void **it = (void **)realloc(t->item, sizeof(void *) * m);
        if (it != NULL) t->item = it;
        uint32_t *g = (uint32_t *)realloc(t->gen, sizeof(uint32_t) * m);
        if (g != NULL) t->gen = g;
        if (it == NULL || g == NULL) {
            gm_rt_release();
            return 0;
        }
        memset(t->item + t->n, 0, sizeof(void *) * (m - t->n));
        memset(t->gen + t->n, 0, sizeof(uint32_t) * (m - t->n));
        t->n = m;
    }
    t->item[i] = p;
    int64_t h = (int64_t)(i + 1) + ((int64_t)t->gen[i] << 32);
    gm_rt_release();
    return h;
}

/* The object that handle h names, or NULL if h is not the handle of a live object. */
static inline void *gm_table_get(const gm_table *t, int64_t h) {
    uint64_t i = (uint64_t)h & 0xffffffffu;
    if (h < 1 || i < 1 || i > t->n || t->gen[i - 1] != (uint32_t)((uint64_t)h >> 32)) return NULL;
    return t->item[i - 1];
}

/* Removes the object that handle h names and returns it (NULL if there is none); the
 * handle is invalid from now on. */
static inline void *gm_table_take(gm_table *t, int64_t h) {
    void *p = gm_table_get(t, h);
    if (p != NULL) {
        size_t i = (size_t)((uint64_t)h & 0xffffffffu) - 1;
        t->item[i] = NULL;
        t->gen[i] = (t->gen[i] + 1) & 0x7fffffffu;
    }
    return p;
}


/* A NUL-terminated copy of a path (freed by the caller), or NULL if it contains a NUL. */
static char *gm_path(const void *p, size_t n) {
    if (n > 0 && memchr(p, 0, n) != NULL) return NULL;
    char *s = (char *)malloc(n + 1);
    if (s == NULL) gm_trap("out of memory", NULL, 0, 0);
    memcpy(s, p, n);
    s[n] = 0;
    return s;
}

#define GM_RET_ERR(cond) ((cond) ? gm_io_error(errno) : 0)

#endif /* GM_FREESTANDING */
