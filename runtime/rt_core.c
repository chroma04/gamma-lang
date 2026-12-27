/* The runtime of programs compiled by the Gamma C back end: implementations of the
 * declarations in gm_rt.h. The compiler puts gm_rt.h before this file (and the generated
 * code after it, unless GM_RT_SEPARATE is defined), so this file includes nothing itself.
 *
 * Observable behavior (trap output, value display, heap diagnostics) mirrors the reference
 * interpreter byte for byte.
 */

/* Definitions of the variables declared in gm_rt.h (gm_checks is the generated code's). */
GM_API GM_TLS_VAR(gm_bt *, gm_bt_top);
#if defined(GM_FREESTANDING) || defined(GM_WASI)
/* One thread of execution: nothing to lock. */
GM_API void gm_rt_acquire(void) {}
GM_API void gm_rt_release(void) {}
#elif defined(_WIN32)
static SRWLOCK gm_rt_lock = SRWLOCK_INIT;
GM_API void gm_rt_acquire(void) { AcquireSRWLockExclusive(&gm_rt_lock); }
GM_API void gm_rt_release(void) { ReleaseSRWLockExclusive(&gm_rt_lock); }
#else
static pthread_mutex_t gm_rt_lock = PTHREAD_MUTEX_INITIALIZER;
GM_API void gm_rt_acquire(void) { pthread_mutex_lock(&gm_rt_lock); }
GM_API void gm_rt_release(void) { pthread_mutex_unlock(&gm_rt_lock); }
#endif
GM_API int gm_debug = 1;
GM_API void *(*volatile gm_poison)(void *, int, size_t) = memset;
GM_API GM_TLS_VAR(gm_unwind, gm_unw);
GM_API GM_TLS_VAR(gm_fiber *, gm_cur_fiber);
GM_API GM_TLS_VAR(uintptr_t, gm_stack_limit);
GM_API GM_TLS uintptr_t gm_thread_stack_limit;
GM_API uintptr_t gm_stack_position(void) {
#ifdef __wasm__
    /* WebAssembly keeps addressed locals on the stack in linear memory, which is the one
       that runs out. */
    volatile char here = 0;
    return (uintptr_t)&here;
#else
    return (uintptr_t)__builtin_frame_address(0);
#endif
}
GM_API uint32_t gm_frame_scale(void) {
#ifdef GM_ASAN
    return 4;
#else
    return 1;
#endif
}

/* ---- traps ---------------------------------------------------------------- */

/* Set while a stack overflow is reported: the report then ends the process without the
 * C library's exit processing, which needs stack the overflowed thread may not have. */
static GM_TLS int gm_overflowing;

/* ---- freestanding support (GM_FREESTANDING) ------------------------------------------------
 *
 * Without a C library the runtime formats numbers itself (gm_snprintf, which understands only
 * the conversions the runtime and the generated code use) and takes the memory of its
 * temporary buffers from a small static arena: formatting needs scratch space, and a
 * freestanding program owns no allocator. The arena is emptied whenever no buffer is live. */
#ifdef GM_FREESTANDING

#ifndef GM_SCRATCH_SIZE
#define GM_SCRATCH_SIZE 16384
#endif
static uint8_t gm_scratch[GM_SCRATCH_SIZE] __attribute__((aligned(16)));
static size_t gm_scratch_top, gm_scratch_live;

/* A buffer of `cap` bytes holding the `oldcap` bytes at `old` (NULL: none). */
static uint8_t *gm_scratch_grow(uint8_t *old, size_t oldcap, size_t cap) {
    size_t base;
    if (old != NULL && old + oldcap == gm_scratch + gm_scratch_top) {
        base = (size_t)(old - gm_scratch); /* the newest buffer grows in place */
    } else {
        base = (gm_scratch_top + 15) & ~(size_t)15;
    }
    if (base > GM_SCRATCH_SIZE || cap > GM_SCRATCH_SIZE - base) {
        gm_trap("out of memory (formatting buffer)", NULL, 0, 0);
    }
    if (old == NULL) gm_scratch_live++;
    gm_scratch_top = base + cap;
    if (old != NULL && gm_scratch + base != old) memcpy(gm_scratch + base, old, oldcap);
    return gm_scratch + base;
}

