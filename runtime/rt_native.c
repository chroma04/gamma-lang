/* What programs translated by the native back end (compiler/native/) need of the runtime
 * besides gm_rt.c, which this file is compiled after: operations that take too many
 * instructions to write out at each use, and the start and the end of the program. The
 * functions share the prefix of `gm_nt_main`.
 *
 * The generated code knows the layouts of the structs below; these assertions are what
 * holds the two together. The constants are in compiler/native/layout.gm, and the tables are
 * made in lower_with.gm (`sink_site`, `spec_sym`, `template_sym`), lower_type.gm (`desc`) and
 * lower_main.gm. */

/* A number for pointers of 64 bits, and one for those of 32. */
#define GM_NT_SIZE(at64, at32) (sizeof(void *) == 8 ? (at64) : (at32))
#define GM_NT_AT(type, field, at64, at32) _Static_assert(offsetof(type, field) == GM_NT_SIZE(at64, at32), #type "." #field)

GM_NT_AT(gm_unwind, kind, 0, 0);
GM_NT_AT(gm_unwind, frame, 8, 4);
GM_NT_AT(gm_unwind, label, 16, 8);
GM_NT_AT(gm_unwind, is_err, 20, 12);
GM_NT_AT(gm_unwind, code, 21, 13);
GM_NT_AT(gm_frame, up, 0, 0);
GM_NT_AT(gm_frame, clause_lit, 8, 4);
GM_NT_AT(gm_node, eff, 0, 0);
GM_NT_AT(gm_node, kind, 4, 4);
GM_NT_AT(gm_node, clauses, 8, 8);
GM_NT_AT(gm_node, env, 16, 12);
GM_NT_AT(gm_node, hctx, 24, 16);
GM_NT_AT(gm_node, with_frame, 32, 20);
GM_NT_AT(gm_node, with_label, 40, 24);
GM_NT_AT(gm_node, result, 48, 28);
GM_NT_AT(gm_node, fw, 56, 32);
GM_NT_AT(gm_node, next, 64, 36);
_Static_assert(sizeof(gm_node) == GM_NT_SIZE(72, 40), "gm_node");
GM_NT_AT(gm_bt, prev, 0, 0);
GM_NT_AT(gm_bt, fn, 8, 4);
GM_NT_AT(gm_bt, file, 16, 8);
GM_NT_AT(gm_bt, line, 24, 12);
GM_NT_AT(gm_bt, col, 28, 16);
GM_NT_AT(gm_with, body_cx, 32, 16);
GM_NT_AT(gm_with, event, 40, 20);
GM_NT_AT(gm_with, event_fiber, 48, 24);
GM_NT_AT(gm_with, next, 56, 28);
_Static_assert(sizeof(gm_unwind) == GM_NT_SIZE(24, 16) && sizeof(gm_frame) == GM_NT_SIZE(16, 8) && sizeof(gm_bt) == GM_NT_SIZE(32, 20), "gm_unwind, gm_frame, gm_bt");
_Static_assert(sizeof(gm_with) == GM_NT_SIZE(64, 32), "gm_with");
GM_NT_AT(gm_fiber, frame, 120, 60);
GM_NT_AT(gm_fiber, env, 128, 64);
GM_NT_AT(gm_fiber, arg, 136, 68);
GM_NT_AT(gm_fiber, fn, 144, 72);
#ifdef GM_SAFE
GM_NT_AT(gm_fiber, cx, 200, 112);
GM_NT_AT(gm_fiber, inst, 208, 116);
_Static_assert(offsetof(gm_sptr, cap) == 8 && sizeof(gm_sptr) == 16, "gm_sptr");
_Static_assert(sizeof(gm_safe_frame_cap) == 16 && offsetof(gm_safe_frame_cap, cap) == 0, "gm_safe_frame_cap");
_Static_assert(sizeof(gm_safe_ffi_frame) == GM_NT_SIZE(464, 304), "gm_safe_ffi_frame");
/* What compiler/native/lower_access.gm reads of a capability. */
GM_NT_AT(gm_cap, gen_flags, 0, 0);
GM_NT_AT(gm_cap, lo, 8, 8);
GM_NT_AT(gm_cap, r_size, 24, 16);
GM_NT_AT(gm_cap, w_size, 32, 20);
GM_NT_AT(gm_cap, aux, 40, 24);
GM_NT_AT(gm_cap, extra, 48, 32);
_Static_assert(sizeof(gm_cap) == GM_NT_SIZE(64, 48) && GM_CAP_IDX_BITS == 28 && GM_CAP_CHUNK_BITS == 14, "the table of capabilities");
_Static_assert(GM_CAP_STACK == 1 << 4 && GM_CAP_TLS == 1 << 6 && GM_CAP_IN_C == 1 << 11, "the flags of capabilities");
_Static_assert(GM_CAP_NO_VIEW == ((1 << 7) | (1 << 8) | (1 << 11) | (1 << 12)), "GM_CAP_NO_VIEW");
_Static_assert(GM_SAFE_FOREIGN_CAP == ((1u << 28) | 1) && GM_CAP_READONLY == 1 << 2 && GM_CAP_FUNC == 1 << 3, "capabilities");
_Static_assert(GM_FFI_PTRS == 1 && GM_FFI_CONST == 2 && GM_FFI_SIZE(1) == 4 && GM_FFI_ALL == ~(size_t)3, "the effects of foreign calls");
#else
GM_NT_AT(gm_fiber, cx, 152, 76);
GM_NT_AT(gm_fiber, inst, 160, 80);
#endif
GM_NT_AT(gm_type, kind, 0, 0);
GM_NT_AT(gm_type, size, 4, 4);
GM_NT_AT(gm_type, align, 8, 8);
GM_NT_AT(gm_type, name, 16, 12);
GM_NT_AT(gm_type, bits, 24, 16);
GM_NT_AT(gm_type, is_signed, 26, 18);
GM_NT_AT(gm_type, elem, 32, 20);
GM_NT_AT(gm_type, err, 40, 24);
GM_NT_AT(gm_type, len, 48, 32);
GM_NT_AT(gm_type, nfields, 56, 40);
GM_NT_AT(gm_type, fields, 64, 44);
GM_NT_AT(gm_type, named, 72, 48);
GM_NT_AT(gm_type, flag_offset, 76, 52);
GM_NT_AT(gm_type, tag_offset, 80, 56);
GM_NT_AT(gm_type, payload_offset, 84, 60);
GM_NT_AT(gm_type, tag_size, 88, 64);
GM_NT_AT(gm_type, tag_signed, 89, 65);
GM_NT_AT(gm_type, nvariants, 92, 68);
GM_NT_AT(gm_type, variants, 96, 72);
GM_NT_AT(gm_field, offset, 8, 4);
GM_NT_AT(gm_field, type, 16, 8);
GM_NT_AT(gm_variant, tag, 8, 8);
GM_NT_AT(gm_variant, payload, 16, 16);
GM_NT_AT(gm_spec, width, 8, 8);
GM_NT_AT(gm_spec, precision, 12, 12);
_Static_assert(sizeof(gm_field) == GM_NT_SIZE(24, 12) && sizeof(gm_variant) == 24 && sizeof(gm_spec) == 16, "tables");
#ifdef GM_SAFE
_Static_assert(sizeof(gm_tmpl_piece) == GM_NT_SIZE(24, 12) && offsetof(gm_tmpl_piece, cap) == GM_NT_SIZE(16, 8), "gm_tmpl_piece");
#else
_Static_assert(sizeof(gm_tmpl_piece) == GM_NT_SIZE(16, 8), "gm_tmpl_piece");
#endif
GM_NT_AT(gm_tmpl, text, 8, 4);
GM_NT_AT(gm_tmpl, arg, 16, 8);
GM_NT_AT(gm_tmpl, fmt, 24, 12);
_Static_assert(GM_K_INT == 0 && GM_K_FLOAT == 1 && GM_K_BOOL == 2 && GM_K_PTR == 3 && GM_K_SLICE == 4 && GM_K_ARRAY == 5 &&
               GM_K_TUPLE == 6 && GM_K_OPTIONAL == 7 && GM_K_RESULT == 8 && GM_K_STRUCT == 9 && GM_K_UNION == 10 &&
               GM_K_OPAQUE == 11 && GM_K_BITS == 12 && GM_NICHE == 0xffffffffu, "gm_kind");
