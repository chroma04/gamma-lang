/* What programs translated by the native back end (compiler/native/) need of the runtime
 * besides gm_rt.c, which this file is compiled after: operations that take too many
 * instructions to write out at each use, and the start and the end of the program. The
 * functions share the prefix of `gm_nt_main`.
 *
 * The generated code knows the layouts of the structs below; these assertions are what
 * holds the two together. The constants are in compiler/native/lower_fn.gm (UNW_, FRAME_,
 * NODE_, BT_), lower_with.gm (WITH_, FIBER_, `sink_site`, `spec_sym`, `template_sym`),
 * lower_type.gm (`desc`) and lower_main.gm. */

#define GM_NT_AT(type, field, at) _Static_assert(offsetof(type, field) == (at), #type "." #field)

GM_NT_AT(gm_unwind, kind, 0);
GM_NT_AT(gm_unwind, frame, 8);
GM_NT_AT(gm_unwind, label, 16);
GM_NT_AT(gm_unwind, is_err, 20);
GM_NT_AT(gm_unwind, code, 21);
GM_NT_AT(gm_frame, up, 0);
GM_NT_AT(gm_frame, clause_lit, 8);
GM_NT_AT(gm_node, eff, 0);
GM_NT_AT(gm_node, kind, 4);
GM_NT_AT(gm_node, clauses, 8);
GM_NT_AT(gm_node, env, 16);
GM_NT_AT(gm_node, hctx, 24);
GM_NT_AT(gm_node, with_frame, 32);
GM_NT_AT(gm_node, with_label, 40);
GM_NT_AT(gm_node, result, 48);
GM_NT_AT(gm_node, fw, 56);
GM_NT_AT(gm_node, next, 64);
_Static_assert(sizeof(gm_node) == 72, "gm_node");
GM_NT_AT(gm_bt, prev, 0);
GM_NT_AT(gm_bt, fn, 8);
GM_NT_AT(gm_bt, file, 16);
GM_NT_AT(gm_bt, line, 24);
GM_NT_AT(gm_bt, col, 28);
GM_NT_AT(gm_with, body_cx, 32);
GM_NT_AT(gm_with, event, 40);
GM_NT_AT(gm_with, event_fiber, 48);
GM_NT_AT(gm_with, next, 56);
_Static_assert(sizeof(gm_with) == 64, "gm_with");
GM_NT_AT(gm_fiber, frame, 120);
GM_NT_AT(gm_fiber, env, 128);
GM_NT_AT(gm_fiber, arg, 136);
GM_NT_AT(gm_fiber, fn, 144);
GM_NT_AT(gm_fiber, cx, 152);
GM_NT_AT(gm_fiber, inst, 160);
GM_NT_AT(gm_type, kind, 0);
GM_NT_AT(gm_type, size, 4);
GM_NT_AT(gm_type, align, 8);
GM_NT_AT(gm_type, name, 16);
GM_NT_AT(gm_type, bits, 24);
GM_NT_AT(gm_type, is_signed, 26);
GM_NT_AT(gm_type, elem, 32);
GM_NT_AT(gm_type, err, 40);
GM_NT_AT(gm_type, len, 48);
GM_NT_AT(gm_type, nfields, 56);
GM_NT_AT(gm_type, fields, 64);
GM_NT_AT(gm_type, named, 72);
GM_NT_AT(gm_type, flag_offset, 76);
GM_NT_AT(gm_type, tag_offset, 80);
GM_NT_AT(gm_type, payload_offset, 84);
GM_NT_AT(gm_type, tag_size, 88);
GM_NT_AT(gm_type, tag_signed, 89);
GM_NT_AT(gm_type, nvariants, 92);
GM_NT_AT(gm_type, variants, 96);
GM_NT_AT(gm_field, offset, 8);
GM_NT_AT(gm_field, type, 16);
GM_NT_AT(gm_variant, tag, 8);
GM_NT_AT(gm_variant, payload, 16);
GM_NT_AT(gm_spec, width, 8);
GM_NT_AT(gm_spec, precision, 12);
_Static_assert(sizeof(gm_field) == 24 && sizeof(gm_variant) == 24 && sizeof(gm_spec) == 16 && sizeof(gm_tmpl_piece) == 16, "tables");
GM_NT_AT(gm_tmpl, text, 8);
GM_NT_AT(gm_tmpl, arg, 16);
GM_NT_AT(gm_tmpl, fmt, 24);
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

/* Whether the product does not fit 128 bits; its low bits go to *out. */
uint64_t gm_nt_mul128(gm_u128 *out, const gm_u128 *x, const gm_u128 *y, uint64_t sgn) {
    if (!sgn) return __builtin_mul_overflow(*x, *y, out);
    gm_i128 a = (gm_i128)*x, b = (gm_i128)*y;
    bool neg = (a < 0) != (b < 0);
    gm_u128 ua = a < 0 ? -*x : *x, ub = b < 0 ? -*y : *y, r;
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

/* ---- formatted output --------------------------------------------------------------- */

/* Where an `@write` to an operation sends its text. */
typedef struct {
    uint32_t eff, op;
    uint32_t fd;                /* the stream of the runtime's own handler: 1, 2, or 0 for none */
    uint32_t line, col, pad;
    const char *missing;        /* the message if no handler is installed */
    const char *file;
} gm_nt_sink;

GM_NT_AT(gm_nt_sink, missing, 24);
GM_NT_AT(gm_nt_sink, file, 32);

typedef void (*gm_nt_clause)(void *env, gm_node *cx, gm_node *inst, const uint8_t *p, size_t n);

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
    ((gm_nt_clause)h->clauses[s->op])(h->env, h->hctx, h, p, n);
    return gm_unw.kind != GM_NONE;
}

bool gm_nt_text_fn(void *code, void *env, gm_node *cx, const uint8_t *p, size_t n) {
    if (n == 0) return false;
    if ((uintptr_t)code & 1) ((void (*)(const uint8_t *, size_t))((uintptr_t)code - 1))(p, n);
    else ((gm_nt_clause)code)(env, cx, NULL, p, n);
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
} gm_nt_program;

GM_NT_AT(gm_nt_program, effects, 12);
GM_NT_AT(gm_nt_program, count, 24);
GM_NT_AT(gm_nt_program, entries, 32);

int gm_nt_main(int argc, char **argv, const gm_nt_program *p) {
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
    return gm_run_main(p->entries[which], cx);
}

typedef struct {
    uint64_t kind;              /* 0 no status, 1 an integer, 2 a result, 3 a result of an integer */
    uint64_t is_err, payload;   /* of a result: the offsets of its parts */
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
        gm_format(&b, x->err, r + x->payload, true);
        gm_buf_push(&b, "\n", 1);
        gm_flush();
        gm_write_err(b.data, b.len);
        return 1;
    }
    gm_flush();
    return x->kind == 1 ? r[0] : x->kind == 3 ? r[x->payload] : 0;
}