static void gm_scratch_release(uint8_t *p, size_t cap) {
    if (p == NULL) return;
    if (p + cap == gm_scratch + gm_scratch_top) gm_scratch_top = (size_t)(p - gm_scratch);
    if (--gm_scratch_live == 0) gm_scratch_top = 0;
}

typedef struct { char *dst; size_t cap, len; } gm_sink;

static void gm_sink_put(gm_sink *s, char c) {
    if (s->len + 1 < s->cap) s->dst[s->len] = c;
    s->len++;
}

static void gm_sink_unsigned(gm_sink *s, unsigned long long v, unsigned base, int min_digits) {
    char tmp[24];
    int n = 0;
    while (v != 0 || n < min_digits) {
        unsigned d = (unsigned)(v % base);
        tmp[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
        v /= base;
    }
    while (n > 0) gm_sink_put(s, tmp[--n]);
}

/* The decimal digits of the finite number a >= 0, exactly: *pt is the decimal point's place, so
 * that a is 0.D * 10^pt for the returned digit string D (no leading zeros; empty for 0). The
 * number is m * 2^e2: m * 2^e2 when e2 >= 0, else m * 5^-e2 / 10^-e2. */
#define GM_BIG_LIMBS 90
#define GM_DIGITS_MAX (GM_BIG_LIMBS * 9)
static size_t gm_exact_digits(double a, char *digits, int *pt) {
    uint64_t bits;
    memcpy(&bits, &a, 8);
    int ex = (int)((bits >> 52) & 0x7ff);
    uint64_t m = bits & (((uint64_t)1 << 52) - 1);
    int e2;
    if (ex == 0) {
        e2 = -1074;
    } else {
        m |= (uint64_t)1 << 52;
        e2 = ex - 1075;
    }
    if (m == 0) {
        *pt = 0;
        return 0;
    }
    uint32_t limb[GM_BIG_LIMBS]; /* base 10^9, least significant first */
    size_t n = 0;
    for (uint64_t v = m; v != 0; v /= 1000000000u) limb[n++] = (uint32_t)(v % 1000000000u);
    unsigned factor = e2 >= 0 ? 2 : 5;
    int times = e2 >= 0 ? e2 : -e2;
    for (int i = 0; i < times; i++) {
        uint64_t carry = 0;
        for (size_t k = 0; k < n; k++) {
            uint64_t v = (uint64_t)limb[k] * factor + carry;
            limb[k] = (uint32_t)(v % 1000000000u);
            carry = v / 1000000000u;
        }
        if (carry != 0) limb[n++] = (uint32_t)carry;
    }
    size_t len = 0;
    for (size_t k = n; k > 0; k--) {
        uint32_t v = limb[k - 1];
        char tmp[9];
        for (int j = 8; j >= 0; j--) {
            tmp[j] = (char)('0' + v % 10);
            v /= 10;
        }
        for (int j = 0; j < 9; j++) {
            if (len == 0 && tmp[j] == '0') continue;
            digits[len++] = tmp[j];
        }
    }
    *pt = (int)len - (e2 >= 0 ? 0 : -e2);
    return len;
}

/* Rounds the digit string d[0..len) to its first `keep` digits (half to even, on the exact
 * value); *nd is the number of digits left. Returns whether the rounding carried out of the
 * first digit (the digits are then all zeros, and the result is 1 followed by them). */
static bool gm_round_digits(char *d, size_t len, long keep, size_t *nd) {
    if ((size_t)keep >= len) {
        *nd = len;
        return false;
    }
    *nd = (size_t)keep;
    bool up = false;
    if (d[keep] > '5') {
        up = true;
    } else if (d[keep] == '5') {
        bool rest = false;
        for (size_t i = (size_t)keep + 1; i < len; i++) rest |= d[i] != '0';
        up = rest || (keep > 0 && ((d[keep - 1] - '0') & 1));
    }
    if (!up) return false;
    long i = keep - 1;
    while (i >= 0 && d[i] == '9') d[i--] = '0';
    if (i >= 0) {
        d[i]++;
        return false;
    }
    return true;
}

/* printf's %.*f and %.*e (kind 'f' or 'e') of a >= 0. */
static void gm_sink_float(gm_sink *s, char kind, int prec, double a) {
    static char d[GM_DIGITS_MAX + 4];
    int pt;
    size_t nd, len = gm_exact_digits(a, d, &pt);
    if (prec < 0) prec = 6;
    if (kind == 'f') {
        long keep = (long)pt + prec;
        if (keep < 0) {
            nd = 0;
            pt = 0;
        } else if (gm_round_digits(d, len, keep, &nd)) {
            d[nd] = '0';
            d[0] = '1';
            nd++;
            pt++;
        }
        if (pt <= 0) gm_sink_put(s, '0');
        for (long i = 0; i < pt; i++) gm_sink_put(s, (size_t)i < nd ? d[i] : '0');
        if (prec > 0) {
            gm_sink_put(s, '.');
            for (long i = 0; i < prec; i++) {
                long q = (long)pt + i;
                gm_sink_put(s, q >= 0 && (size_t)q < nd ? d[q] : '0');
            }
        }
        return;
    }
    long keep = (long)prec + 1;
    int x = len == 0 ? 0 : pt - 1;
    nd = len;
    if (len != 0 && gm_round_digits(d, len, keep, &nd)) {
        d[nd] = '0';
        d[0] = '1';
        nd++;
        x++;
    }
    if (len == 0) nd = 0;
    gm_sink_put(s, nd > 0 ? d[0] : '0');
    if (prec > 0) {
        gm_sink_put(s, '.');
        for (long i = 1; i < keep; i++) gm_sink_put(s, (size_t)i < nd ? d[i] : '0');
    }
    gm_sink_put(s, 'e');
    gm_sink_put(s, x < 0 ? '-' : '+');
    gm_sink_unsigned(s, (unsigned long long)(x < 0 ? -x : x), 10, 2);
}

static int gm_snprintf(char *dst, size_t cap, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    gm_sink s = {dst, cap, 0};
    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            gm_sink_put(&s, *fmt);
            continue;
        }
        fmt++;
        int prec = -1, ll = 0;
        if (fmt[0] == '.' && fmt[1] == '*') {
            prec = va_arg(ap, int);
            fmt += 2;
        }
        while (*fmt == 'l') {
            ll++;
            fmt++;
        }
        switch (*fmt) {
        case 's': {
            const char *p = va_arg(ap, const char *);
            while (*p) gm_sink_put(&s, *p++);
            break;
        }
        case 'u':
        case 'x': {
            unsigned long long v = ll ? va_arg(ap, unsigned long long) : va_arg(ap, unsigned);
            gm_sink_unsigned(&s, v, *fmt == 'u' ? 10 : 16, 1);
            break;
        }
        case 'd': {
            long long v = ll ? va_arg(ap, long long) : va_arg(ap, int);
            if (v < 0) gm_sink_put(&s, '-');
            gm_sink_unsigned(&s, v < 0 ? 0ull - (unsigned long long)v : (unsigned long long)v, 10, 1);
            break;
        }
        case 'e':
        case 'f': gm_sink_float(&s, *fmt, prec, va_arg(ap, double)); break;
        case '%': gm_sink_put(&s, '%'); break;
        default: break;
        }
    }
    va_end(ap);
    if (cap > 0) dst[s.len < cap ? s.len : cap - 1] = 0;
    return (int)s.len;
}