_Static_assert(GM_LIT == 0 && GM_DECL == 1 && GM_NATIVE == 2 && GM_EV_PERFORM == 1 && GM_EV_DONE == 2, "kinds");
_Static_assert(GM_BREAK == 1 && GM_CONTINUE == 2 && GM_RETURN == 3 && GM_EXIT == 4 && GM_RESUME == 5 && GM_CANCEL == 6, "exits");

/* ---- numbers -------------------------------------------------------------------- */

typedef unsigned __int128 gm_u128;
typedef __int128 gm_i128;

static gm_u128 gm_nt_join(uint64_t lo, uint64_t hi) { return (gm_u128)hi << 64 | lo; }

void gm_nt_div128(gm_u128 *out, const gm_u128 *x, const gm_u128 *y, uint64_t sgn, uint64_t rem) {
    if (sgn) {
        gm_i128 a = (gm_i128)*x, b = (gm_i128)*y;
        /* The least number by -1, which the caller checks for where it overflows the type. */
        if (b == -1) *out = rem ? 0 : -*x;
        else *out = (gm_u128)(rem ? a % b : a / b);
    } else {
        *out = rem ? *x % *y : *x / *y;
    }
}

#ifdef __wasm__
/* What WebAssembly has no instructions for. */
uint64_t gm_nt_mulhi_u(uint64_t x, uint64_t y) { return (uint64_t)((gm_u128)x * y >> 64); }
uint64_t gm_nt_mulhi_s(uint64_t x, uint64_t y) { return (uint64_t)((gm_i128)(int64_t)x * (int64_t)y >> 64); }
uint64_t gm_nt_bswap(uint64_t x) { return __builtin_bswap64(x); }
#endif

/* Whether the product does not fit 128 bits; its low bits go to *out. */
uint64_t gm_nt_mul128(gm_u128 *out, const gm_u128 *x, const gm_u128 *y, uint64_t sgn) {
    gm_u128 r;
    if (!sgn) {
        /* (Not into *out at once: that may be *x, which GCC 13 for Windows reads again after.) */
        bool over = __builtin_mul_overflow(*x, *y, &r);
        *out = r;
        return over;
    }
    gm_i128 a = (gm_i128)*x, b = (gm_i128)*y;
    bool neg = (a < 0) != (b < 0);
    gm_u128 ua = a < 0 ? -*x : *x, ub = b < 0 ? -*y : *y;
    bool over = __builtin_mul_overflow(ua, ub, &r);
    gm_u128 most = ((gm_u128)1 << 127) - (neg ? 0 : 1);
    *out = *x * *y;
    return over || r > most;
}