static int gm_strcmp(const char *a, const char *b) {
    while (*a && *a == *b) a++, b++;
    return (unsigned char)*a - (unsigned char)*b;
}
#define strcmp gm_strcmp
#endif /* GM_FREESTANDING */

#ifdef GM_FREESTANDING
/* A trap calls the program's `#trap_hook` (spec 3.7.1) with the reason and location, or
 * executes the target's trap instruction when there is none. */
#ifdef GM_TRAP_HOOK
static _Noreturn void gm_trap_hook_call(const uint8_t *msg, size_t len, const char *file, uint32_t line, uint32_t col);
#endif
GM_API _Noreturn void gm_trap_bytes(const uint8_t *msg, size_t len, const char *file, uint32_t line, uint32_t col) {
#ifdef GM_TRAP_HOOK
    /* A trap inside the hook cannot call it again. */
    static int in_hook;
    if (!in_hook) {
        in_hook = 1;
        gm_trap_hook_call(msg, len, file, line, col);
    }
#else
    (void)msg; (void)len; (void)file; (void)line; (void)col;
#endif
    __builtin_trap();
}
#else
/* Prints the callers in the backtrace chain; past GM_BT_MAX of them, only the first and
 * last GM_BT_MAX / 2, with a line that does not count the calls in between (the depth that
 * a stack overflow reaches differs between back ends). */
#define GM_BT_MAX 20
static void gm_backtrace(void) {
    size_t n = 0;
    if (gm_bt_top == NULL) return;
    for (gm_bt *b = gm_bt_top->prev; b != NULL; b = b->prev)
        if (b->fn != NULL && b->file != NULL) n++;
    size_t i = 0;
    for (gm_bt *b = gm_bt_top->prev; b != NULL; b = b->prev) {
        if (b->fn == NULL || b->file == NULL) continue;
        if (n <= GM_BT_MAX || i < GM_BT_MAX / 2 || i >= n - GM_BT_MAX / 2)
            fprintf(stderr, "  called from %s:%u:%u in %s\n", b->file, (unsigned)b->line, (unsigned)b->col, b->fn);
        else if (i == GM_BT_MAX / 2)
            fputs("  ... more calls\n", stderr);
        i++;
    }
}

GM_API _Noreturn void gm_trap_bytes(const uint8_t *msg, size_t len, const char *file, uint32_t line, uint32_t col) {
    gm_flush();
    fputs("trap: ", stderr);
    if (len > 0) fwrite(msg, 1, len, stderr);
    fputc('\n', stderr);
    if (file != NULL) {
        fprintf(stderr, "  at %s:%u:%u", file, (unsigned)line, (unsigned)col);
        if (gm_bt_top != NULL && gm_bt_top->fn != NULL) fprintf(stderr, " in %s", gm_bt_top->fn);
        fputc('\n', stderr);
    }
    gm_backtrace();
    fflush(stderr);
    /* The status of a process terminated by `abort` (SIGABRT). */
#ifdef _WIN32
    if (gm_overflowing) TerminateProcess(GetCurrentProcess(), 134);
#endif
#ifdef GM_WASI
    /* WASI has no such status (runtimes refuse those above 125): end as `abort` does there,
     * with WebAssembly's trap, which runtimes report (Wasmtime exits with 134). */
    __builtin_trap();
#endif
#ifdef GM_ASAN
    /* What a trap leaves behind is not a leak, and the sanitizer's leak check at exit would
     * not see the frames of a thread that traps on a fiber's stack: end without it. */
    fflush(NULL);
    _exit(134);
#endif
    exit(134);
}
#endif /* GM_FREESTANDING */

GM_API _Noreturn void gm_trap(const char *msg, const char *file, uint32_t line, uint32_t col) {
    gm_trap_bytes((const uint8_t *)msg, strlen(msg), file, line, col);
}

GM_API _Noreturn void gm_trap_misaligned(uintptr_t addr, unsigned align, const char *file, uint32_t line, uint32_t col) {
    char m[128];
    snprintf(m, sizeof m, "misaligned pointer cast: address 0x%llx is not aligned to %u bytes",
             (unsigned long long)addr, align);
    gm_trap(m, file, line, col);
}

GM_API _Noreturn void gm_trap_index(uint64_t i, uint64_t len, const char *file, uint32_t line, uint32_t col) {
    char m[96];
    snprintf(m, sizeof m, "index %llu out of bounds for length %llu", (unsigned long long)i, (unsigned long long)len);
    gm_trap(m, file, line, col);
}