/* x ^ e in `bits` bits. Whether the result does not fit; its low bits go to *out. */
uint64_t gm_nt_pow(gm_u128 *out, uint64_t lo, uint64_t hi, uint64_t e, uint32_t bits, uint32_t sgn) {
    gm_u128 b = gm_nt_join(lo, hi), r = 1;
    bool over = false;
    for (;;) {
        if (e & 1) over |= gm_nt_mul128(&r, &r, &b, sgn) != 0;
        e >>= 1;
        if (!e) break;
        over |= gm_nt_mul128(&b, &b, &b, sgn) != 0;
    }
    *out = r;
    if (bits < 128) {
        gm_u128 k = 128 - bits;
        gm_u128 cut = sgn ? (gm_u128)((gm_i128)(r << k) >> k) : r << k >> k;
        over |= cut != r;
    }
    return over;
}

/* op: 0 leading zeros, 1 trailing zeros, 2 ones, 3 bytes reversed, 4 bits reversed, 5 rotated
 * left by k, 6 rotated right. */
void gm_nt_bits(gm_u128 *out, uint64_t lo, uint64_t hi, uint64_t op, uint64_t bits, uint64_t k) {
    gm_u128 mask = bits == 128 ? ~(gm_u128)0 : ((gm_u128)1 << bits) - 1;
    gm_u128 x = gm_nt_join(lo, hi) & mask, r = 0;
    lo = (uint64_t)x;
    hi = (uint64_t)(x >> 64);
    switch (op) {
    case 0: r = (hi ? __builtin_clzll(hi) : lo ? 64 + __builtin_clzll(lo) : 128) - (128 - bits); break;
    case 1: r = lo ? __builtin_ctzll(lo) : hi ? 64 + __builtin_ctzll(hi) : (int)bits; break;
    case 2: r = __builtin_popcountll(lo) + __builtin_popcountll(hi); break;
    case 3: r = gm_nt_join(__builtin_bswap64(hi), __builtin_bswap64(lo)) >> (128 - bits); break;
    case 4: for (uint64_t i = 0; i < bits; i++) r = r << 1 | (x >> i & 1); break;
    default:
        k %= bits;
        if (op == 6) k = (bits - k) % bits;
        r = k == 0 ? x : (x << k | x >> (bits - k)) & mask;
    }
    *out = r;
}

/* The bits of an f16 as an f64, and the nearest f16 to an f64 (ties to even). */
double gm_nt_f16_get(uint64_t bits) {
    uint32_t e = bits >> 10 & 31, m = bits & 1023;
    double x = e == 0 ? m * 0x1p-24 : e == 31 ? (m ? __builtin_nan("") : __builtin_inf()) : (1024 + m) * __builtin_ldexp(1.0, (int)e - 25);
    return bits >> 15 & 1 ? -x : x;
}

uint64_t gm_nt_f16_set(double x) {
    uint64_t sign = __builtin_signbit(x) ? 0x8000 : 0;
    if (x != x) return sign | 0x7e00;
    x = __builtin_fabs(x);
    if (x >= 65520.0) return sign | 0x7c00;
    if (x < 0x1p-14) return sign | (uint64_t)__builtin_rint(x * 0x1p24);
    int e;
    double f = __builtin_frexp(x, &e);              /* x = f * 2^e, 0.5 <= f < 1 */
    uint64_t m = (uint64_t)__builtin_rint(f * 2048); /* 1024 .. 2048 */
    return sign | (((uint64_t)(e + 13) << 10) + m);
}

double gm_nt_int_f64(uint64_t lo, uint64_t hi, uint64_t sgn) {
    gm_u128 x = gm_nt_join(lo, hi);
    return sgn ? (double)(gm_i128)x : (double)x;
}

float gm_nt_int_f32(uint64_t lo, uint64_t hi, uint64_t sgn) {
    gm_u128 x = gm_nt_join(lo, hi);
    return sgn ? (float)(gm_i128)x : (float)x;
}

/* x as an integer of `bits` bits. mode: 0 towards zero, 1 to the nearest (ties to even), 2 down,
 * 3 up, 4 towards zero and, where it does not fit, the nearest number that does (0 for a NaN).
 * Returns bit 0: it fits; bit 1: and is x. */
uint64_t gm_nt_f64_int(double x, gm_u128 *out, uint64_t mode, uint64_t bits, uint64_t sgn) {
    double r = mode == 1 ? __builtin_rint(x) : mode == 2 ? __builtin_floor(x) : mode == 3 ? __builtin_ceil(x) : __builtin_trunc(x);
    double hi = __builtin_ldexp(1.0, (int)bits - (sgn ? 1 : 0)), lo = sgn ? -hi : 0;
    if (bits == 0) { hi = 1; lo = 0; }
    bool in = r >= lo && r < hi;
    *out = 0;
    if (in) {
        *out = sgn ? (gm_u128)(gm_i128)r : (gm_u128)r;
        return r == x ? 3 : 1;
    }
    if (mode == 4 && x == x && bits != 0) {
        gm_u128 top = (gm_u128)1 << (bits - 1);
        *out = sgn ? (x < 0 ? -top : top - 1) : x < 0 ? 0 : top - 1 + top;
    }
    return 0;
}

double gm_nt_fmin(double x, double y) {
    if (x != x) return y;
    if (y != y) return x;
    if (x == 0 && y == 0) return __builtin_signbit(x) ? x : y;
    return x < y ? x : y;
}

double gm_nt_fmax(double x, double y) {
    if (x != x) return y;
    if (y != y) return x;
    if (x == 0 && y == 0) return __builtin_signbit(x) ? y : x;
    return x > y ? x : y;
}

/* The state of a hash with n bytes mixed in, as little-endian words of eight, the last one of
 * the bytes that are left. */
static inline uint64_t gm_nt_mix(uint64_t h, uint64_t x) {
    gm_u128 m = (gm_u128)(h ^ x) * 0x9E3779B97F4A7C15ULL;
    return (uint64_t)m ^ (uint64_t)(m >> 64);
}

uint64_t gm_nt_mix_bytes(uint64_t h, const uint8_t *p, uint64_t n) {
    for (; n >= 8; p += 8, n -= 8) {
        uint64_t w;
        memcpy(&w, p, 8);
        h = gm_nt_mix(h, w);
    }
    if (n > 0) {
        uint64_t w = 0;
        for (uint64_t i = 0; i < n; i++) w |= (uint64_t)p[i] << (8 * i);
        h = gm_nt_mix(h, w);
    }
    return h;
}

/* ---- Safe builds ------------------------------------------------------------------------ */

#ifdef GM_SAFE

/* The accesses of compiler/native/lower_safe.gm: what gm_rt.h has for them, with the pointer and
 * its capability as two arguments. */
typedef struct {
    const char *file;
    uint32_t line, col;
} gm_nt_site;

#define GM_NT_LOC (s)->file, (s)->line, (s)->col

void gm_nt_check_r(uintptr_t p, uint64_t cap, size_t n, const gm_nt_site *s) { (void)gm_safe_check_r((gm_sptr){p, cap}, n, GM_NT_LOC); }

/* Returns the object if gm_nt_wrote must hear of the write. */
gm_cap *gm_nt_check_w(uintptr_t p, uint64_t cap, size_t n, const gm_nt_site *s) {
    gm_cap *c = gm_safe_check_w((gm_sptr){p, cap}, n, GM_NT_LOC);
    return GM_SAFE_ONCE(c->aux) != NULL || GM_SAFE_IN_C(c) ? c : NULL;
}

/* The n bytes at p, in the object c, are no pointers any more. */
void gm_nt_wrote(gm_cap *c, uintptr_t p, size_t n) {
    if (n == 0) return;
    uint64_t *aux = GM_SAFE_ONCE(c->aux);
    if (aux != NULL) gm_safe_clear_aux(aux, (size_t)(p - c->lo), n);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_stored(c, (size_t)(p - c->lo), n);
}

gm_sptr gm_nt_load_ptr(uintptr_t p, uint64_t cap, const gm_nt_site *s) { return gm_safe_load_ptr((gm_sptr){p, cap}, GM_NT_LOC); }

void gm_nt_store_ptr(uintptr_t p, uint64_t cap, uintptr_t v, uint64_t vcap, const gm_nt_site *s) {
    gm_safe_store_ptr((gm_sptr){p, cap}, (gm_sptr){v, vcap}, GM_NT_LOC);
}

/* The capabilities of a value in flight, one for each of its words, are `dist` bytes past the
 * value. Where a word has 32 bits, that is where their low halves are, and `dist` bytes further
 * the high ones: gm_nt_caps makes the array that the rest of the runtime takes, in `room` if they
 * are few, and gm_nt_split takes it apart. */
#define GM_NT_WORDS(n) (((n) + sizeof(uintptr_t) - 1) / sizeof(uintptr_t))
#define GM_NT_ROOM 32
#if UINTPTR_MAX == 0xffffffffu
static uint64_t *gm_nt_room(uint64_t *room, size_t words) {
    if (words <= GM_NT_ROOM) return room;
    uint64_t *c = GM_LIBC(malloc)(words * sizeof *c);
    if (c == NULL) gm_trap("out of memory", NULL, 0, 0);
    return c;
}
static const uint64_t *gm_nt_caps(uint64_t *room, const void *value, const void *caps, size_t words) {
    const uint32_t *lo = caps, *hi = (const uint32_t *)((uintptr_t)caps + ((uintptr_t)caps - (uintptr_t)value));
    uint64_t *c = gm_nt_room(room, words);
    for (size_t k = 0; k < words; k++) c[k] = (uint64_t)hi[k] << 32 | lo[k];
    return c;
}
static void gm_nt_split(void *value, void *caps, const uint64_t *c, size_t words) {
    uint32_t *lo = caps, *hi = (uint32_t *)((uintptr_t)caps + ((uintptr_t)caps - (uintptr_t)value));
    for (size_t k = 0; k < words; k++) { lo[k] = (uint32_t)c[k]; hi[k] = (uint32_t)(c[k] >> 32); }
}
static void gm_nt_room_free(uint64_t *room, const uint64_t *c) { if (c != room) GM_LIBC(free)((void *)c); }
#else
#define gm_nt_room(room, words) ((void)(room), (void)(words), caps)
#define gm_nt_caps(room, value, caps, words) ((void)(room), (const uint64_t *)(caps))
#define gm_nt_split(value, caps, c, words) ((void)0)
#define gm_nt_room_free(room, c) ((void)(c))
#endif