GM_API _Noreturn void gm_trap_slice(uint64_t lo, uint64_t hi, uint64_t len, const char *file, uint32_t line, uint32_t col) {
    char m[128];
    snprintf(m, sizeof m, "slice bounds %llu..%llu invalid for length %llu", (unsigned long long)lo,
             (unsigned long long)hi, (unsigned long long)len);
    gm_trap(m, file, line, col);
}

GM_API _Noreturn void gm_trap_shift(uint64_t n, const char *ty, const char *file, uint32_t line, uint32_t col) {
    char m[128];
    snprintf(m, sizeof m, "shift amount %llu too large for %s", (unsigned long long)n, ty);
    gm_trap(m, file, line, col);
}

GM_API _Noreturn void gm_trap_lanes(const char *what, uint32_t lanes, uint64_t len, const char *file, uint32_t line,
                                    uint32_t col) {
    char m[96];
    snprintf(m, sizeof m, "vector %s of %u lanes with a slice of %llu elements", what, (unsigned)lanes,
             (unsigned long long)len);
    gm_trap(m, file, line, col);
}

/* ---- growable byte buffer --------------------------------------------------- */

GM_API void gm_buf_push(gm_buf *b, const void *data, size_t len) {
    if (len == 0) return;
    if (len > SIZE_MAX - b->len) gm_trap("out of memory", NULL, 0, 0);
    size_t need = b->len + len;
    if (need > b->cap) {
        size_t cap = b->cap < 64 ? 64 : b->cap;
        while (cap < need) {
            if (cap > SIZE_MAX / 2) {
                cap = need;
                break;
            }
            cap *= 2;
        }
#ifdef GM_FREESTANDING
        uint8_t *p = gm_scratch_grow(b->data, b->cap, cap);
#else
        uint8_t *p = (uint8_t *)realloc(b->data, cap);
        if (p == NULL) gm_trap("out of memory", NULL, 0, 0);
#endif
        b->data = p;
        b->cap = cap;
    }
    memcpy(b->data + b->len, data, len);
    b->len = need;
}

GM_API void gm_buf_free(gm_buf *b) {
#ifdef GM_FREESTANDING
    gm_scratch_release(b->data, b->cap);
#else
    free(b->data);
#endif
    b->data = NULL;
    b->len = b->cap = 0;
}

static void gm_fmt_int(gm_buf *out, const gm_type *t, const uint8_t *p);

/* The storage size of an integer of at most 128 bits. */
static size_t gm_isize(uint32_t bits) { return bits <= 8 ? 1 : bits <= 16 ? 2 : bits <= 32 ? 4 : bits <= 64 ? 8 : 16; }

GM_API _Noreturn void gm_trap_pow(const uint8_t *base, uint32_t bits, bool sgn, uint32_t n, const char *file,
                                  uint32_t line, uint32_t col) {
    gm_buf m = {0};
    gm_buf_push(&m, "integer overflow in `pow` (", 27);
    gm_type t = {0};
    t.kind = GM_K_INT, t.bits = (uint16_t)bits, t.is_signed = sgn, t.size = (uint32_t)gm_isize(bits);
    gm_fmt_int(&m, &t, base);
    char s[16];
    int k = snprintf(s, sizeof s, "^%u)", (unsigned)n);
    gm_buf_push(&m, s, (size_t)k);
    gm_trap_bytes(m.data, m.len, file, line, col);
}

/* ---- 128-bit multiplication with overflow ---------------------------------------- */

/* a * b in two's complement, and in *overflow whether the exact product lies outside the
 * range of __int128. It uses only unsigned 128-bit multiplication and division, which the
 * C compiler's support library has (libgcc's __multi3 and __udivti3). */
static __int128 gm_muloti4(__int128 a, __int128 b, int *overflow) {
    unsigned __int128 ua = a < 0 ? -(unsigned __int128)a : (unsigned __int128)a;
    unsigned __int128 ub = b < 0 ? -(unsigned __int128)b : (unsigned __int128)b;
    unsigned __int128 max = ((unsigned __int128)1 << 127) - 1;
    /* A negative product may reach -2^127, one more than the largest positive one. */
    unsigned __int128 limit = (a < 0) != (b < 0) ? max + 1 : max;
    *overflow = ua != 0 && ub > limit / ua;
    return (__int128)((unsigned __int128)a * (unsigned __int128)b);
}