/* A value of n bytes that may hold pointers. */
void gm_nt_load(uintptr_t p, uint64_t cap, uint8_t *dst, uint64_t *caps, size_t n, const gm_nt_site *s) {
    size_t words = GM_NT_WORDS(n);
    uint64_t room[GM_NT_ROOM], *c = gm_nt_room(room, words);
    gm_safe_load_sb((gm_sptr){p, cap}, dst, c, n, words, GM_NT_LOC);
    gm_nt_split(dst, caps, c, words);
    gm_nt_room_free(room, c);
}

void gm_nt_store(uintptr_t p, uint64_t cap, const uint8_t *src, const uint64_t *caps, size_t n, const gm_nt_site *s) {
    size_t words = GM_NT_WORDS(n);
    uint64_t room[GM_NT_ROOM];
    const uint64_t *c = gm_nt_caps(room, src, caps, words);
    gm_safe_store_sb((gm_sptr){p, cap}, src, c, n, words, GM_NT_LOC);
    gm_nt_room_free(room, c);
}

void gm_nt_set(uintptr_t p, uint64_t cap, uint64_t v, size_t n, const gm_nt_site *s) { gm_safe_memset((gm_sptr){p, cap}, (int)v, n, GM_NT_LOC); }

/* Values in flight whose place in a value is not known before: the capability of the word at a is
 * dist bytes past it. */
#define GM_NT_LOW (sizeof(uintptr_t) - 1)

void gm_nt_flight_clear(uintptr_t a, size_t dist, size_t n) {
    for (uintptr_t w = a & ~GM_NT_LOW; w < a + n; w += sizeof(uintptr_t)) {
        for (size_t k = 1; k <= 8 / sizeof(uintptr_t); k++) *(uintptr_t *)(w + k * dist) = 0;
    }
}

void gm_nt_flight_copy(uintptr_t dst, size_t dist, uintptr_t src, size_t from, size_t n) {
    if (((dst | src) & GM_NT_LOW) != 0) {
        gm_nt_flight_clear(dst, dist, n);
        return;
    }
    size_t full = n & ~GM_NT_LOW;
    for (size_t k = 1; k <= 8 / sizeof(uintptr_t); k++) memmove((void *)(dst + k * dist), (const void *)(src + k * from), full);
    gm_nt_flight_clear(dst + full, dist, n - full);
}

void gm_nt_flight_set(uintptr_t a, size_t dist, uint64_t cap) {
    if ((a & GM_NT_LOW) != 0) {
        gm_nt_flight_clear(a, dist, sizeof(uintptr_t));
        return;
    }
    *(uintptr_t *)(a + dist) = (uintptr_t)cap;
    if (sizeof(uintptr_t) == 4) *(uintptr_t *)(a + 2 * dist) = (uintptr_t)(cap >> 32);
}

/* What Gamma code calls for the function pointer p, whose function must have the signature
 * `hidden`, or if it is marked, `plain`; with the same mark. */
uintptr_t gm_nt_check_fn(uintptr_t p, uint64_t cap, uint64_t hidden, uint64_t plain, const gm_nt_site *s) {
    return (uintptr_t)gm_safe_check_fn((gm_sptr){p, cap}, gm_fn_tagged(p) ? plain : hidden, GM_NT_LOC) | (p & GM_PTR_TAG_BIT);
}

/* The capability of this thread's variable at p, which it uses for the first time; it starts with
 * the n pointers `at`: the offset and the capability of each. */
uint64_t gm_nt_thread_object(void *p, size_t size, uint64_t *handle, const uint64_t (*at)[2], size_t n) {
    uint64_t h = gm_safe_reg_tls(p, size);
    *handle = h;
    if (n > 0) {
        uint64_t *aux = gm_safe_ensure_aux(GM_CAP_AT((uint32_t)(h & GM_CAP_IDX_MASK)));
        for (size_t i = 0; i < n; i++) if (at[i][0] % sizeof(uintptr_t) == 0) aux[at[i][0] / sizeof(uintptr_t)] = at[i][1];
    }
    return h;
}

/* The static objects of the program and the pointers in them. */
typedef struct {
    size_t count;
    const gm_safe_static_desc *objs;
    size_t npointers;
    const struct { uint64_t object, offset, cap; } *pointers;
} gm_nt_objects;

GM_NT_AT(gm_safe_static_desc, addr, 8, 4);
GM_NT_AT(gm_safe_static_desc, size, 16, 8);
GM_NT_AT(gm_safe_static_desc, flags, 24, 12);
GM_NT_AT(gm_safe_static_desc, fn_sig, 32, 16);
GM_NT_AT(gm_safe_static_desc, entry, 40, 24);
_Static_assert(sizeof(gm_safe_static_desc) == GM_NT_SIZE(48, 32), "gm_safe_static_desc");

/* Gives the static objects their capabilities, which are constants in the program: the first
 * ones there are, in this order (`static_cap` in compiler/native/lower_safe.gm). */
static void gm_nt_init_objects(const gm_nt_objects *o) {
    for (size_t i = 0; i < o->count; i++) {
        const gm_safe_static_desc *d = &o->objs[i];
        uint32_t idx = gm_safe_fresh_idx_locked();
        if (idx == 0) gm_safe_table_full();
        gm_safe_free_idx(idx);      /* the next to be taken */
        uint64_t h = gm_safe_cap_new((uintptr_t)d->addr, d->size, d->flags | GM_CAP_STATIC, d->fn_sig);
        if (h != (1ULL << GM_CAP_IDX_BITS | (i + 2))) gm_trap("internal error: the capability of a static object", NULL, 0, 0);
        if (d->entry != NULL) GM_CAP_AT((uint32_t)(h & GM_CAP_IDX_MASK))->entry = (uintptr_t)d->entry;
    }
    for (size_t i = 0; i < o->npointers; i++) {
        size_t at = o->pointers[i].offset;
        if (at % sizeof(uintptr_t) == 0) gm_safe_ensure_aux(GM_CAP_AT(o->pointers[i].object + 2))[at / sizeof(uintptr_t)] = o->pointers[i].cap;
    }
}

/* The value at v, with the capabilities of its first `caps` words (0: it has none), which are
 * `dist` bytes past it, or in `room` (gm_nt_room_free takes the view's `c`). */
static gm_sview gm_nt_view(uint64_t *room, const uint8_t *v, size_t dist, size_t caps) {
    return (gm_sview){v, caps > 0 ? gm_nt_caps(room, v, v + dist, caps) : room, caps};
}

_Noreturn void gm_nt_unwrap(const gm_type *t, const uint8_t *v, const uint64_t *caps, size_t n, const char *file, uint32_t line, uint32_t col) {
    uint64_t room[GM_NT_ROOM];
    gm_trap_unwrap(t, gm_nt_view(room, v, (size_t)((const uint8_t *)caps - v), n), file, line, col);
}

#endif

/* ---- formatted output --------------------------------------------------------------- */

/* Where an `@write` to an operation sends its text. */
typedef struct {
    uint32_t eff, op;
    uint32_t fd;                /* the stream of the runtime's own handler: 1, 2, or 0 for none */
    uint32_t line, col, pad;
    const char *missing;        /* the message if no handler is installed */
    const char *file;
} gm_nt_sink;

GM_NT_AT(gm_nt_sink, missing, 24, 24);
GM_NT_AT(gm_nt_sink, file, 32, 28);

/* What a Gamma function takes a pointer or a number as: in WebAssembly, where a call has a type,
 * always as 64 bits. */
#ifdef __wasm__
typedef uint64_t gm_nt_word;
#else
typedef uintptr_t gm_nt_word;
#endif
#define GM_NT_WORD(p) ((gm_nt_word)(uintptr_t)(p))

#ifdef GM_SAFE

/* A string as Gamma functions take one: by its address, the capabilities of its words after it. */
typedef void (*gm_nt_clause)(gm_nt_word env, gm_nt_word cx, gm_nt_word inst, gm_nt_word text);

#if UINTPTR_MAX == 0xffffffffu
#define GM_NT_TEXT(p, n, cap) {(p), (n), (uintptr_t)(cap), 0, (uintptr_t)((cap) >> 32), 0}
#else
#define GM_NT_TEXT(p, n, cap) {(p), (n), (cap), 0}
#endif

/* These return whether an exit is in progress. */
bool gm_nt_text(gm_node *cx, const gm_nt_sink *s, uintptr_t p, uint64_t cap, size_t n) {
    if (n == 0) return false;
    gm_node *h = gm_find(cx, s->eff);
    if (h == NULL) gm_trap(s->missing, s->file, s->line, s->col);
    if (h->kind == GM_NATIVE) {
        gm_safe_write(s->fd == 1 ? gm_write_out : gm_write_err, (gm_sptr){p, cap}, n, s->file, s->line, s->col);
        return false;
    }
    uintptr_t text[] = GM_NT_TEXT(p, n, cap);
    ((gm_nt_clause)h->clauses[s->op])(GM_NT_WORD(h->env), GM_NT_WORD(h->hctx), GM_NT_WORD(h), GM_NT_WORD(text));
    return gm_unw.kind != GM_NONE;
}

bool gm_nt_text_fn(void *code, void *env, gm_node *cx, uintptr_t p, uint64_t cap, size_t n) {
    if (n == 0) return false;
    uintptr_t text[] = GM_NT_TEXT(p, n, cap);
    if (GM_PTR_TAGGED(code)) ((void (*)(gm_nt_word))GM_PTR_UNTAG(code))(GM_NT_WORD(text));
    else ((gm_nt_clause)code)(GM_NT_WORD(env), GM_NT_WORD(cx), 0, GM_NT_WORD(text));
    return gm_unw.kind != GM_NONE;
}

/* The text of a value is an object of its own while it is written, unless it is a string of the
 * program. */
#define GM_NT_VALUE(send)                                                                    \
    gm_buf b = {0};                                                                          \
    uint8_t scratch[GM_VIEW_SCRATCH];                                                        \
    const void *d;                                                                           \
    size_t n;                                                                                \
    uint64_t cap = 0, room[GM_NT_ROOM];                                                      \
    gm_sview view = gm_nt_view(room, v, (t->size + 7) / 8 * 8, caps);                        \
    if (spec) { gm_format_spec(&b, t, view, spec); d = b.data; n = b.len; }                  \
    else n = gm_format_view(&b, scratch, t, view, &d, &cap);                                 \
    gm_nt_room_free(room, view.c);                                                           \
    gm_safe_frame_cap *mark = gm_safe_stack_top, object;                                     \
    if (cap == 0 && n > 0) cap = gm_safe_stack_push(&object, (void *)d, n);                  \
    bool u = send;                                                                           \
    gm_safe_stack_pop(mark);                                                                 \
    if (b.data) gm_buf_free(&b);                                                             \
    return u