/* Clang turns __builtin_mul_overflow on __int128 into a call of __muloti4 on most targets
 * other than x86-64, a function of its own support library (compiler-rt) that libgcc, which
 * Linux systems link, does not have. This definition stands in for it; being weak, it gives
 * way to compiler-rt's where that is linked. */
#if defined(__clang__) && defined(__SIZEOF_INT128__) && !defined(__x86_64__) && !defined(__APPLE__) && !defined(_WIN32)
__attribute__((weak, used)) __int128 __muloti4(__int128 a, __int128 b, int *overflow) {
    return gm_muloti4(a, b, overflow);
}
#endif

/* ---- 128-bit support routines of 32-bit targets ------------------------------------------
 *
 * On a 32-bit target clang has `__int128` only with -fforce-enable-int128 (which the driver
 * passes), and the support libraries of such targets (libgcc, compiler-rt) lack the routines
 * that clang calls for 128-bit division and for conversions between 128-bit integers and
 * floating point. These are written with 64-bit arithmetic only, so that they never call
 * themselves, and are defined (weak, so that a library's own definitions win) where they are
 * missing. The host's tests call them directly. */

typedef unsigned __int128 gm_u128;

static int gm_clz128(gm_u128 v) {
    uint64_t hi = (uint64_t)(v >> 64), lo = (uint64_t)v;
    return hi ? __builtin_clzll(hi) : lo ? 64 + __builtin_clzll(lo) : 128;
}

/* n / d, and n % d in *rem; d is not zero. */
__attribute__((unused)) static gm_u128 gm_udivmod128(gm_u128 n, gm_u128 d, gm_u128 *rem) {
    if ((n >> 64) == 0 && (d >> 64) == 0) {
        uint64_t a = (uint64_t)n, b = (uint64_t)d;
        *rem = a % b;
        return a / b;
    }
    if (d > n) {
        *rem = n;
        return 0;
    }
    /* Shift and subtract, from the divisor aligned with the dividend's top bit. */
    int shift = gm_clz128(d) - gm_clz128(n);
    d <<= shift;
    gm_u128 q = 0;
    for (int i = 0; i <= shift; i++) {
        q <<= 1;
        if (n >= d) {
            n -= d;
            q |= 1;
        }
        d >>= 1;
    }
    *rem = n;
    return q;
}

__attribute__((unused)) static __int128 gm_divmod128(__int128 a, __int128 b, __int128 *rem) {
    gm_u128 ua = a < 0 ? -(gm_u128)a : (gm_u128)a;
    gm_u128 ub = b < 0 ? -(gm_u128)b : (gm_u128)b;
    gm_u128 r, q = gm_udivmod128(ua, ub, &r);
    *rem = (__int128)(a < 0 ? -r : r);
    return (__int128)((a < 0) != (b < 0) ? -q : q);
}

/* 2^k as a double, for 0 <= k <= 64. */
static double gm_pow2(int k) { return k == 64 ? 0x1p64 : (double)((uint64_t)1 << k); }

/* v rounded to a double (to nearest, ties to even). The top 64 bits of v are converted with
 * the bits below them folded into the lowest one: that bit lies far below a double's (or a
 * float's) precision, so it only breaks ties, and scaling by a power of two is exact. */
__attribute__((unused)) static double gm_u128_to_f64(gm_u128 v) {
    if ((v >> 64) == 0) return (double)(uint64_t)v;
    int shift = 64 - gm_clz128(v);
    uint64_t top = (uint64_t)(v >> shift) | (uint64_t)((v & (((gm_u128)1 << shift) - 1)) != 0);
    return (double)top * gm_pow2(shift);
}
__attribute__((unused)) static float gm_u128_to_f32(gm_u128 v) {
    if ((v >> 64) == 0) return (float)(uint64_t)v;
    int shift = 64 - gm_clz128(v);
    uint64_t top = (uint64_t)(v >> shift) | (uint64_t)((v & (((gm_u128)1 << shift) - 1)) != 0);
    return (float)top * (float)gm_pow2(shift);
}
__attribute__((unused)) static double gm_i128_to_f64(__int128 v) {
    double r = gm_u128_to_f64(v < 0 ? -(gm_u128)v : (gm_u128)v);
    return v < 0 ? -r : r;
}
__attribute__((unused)) static float gm_i128_to_f32(__int128 v) {
    float r = gm_u128_to_f32(v < 0 ? -(gm_u128)v : (gm_u128)v);
    return v < 0 ? -r : r;
}

/* x truncated toward zero; out of range values saturate and NaN gives 0. */
__attribute__((unused)) static gm_u128 gm_f64_to_u128(double x) {
    if (!(x >= 1.0)) return 0;
    if (x >= 0x1p128) return ~(gm_u128)0;
    if (x < 0x1p64) return (uint64_t)x;
    /* x is a whole number here; both halves are exact. */
    uint64_t hi = (uint64_t)(x * 0x1p-64);
    uint64_t lo = (uint64_t)(x - (double)hi * 0x1p64);
    return ((gm_u128)hi << 64) | lo;
}
__attribute__((unused)) static __int128 gm_f64_to_i128(double x) {
    gm_u128 max = ~(gm_u128)0 >> 1;
    if (x != x) return 0;
    if (x >= 0x1p127) return (__int128)max;
    if (x <= -0x1p127) return -(__int128)max - 1;
    return x < 0 ? (__int128)-gm_f64_to_u128(-x) : (__int128)gm_f64_to_u128(x);
}

#if defined(__clang__) && defined(__SIZEOF_INT128__) && __SIZEOF_POINTER__ == 4 && !defined(__wasm__)
#define GM_RT_LIBCALL __attribute__((weak, visibility("hidden")))
GM_RT_LIBCALL gm_u128 __udivti3(gm_u128 a, gm_u128 b) {
    gm_u128 r;
    return gm_udivmod128(a, b, &r);
}
GM_RT_LIBCALL gm_u128 __umodti3(gm_u128 a, gm_u128 b) {
    gm_u128 r;
    (void)gm_udivmod128(a, b, &r);
    return r;
}
GM_RT_LIBCALL __int128 __divti3(__int128 a, __int128 b) {
    __int128 r;
    return gm_divmod128(a, b, &r);
}
GM_RT_LIBCALL __int128 __modti3(__int128 a, __int128 b) {
    __int128 r;
    (void)gm_divmod128(a, b, &r);
    return r;
}
GM_RT_LIBCALL double __floatuntidf(gm_u128 v) { return gm_u128_to_f64(v); }
GM_RT_LIBCALL float __floatuntisf(gm_u128 v) { return gm_u128_to_f32(v); }
GM_RT_LIBCALL double __floattidf(__int128 v) { return gm_i128_to_f64(v); }
GM_RT_LIBCALL float __floattisf(__int128 v) { return gm_i128_to_f32(v); }
GM_RT_LIBCALL gm_u128 __fixunsdfti(double x) { return gm_f64_to_u128(x); }
GM_RT_LIBCALL gm_u128 __fixunssfti(float x) { return gm_f64_to_u128(x); }
GM_RT_LIBCALL __int128 __fixdfti(double x) { return gm_f64_to_i128(x); }
GM_RT_LIBCALL __int128 __fixsfti(float x) { return gm_f64_to_i128(x); }
#undef GM_RT_LIBCALL
#endif

/* ---- atomics that the machine lacks ------------------------------------------------------
 *
 * A Cortex-M and a 32-bit RISC-V have no instructions for 64-bit atomics (a Cortex-M0, and a
 * RISC-V without the A extension, none but loads and stores at all), so the compiler calls
 * `__atomic_load_8` and its relatives, which bare-metal toolchains do not have. These do the
 * operation with interrupts off and, where the machine can take one, under a lock that keeps
 * other cores out. That needs a privileged mode (machine mode on RISC-V). Weak: firmware whose
 * code runs otherwise defines its own. */