bool gm_nt_value(gm_node *cx, const gm_nt_sink *s, const gm_type *t, const void *v, const gm_spec *spec, size_t caps) {
    GM_NT_VALUE(gm_nt_text(cx, s, (uintptr_t)d, cap, n));
}

bool gm_nt_value_fn(void *code, void *env, gm_node *cx, const gm_type *t, const void *v, const gm_spec *spec, size_t caps) {
    GM_NT_VALUE(gm_nt_text_fn(code, env, cx, (uintptr_t)d, cap, n));
}

typedef struct { const gm_type *type; size_t caps; } gm_nt_arg;

#define GM_NT_TABLE(text_, value_)                                                           \
    for (uint32_t k = 0;; k++) {                                                             \
        const gm_tmpl_piece *x = &t->text[k];                                                \
        if (text_) return true;                                                              \
        if (k == t->n) return false;                                                         \
        uint32_t j = t->arg[k];                                                              \
        if (value_) return true;                                                             \
    }

bool gm_nt_table(gm_node *cx, const gm_nt_sink *s, const gm_tmpl *t, const void *const *vals, const gm_nt_arg *types) {
    GM_NT_TABLE(gm_nt_text(cx, s, (uintptr_t)x->ptr, *x->cap, x->len), gm_nt_value(cx, s, types[j].type, vals[j], t->fmt[k], types[j].caps))
}

bool gm_nt_table_fn(void *code, void *env, gm_node *cx, const gm_tmpl *t, const void *const *vals, const gm_nt_arg *types) {
    GM_NT_TABLE(gm_nt_text_fn(code, env, cx, (uintptr_t)x->ptr, *x->cap, x->len), gm_nt_value_fn(code, env, cx, types[j].type, vals[j], t->fmt[k], types[j].caps))
}

#else

typedef void (*gm_nt_clause)(gm_nt_word env, gm_nt_word cx, gm_nt_word inst, gm_nt_word p, gm_nt_word n);

/* A string as C passes one: a plain function is called as a C function. */
typedef struct { const uint8_t *p; size_t n; } gm_nt_string;

/* These return whether an exit is in progress. */
bool gm_nt_text(gm_node *cx, const gm_nt_sink *s, const uint8_t *p, size_t n) {
    if (n == 0) return false;
    gm_node *h = gm_find(cx, s->eff);
    if (h == NULL) gm_trap(s->missing, s->file, s->line, s->col);
    if (h->kind == GM_NATIVE) {
        if (s->fd == 1) gm_write_out(p, n);
        else gm_write_err(p, n);
        return false;
    }
    ((gm_nt_clause)h->clauses[s->op])(GM_NT_WORD(h->env), GM_NT_WORD(h->hctx), GM_NT_WORD(h), GM_NT_WORD(p), n);
    return gm_unw.kind != GM_NONE;
}

bool gm_nt_text_fn(void *code, void *env, gm_node *cx, const uint8_t *p, size_t n) {
    if (n == 0) return false;
    if (GM_PTR_TAGGED(code)) ((void (*)(gm_nt_string))GM_PTR_UNTAG(code))((gm_nt_string){p, n});
    else ((gm_nt_clause)code)(GM_NT_WORD(env), GM_NT_WORD(cx), 0, GM_NT_WORD(p), n);
    return gm_unw.kind != GM_NONE;
}

#define GM_NT_VALUE(send)                                                                    \
    gm_buf b = {0};                                                                          \
    uint8_t scratch[GM_VIEW_SCRATCH];                                                        \
    const void *d;                                                                           \
    size_t n;                                                                                \
    if (spec) { gm_format_spec(&b, t, v, spec); d = b.data; n = b.len; }                      \
    else n = gm_format_view(&b, scratch, t, v, &d);                                          \
    bool u = send;                                                                           \
    if (b.data) gm_buf_free(&b);                                                             \
    return u

bool gm_nt_value(gm_node *cx, const gm_nt_sink *s, const gm_type *t, const void *v, const gm_spec *spec) {
    GM_NT_VALUE(gm_nt_text(cx, s, d, n));
}

bool gm_nt_value_fn(void *code, void *env, gm_node *cx, const gm_type *t, const void *v, const gm_spec *spec) {
    GM_NT_VALUE(gm_nt_text_fn(code, env, cx, d, n));
}

bool gm_nt_table(gm_node *cx, const gm_nt_sink *s, const gm_tmpl *t, const void *const *vals, const gm_type *const *types) {
    for (uint32_t k = 0;; k++) {
        if (gm_nt_text(cx, s, t->text[k].ptr, t->text[k].len)) return true;
        if (k == t->n) return false;
        uint32_t j = t->arg[k];
        if (gm_nt_value(cx, s, types[j], vals[j], t->fmt[k])) return true;
    }
}

bool gm_nt_table_fn(void *code, void *env, gm_node *cx, const gm_tmpl *t, const void *const *vals, const gm_type *const *types) {
    for (uint32_t k = 0;; k++) {
        if (gm_nt_text_fn(code, env, cx, t->text[k].ptr, t->text[k].len)) return true;
        if (k == t->n) return false;
        uint32_t j = t->arg[k];
        if (gm_nt_value_fn(code, env, cx, types[j], vals[j], t->fmt[k])) return true;
    }
}