#if defined(GM_FREESTANDING) && defined(__clang__) && \
    ((defined(__arm__) && defined(__ARM_ARCH_PROFILE) && __ARM_ARCH_PROFILE == 'M') || (defined(__riscv) && __riscv_xlen == 32))
#define GM_RT_ATOMIC __attribute__((weak, visibility("hidden"), section(".text.gm_atomic")))
#ifdef __GCC_HAVE_SYNC_COMPARE_AND_SWAP_4
static uint32_t gm_atomic_lock;
#endif
static inline __attribute__((always_inline)) uint32_t gm_atomic_enter(void) {
    uint32_t was;
#ifdef __arm__
    __asm__ volatile("mrs %0, primask\n\tcpsid i" : "=r"(was) : : "memory");
#else
    __asm__ volatile("csrrci %0, mstatus, 8" : "=r"(was) : : "memory");
#endif
#ifdef __GCC_HAVE_SYNC_COMPARE_AND_SWAP_4
    while (__atomic_exchange_n(&gm_atomic_lock, 1u, __ATOMIC_SEQ_CST) != 0) {}
#endif
    return was;
}
static inline __attribute__((always_inline)) void gm_atomic_leave(uint32_t was) {
#ifdef __GCC_HAVE_SYNC_COMPARE_AND_SWAP_4
    __atomic_store_n(&gm_atomic_lock, 0u, __ATOMIC_SEQ_CST);
#endif
#ifdef __arm__
    __asm__ volatile("msr primask, %0" : : "r"(was) : "memory");
#else
    __asm__ volatile("csrs mstatus, %0" : : "r"(was & 8u) : "memory");
#endif
}
#define GM_ATOMIC_RMW(name, N, T, e) \
    GM_RT_ATOMIC T __atomic_##name##_##N(volatile void *p, T v, int order) { \
        (void)order; \
        uint32_t was = gm_atomic_enter(); \
        T old = *(volatile T *)p; \
        *(volatile T *)p = (T)(e); \
        gm_atomic_leave(was); \
        return old; \
    }
#define GM_ATOMICS(N, T) \
    GM_RT_ATOMIC T __atomic_load_##N(const volatile void *p, int order) { \
        (void)order; \
        uint32_t was = gm_atomic_enter(); \
        T v = *(const volatile T *)p; \
        gm_atomic_leave(was); \
        return v; \
    } \
    GM_RT_ATOMIC void __atomic_store_##N(volatile void *p, T v, int order) { \
        (void)order; \
        uint32_t was = gm_atomic_enter(); \
        *(volatile T *)p = v; \
        gm_atomic_leave(was); \
    } \
    GM_RT_ATOMIC bool __atomic_compare_exchange_##N(volatile void *p, void *expected, T v, int success, int failure) { \
        (void)success; (void)failure; \
        T want = *(T *)expected; \
        uint32_t was = gm_atomic_enter(); \
        T old = *(volatile T *)p; \
        if (old == want) *(volatile T *)p = v; \
        gm_atomic_leave(was); \
        if (old == want) return true; \
        *(T *)expected = old; \
        return false; \
    } \
    GM_ATOMIC_RMW(exchange, N, T, v) \
    GM_ATOMIC_RMW(fetch_add, N, T, old + v) \
    GM_ATOMIC_RMW(fetch_sub, N, T, old - v) \
    GM_ATOMIC_RMW(fetch_and, N, T, old & v) \
    GM_ATOMIC_RMW(fetch_or, N, T, old | v) \
    GM_ATOMIC_RMW(fetch_xor, N, T, old ^ v)
GM_ATOMICS(8, uint64_t)
#ifndef __GCC_HAVE_SYNC_COMPARE_AND_SWAP_4
GM_ATOMICS(1, uint8_t)
GM_ATOMICS(2, uint16_t)
GM_ATOMICS(4, uint32_t)
#endif
#undef GM_ATOMICS
#undef GM_ATOMIC_RMW
#undef GM_RT_ATOMIC
#endif