#endif

/* A failed assertion with the message p. */
_Noreturn void gm_nt_assert(const uint8_t *p, size_t n, const char *file, uint32_t line, uint32_t col) {
    static const char what[] = "assertion failed";
    if (n == 0 || (n == sizeof what - 1 && memcmp(p, what, n) == 0)) gm_trap(what, file, line, col);
    gm_buf b = {0};
    gm_buf_push(&b, "assertion failed: ", 18);
    gm_buf_push(&b, p, n);
    gm_trap_bytes(b.data, b.len, file, line, col);
}

/* ---- the program ----------------------------------------------------------------------- */

typedef struct {
    uint32_t select;            /* the first argument is the index of the entry to run */
    uint32_t debug;
    uint32_t counters;          /* of `gamma test --coverage` */
    uint32_t effects[3];        /* the numbers of Out, Err and Env; 0 where there is none */
    uint64_t count;
    int (*const *entries)(gm_node *);
    const void *objects;        /* gm_nt_objects, in a Safe build */
#ifdef __wasm__
    int (*run)(int (*)(gm_node *), gm_node *); /* gm_run_main or gm_run_main_fibers */
#endif
} gm_nt_program;

GM_NT_AT(gm_nt_program, effects, 12, 12);
GM_NT_AT(gm_nt_program, count, 24, 24);
GM_NT_AT(gm_nt_program, entries, 32, 32);
GM_NT_AT(gm_nt_program, objects, 40, 36);
#ifdef __wasm__
_Static_assert(offsetof(gm_nt_program, run) == 40, "gm_nt_program.run");

/* The pointers to functions in static data that need a mark (`list_marks` in
 * compiler/native/lower_main.gm). */
extern const struct { size_t count; uintptr_t *at[]; } gm_nt_marks;

static void gm_nt_mark(void) {
    static bool done;
    if (done) return;
    done = true;
    for (size_t k = 0; k < gm_nt_marks.count; k++) *gm_nt_marks.at[k] |= GM_PTR_TAG_BIT;
}

/* What an exported function does: f runs under `run` (gm_run_export or gm_run_export_fibers),
 * as the host may call it without running `main`. */
void gm_nt_export(int (*f)(gm_node *), void (*run)(int (*)(gm_node *)), int debug) {
    gm_debug = debug;
    gm_nt_mark();
    run(f);
}
#endif

#ifdef _WIN32
/* The number of the program's thread-local storage among those of its libraries. */
extern ULONG _tls_index;
#endif

int gm_nt_main(int argc, char **argv, const gm_nt_program *p) {
#ifdef _WIN32
    /* The code takes it for the first (`tls_mem` in compiler/native/emit_x64.gm), which the
     * system makes that of the program itself. */
    if (_tls_index != 0) gm_trap("the program's thread-local storage is not the first", NULL, 0, 0);
#endif
#ifdef GM_SAFE
    gm_nt_init_objects((const gm_nt_objects *)p->objects);
#endif
    long which = 0;
    if (p->select) {
        which = gm_test_index(argc, argv);
        if (which < 0) return 2;
        gm_set_args(1, argv);
    } else {
        gm_set_args(argc, argv);
    }
    gm_thread_stack();
    gm_debug = (int)p->debug;
    if (p->select && p->counters > 0) gm_cover_init(p->counters, argc > 2 ? argv[2] : NULL);
    static gm_node ambient[3];
    gm_node *cx = NULL;
    for (int k = 0; k < 3; k++) {
        if (p->effects[k] == 0) continue;
        ambient[k] = (gm_node){.eff = p->effects[k], .kind = GM_NATIVE, .next = cx};
        cx = &ambient[k];
    }
    if ((uint64_t)which >= p->count) return 2;
#ifdef __wasm__
    gm_nt_mark();
    return p->run(p->entries[which], cx);
#else
    return gm_run_main(p->entries[which], cx);
#endif
}

typedef struct {
    uint64_t kind;              /* 0 no status, 1 an integer, 2 a result, 3 a result of an integer */
    uint64_t is_err, payload;   /* of a result: the offsets of its parts */
    uint64_t caps;              /* where the capabilities of its words are, in a Safe build */
    const gm_type *err;
    const char *name;           /* of the error's type, if it is an enum */
    uint64_t name_len;
} gm_nt_result;

/* The status of a program whose entry returned the value at r. */
int gm_nt_finish(const uint8_t *r, const gm_nt_result *x) {
    if (gm_unw.kind == GM_EXIT) {
        gm_flush();
        return gm_unw.code;
    }
    if (x->kind >= 2 && r[x->is_err]) {
        gm_buf b = {0};
        gm_buf_push(&b, "error: ", 7);
        if (x->name) gm_buf_push(&b, x->name, x->name_len);
#ifdef GM_SAFE
        uint64_t room[GM_NT_ROOM];
        gm_format(&b, x->err, gm_sview_at(gm_nt_view(room, r, x->caps, x->caps / sizeof(uintptr_t)), x->payload), true);
#else
        gm_format(&b, x->err, r + x->payload, true);
#endif
        gm_buf_push(&b, "\n", 1);
        gm_flush();
        gm_write_err(b.data, b.len);
        return 1;
    }
    gm_flush();
    return x->kind == 1 ? r[0] : x->kind == 3 ? r[x->payload] : 0;
}
