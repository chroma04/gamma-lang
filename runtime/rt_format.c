/* Gamma runtime: value display, float formatting, and format specs (spec §21.6.1). */

/* ---- value display (spec §21.6.1) ---------------------------------------------- */

static void gm_fmt_str(gm_buf *out, const char *s) { gm_buf_push(out, s, strlen(s)); }
static void gm_fmt_ch(gm_buf *out, char c) { gm_buf_push(out, &c, 1); }

/* Decimal digits of v into buf (at least 40 bytes); returns the length. */
static size_t gm_u128_dec(char *buf, unsigned __int128 v) {
    char tmp[40];
    size_t n = 0;
    do {
        tmp[n++] = (char)('0' + (int)(v % 10));
        v /= 10;
    } while (v != 0);
    for (size_t i = 0; i < n; i++) buf[i] = tmp[n - 1 - i];
    return n;
}

/* Decimal digits of v into buf (at least 20 bytes); returns the length. */
static size_t gm_u64_dec(char *buf, uint64_t v) {
    char tmp[20];
    size_t n = 0;
    do {
        tmp[n++] = (char)('0' + (int)(v % 10));
        v /= 10;
    } while (v != 0);
    for (size_t i = 0; i < n; i++) buf[i] = tmp[n - 1 - i];
    return n;
}

/* The decimal form of the `bits`-bit integer stored in `size` bytes at p, into buf (at
 * least 48 bytes); returns the length. */
static size_t gm_int_dec(char *buf, const gm_type *t, const uint8_t *p) {
    unsigned bits = t->bits;
    size_t n = 0;
    if (t->size <= 8 && bits <= 64) {
        /* The common widths, without 128-bit division. */
        uint64_t raw = 0;
        for (size_t i = t->size; i > 0; i--) raw = (raw << 8) | *gm_ibp(p, t->size, i - 1);
        uint64_t mask = bits >= 64 ? ~(uint64_t)0 : (((uint64_t)1 << bits) - 1);
        raw &= mask;
        if (t->is_signed && bits > 0 && ((raw >> (bits - 1)) & 1) != 0) {
            buf[n++] = '-';
            raw = (~raw + 1) & mask; /* |value| as an unsigned number */
        }
        return n + gm_u64_dec(buf + n, raw);
    }
    unsigned __int128 raw = gm_load_u128(p, t->size);
    unsigned __int128 mask = bits >= 128 ? ~(unsigned __int128)0 : (((unsigned __int128)1 << bits) - 1);
    raw &= mask;
    if (t->is_signed && bits > 0 && ((raw >> (bits - 1)) & 1) != 0) {
        unsigned __int128 mag = (~raw + 1) & mask; /* |value| as an unsigned number */
        buf[n++] = '-';
        n += gm_u128_dec(buf + n, mag);
    } else {
        n = gm_u128_dec(buf, raw);
    }
    return n;
}

static void gm_fmt_int(gm_buf *out, const gm_type *t, const uint8_t *p) {
    char buf[48];
    gm_buf_push(out, buf, gm_int_dec(buf, t, p));
}

/* binary16 -> double, exactly. */
static double gm_f16_to_f64(uint16_t h) {
    uint64_t sign = (uint64_t)(h >> 15) << 63;
    unsigned exp = (h >> 10) & 0x1f;
    uint64_t man = h & 0x3ff;
    uint64_t bits;
    double d;
    if (exp == 0) {
        d = (double)man / 16777216.0; /* man * 2^-24 */
        memcpy(&bits, &d, 8);
        bits |= sign;
    } else if (exp == 0x1f) {
        bits = sign | (0x7ffull << 52) | (man << 42);
    } else {
        bits = sign | ((uint64_t)(exp - 15 + 1023) << 52) | (man << 42);
    }
    memcpy(&d, &bits, 8);
    return d;
}


#define GM_MASK63 0x7fffffffffffffffULL

static uint64_t gm_mulhi(uint64_t a, uint64_t b) {
    return (uint64_t)(((unsigned __int128)a * b) >> 64);
}

/* g * cp, scaled down by 2^125 and rounded to odd, so that comparisons with the scaled
 * interval ends stay exact. */
static uint64_t gm_rop(const uint64_t *g, uint64_t cp) {
    uint64_t x1 = gm_mulhi(g[1], cp);
    uint64_t y0 = g[0] * cp;
    uint64_t y1 = gm_mulhi(g[0], cp);
    uint64_t z = (y0 >> 1) + x1;
    uint64_t vbp = y1 + (z >> 63);
    return vbp | (((z & GM_MASK63) + GM_MASK63) >> 63);
}

/* The shortest decimal digits (no trailing zeros, at least one) that read back as the
 * same value at the given width, and the decimal exponent of the first digit. Among the
 * shortest digit strings that read back, the one nearest the exact value of x wins, and an
 * exact tie goes to the even last digit. x is positive and finite, and exactly representable
 * at that width. */
static void gm_shortest(double x, unsigned bits, char *digits, int *exp10) {
    /* x = c * 2^q; cmin is the smallest normal significand and qmin the exponent of the
     * subnormals. */
    uint64_t c, cmin;
    int q, qmin;
    if (bits == 16) {
        uint16_t h = gm_f64_to_f16(x);
        unsigned be = (h >> 10) & 0x1fu;
        c = (h & 0x3ffu) | (be != 0 ? 0x400u : 0u);
        q = be != 0 ? (int)be - 25 : -24;
        qmin = -24;
        cmin = 1u << 10;
    } else if (bits == 32) {
        float f = (float)x;
        uint32_t u;
        memcpy(&u, &f, 4);
        unsigned be = (u >> 23) & 0xffu;
        c = (u & 0x7fffffu) | (be != 0 ? 0x800000u : 0u);
        q = be != 0 ? (int)be - 150 : -149;
        qmin = -149;
        cmin = 1u << 23;
    } else {
        uint64_t u;
        memcpy(&u, &x, 8);
        unsigned be = (unsigned)((u >> 52) & 0x7ffu);
        c = (u & 0xfffffffffffffULL) | (be != 0 ? 1ULL << 52 : 0);
        q = be != 0 ? (int)be - 1075 : -1074;
        qmin = -1074;
        cmin = 1ULL << 52;
    }
    unsigned out = (unsigned)(c & 1); /* the interval ends belong to it iff c is even */
    uint64_t cb = c << 2, cbr = cb + 2, cbl;
    int k;
    if (c != cmin || q == qmin) {
        cbl = cb - 2;
        k = (int)(((int64_t)q * 661971961083LL) >> 41); /* floor(log10(2^q)) */
    } else {
        /* The interval below is half as wide: floor(log10(3/4 * 2^q)). */
        cbl = cb - 1;
        k = (int)(((int64_t)q * 661971961083LL - 274743187321LL) >> 41);
    }
    int h = q + (int)(((int64_t)(-k) * 913124641741LL) >> 38) + 2; /* floor(-k * log2(10)) */
    const uint64_t *g = gm_g10[k - GM_G10_KMIN];
    uint64_t vb = gm_rop(g, cb << h), vbl = gm_rop(g, cbl << h), vbr = gm_rop(g, cbr << h);
    uint64_t s = vb >> 2, t = s + 1, r;
    /* A candidate with one digit fewer is a multiple of ten around s; the interval is
     * narrower than ten units, so at most one of them lies in it. */
    uint64_t sp10 = s / 10 * 10, tp10 = sp10 + 10;
    int upin = vbl + out <= sp10 << 2, wpin = (tp10 << 2) + out <= vbr;
    if (upin != wpin) {
        r = upin ? sp10 : tp10;
    } else {
        int uin = vbl + out <= s << 2, win = (t << 2) + out <= vbr;
        if (uin != win) {
            r = uin ? s : t;
        } else {
            int64_t cmp = (int64_t)(vb - ((s + t) << 1));
            r = cmp < 0 || (cmp == 0 && (s & 1) == 0) ? s : t;
        }
    }
    /* The digits of r * 10^k, without trailing zeros. */
    while (r % 10 == 0) {
        r /= 10;
        k++;
    }
    char rev[24];
    int n = 0;
    for (; r > 0; r /= 10) rev[n++] = (char)('0' + r % 10);
    for (int i = 0; i < n; i++) digits[i] = rev[n - 1 - i];
    digits[n] = '\0';
    *exp10 = k + n - 1;
}

/* The display form of a float (§21.6.1): "nan", "inf", "-inf", "0", "-0", else the shortest
 * round-trip digits in positional notation for decimal exponents -6..=20 and scientific
 * (`d.ddde<exp>`) otherwise. */
static void gm_fmt_float(gm_buf *out, const gm_type *t, const uint8_t *p) {
    double x;
    if (t->bits == 16) {
        uint16_t h;
        memcpy(&h, p, 2);
        x = gm_f16_to_f64(h);
    } else if (t->bits == 32) {
        float f;
        memcpy(&f, p, 4);
        x = (double)f;
    } else {
        memcpy(&x, p, 8);
    }
    if (__builtin_isnan(x)) return gm_fmt_str(out, "nan");
    if (__builtin_isinf(x)) return gm_fmt_str(out, x > 0 ? "inf" : "-inf");
    if (x == 0) return gm_fmt_str(out, __builtin_signbit(x) ? "-0" : "0");
    if (x < 0) {
        gm_fmt_ch(out, '-');
        x = -x;
    }
    char digits[24];
    int exp;
    gm_shortest(x, t->bits, digits, &exp);
    int nd = (int)strlen(digits);
    if (exp >= -6 && exp <= 20) {
        if (exp >= 0) {
            int int_len = exp + 1;
            if (nd <= int_len) {
                gm_buf_push(out, digits, (size_t)nd);
                for (int i = nd; i < int_len; i++) gm_fmt_ch(out, '0');
            } else {
                gm_buf_push(out, digits, (size_t)int_len);
                gm_fmt_ch(out, '.');
                gm_buf_push(out, digits + int_len, (size_t)(nd - int_len));
            }
        } else {
            gm_fmt_str(out, "0.");
            for (int i = 0; i < -exp - 1; i++) gm_fmt_ch(out, '0');
            gm_buf_push(out, digits, (size_t)nd);
        }
    } else {
        gm_fmt_ch(out, digits[0]);
        if (nd > 1) {
            gm_fmt_ch(out, '.');
            gm_buf_push(out, digits + 1, (size_t)(nd - 1));
        }
        char e[16];
        int n = snprintf(e, sizeof e, "e%d", exp);
        gm_buf_push(out, e, (size_t)n);
    }
}

/* Whether the n bytes at p are one complete, well-formed UTF-8 sequence. */
static bool gm_utf8_seq_ok(const uint8_t *p, size_t n) {
    uint8_t lo = 0x80, hi = 0xbf;
    if (n == 2 && p[0] >= 0xc2 && p[0] <= 0xdf) {
        /* any continuation byte */
    } else if (n == 3 && p[0] >= 0xe0 && p[0] <= 0xef) {
        if (p[0] == 0xe0) lo = 0xa0;
        if (p[0] == 0xed) hi = 0x9f;
    } else if (n == 4 && p[0] >= 0xf0 && p[0] <= 0xf4) {
        if (p[0] == 0xf0) lo = 0x90;
        if (p[0] == 0xf4) hi = 0x8f;
    } else {
        return false;
    }
    if (p[1] < lo || p[1] > hi) return false;
    for (size_t i = 2; i < n; i++) {
        if (p[i] < 0x80 || p[i] > 0xbf) return false;
    }
    return true;
}

static void gm_fmt_hex_escape(gm_buf *out, uint8_t b) {
    static const char hex[] = "0123456789abcdef";
    char e[4] = {'\\', 'x', hex[b >> 4], hex[b & 15]};
    gm_buf_push(out, e, 4);
}

/* Appends the bytes quoted with escapes; valid UTF-8 sequences are kept as they are. */
static void gm_quote_bytes(gm_buf *out, const uint8_t *s, size_t n) {
    gm_fmt_ch(out, '"');
    size_t i = 0;
    while (i < n) {
        uint8_t b = s[i];
        switch (b) {
        case '"': gm_fmt_str(out, "\\\""); break;
        case '\\': gm_fmt_str(out, "\\\\"); break;
        case '\n': gm_fmt_str(out, "\\n"); break;
        case '\r': gm_fmt_str(out, "\\r"); break;
        case '\t': gm_fmt_str(out, "\\t"); break;
        case 0: gm_fmt_str(out, "\\0"); break;
        default:
            if (b >= 0x20 && b <= 0x7e) {
                gm_fmt_ch(out, (char)b);
            } else if (b >= 0x80) {
                size_t len = b >= 0xf0 ? 4 : b >= 0xe0 ? 3 : b >= 0xc2 ? 2 : 0;
                if (b > 0xf4) len = 0;
                if (len > 0 && i + len <= n && gm_utf8_seq_ok(s + i, len)) {
                    gm_buf_push(out, s + i, len);
                    i += len;
                    continue;
                }
                gm_fmt_hex_escape(out, b);
            } else {
                gm_fmt_hex_escape(out, b);
            }
        }
        i++;
    }
    gm_fmt_ch(out, '"');
}

/* Reads an unsigned integer of n (at most 8) bytes. */
static uint64_t gm_load_uint(const uint8_t *p, uint32_t n) { return (uint64_t)gm_load_u128(p, n > 8 ? 8 : n); }

static uint64_t gm_load_ptr(const uint8_t *p) {
    uintptr_t v;
    memcpy(&v, p, sizeof v);
    return (uint64_t)v;
}

#ifdef GM_SAFE
static inline gm_sview gm_sview_slice(gm_sview sv, uint64_t n, size_t elem_size) {
    uintptr_t addr = (uintptr_t)gm_load_ptr(sv.p);
    uint64_t cap = (sv.c != NULL && sv.c_len > 0) ? sv.c[0] : 0;
    if (n == 0) return (gm_sview){(const uint8_t *)addr, NULL, 0};
    return gm_safe_mem_view((gm_sptr){addr, cap}, gm_safe_bytes(n, elem_size), NULL, 0, 0);
}

static void gm_fmt_seq(gm_buf *out, const gm_type *elem, gm_sview data, uint64_t n) {
    gm_fmt_ch(out, '[');
    for (uint64_t i = 0; i < n; i++) {
        if (i > 0) gm_fmt_str(out, ", ");
        gm_format(out, elem, gm_sview_at(data, (size_t)(i * elem->size)), false);
    }
    gm_fmt_ch(out, ']');
}

static void gm_fmt_fields(gm_buf *out, const gm_type *t, gm_sview v) {
    for (uint32_t i = 0; i < t->nfields; i++) {
        const gm_field *f = &t->fields[i];
        if (i > 0) gm_fmt_str(out, ", ");
        if (t->named && f->name != NULL) {
            gm_fmt_str(out, f->name);
            gm_fmt_str(out, ": ");
        }
        gm_format(out, f->type, gm_sview_at(v, f->offset), false);
    }
}

GM_API void gm_format(gm_buf *out, const gm_type *t, gm_sview sv, bool top) {
    const uint8_t *v = sv.p;
    switch (t->kind) {
    case GM_K_INT: gm_fmt_int(out, t, v); break;
    case GM_K_FLOAT: gm_fmt_float(out, t, v); break;
    case GM_K_BOOL: gm_fmt_str(out, v[0] != 0 ? "true" : "false"); break;
    case GM_K_PTR: {
        char buf[32];
        int n = snprintf(buf, sizeof buf, "0x%llx", (unsigned long long)gm_load_ptr(v));
        gm_buf_push(out, buf, (size_t)n);
        break;
    }
    case GM_K_SLICE: {
        uint64_t n = gm_load_ptr(v + sizeof(void *));
        const gm_type *e = t->elem;
        gm_sview data = gm_sview_slice(sv, n, e->size);
        if (e->kind == GM_K_INT && e->bits == 8 && !e->is_signed) {
            if (top) {
                gm_buf_push(out, data.p, (size_t)n);
            } else {
                gm_quote_bytes(out, data.p, (size_t)n);
            }
        } else {
            gm_fmt_seq(out, e, data, n);
        }
        break;
    }
    case GM_K_ARRAY: gm_fmt_seq(out, t->elem, sv, t->len); break;
    case GM_K_TUPLE:
        gm_fmt_ch(out, '(');
        gm_fmt_fields(out, t, sv);
        if (t->nfields == 1 && !t->named) gm_fmt_ch(out, ',');
        gm_fmt_ch(out, ')');
        break;
    case GM_K_OPTIONAL: {
        bool present = t->flag_offset == GM_NICHE ? gm_load_ptr(v) != 0 : v[t->flag_offset] != 0;
        if (present) {
            gm_format(out, t->elem, sv, false);
        } else {
            gm_fmt_str(out, "null");
        }
        break;
    }
    case GM_K_RESULT:
        if (v[t->tag_offset] != 0) {
            gm_fmt_ch(out, '!');
            gm_format(out, t->err, gm_sview_at(sv, t->payload_offset), false);
        } else {
            gm_format(out, t->elem, gm_sview_at(sv, t->payload_offset), false);
        }
        break;
    case GM_K_STRUCT: {
        gm_fmt_str(out, t->name);
        gm_fmt_ch(out, '(');
        bool first = true;
        for (uint32_t i = 0; i < t->nfields; i++) {
            const gm_field *f = &t->fields[i];
            if (f->name != NULL && strcmp(f->name, "_") == 0) continue;
            if (!first) gm_fmt_str(out, ", ");
            first = false;
            gm_fmt_str(out, f->name != NULL ? f->name : "");
            gm_fmt_str(out, ": ");
            gm_format(out, f->type, gm_sview_at(sv, f->offset), false);
        }
        gm_fmt_ch(out, ')');
        break;
    }
    case GM_K_UNION: {
        uint64_t raw = gm_load_uint(v + t->tag_offset, t->tag_size);
        int64_t tag = (int64_t)raw;
        if (t->tag_signed && t->tag_size > 0 && t->tag_size < 8) {
            unsigned shift = 64 - 8u * t->tag_size;
            tag = (int64_t)(raw << shift) >> shift;
        }
        const gm_variant *var = NULL;
        for (uint32_t i = 0; i < t->nvariants; i++) {
            if (t->variants[i].tag == tag) {
                var = &t->variants[i];
                break;
            }
        }
        if (var == NULL) {
            gm_fmt_str(out, ".?");
            break;
        }
        gm_fmt_ch(out, '.');
        gm_fmt_str(out, var->name);
        if (var->payload != NULL) {
            const gm_type *pt = var->payload;
            gm_sview pv = gm_sview_at(sv, t->payload_offset);
            gm_fmt_ch(out, '(');
            if (pt->kind == GM_K_TUPLE) {
                gm_fmt_fields(out, pt, pv);
            } else {
                gm_format(out, pt, pv, false);
            }
            gm_fmt_ch(out, ')');
        }
        break;
    }
    case GM_K_OPAQUE: gm_fmt_str(out, t->name); break;
    case GM_K_BITS: {
        unsigned __int128 whole = gm_load_u128(v, t->size);
        gm_fmt_str(out, t->name);
        gm_fmt_ch(out, '(');
        bool first = true;
        for (uint32_t i = 0; i < t->nfields; i++) {
            const gm_field *f = &t->fields[i];
            if (f->name != NULL && strcmp(f->name, "_") == 0) continue;
            if (!first) gm_fmt_str(out, ", ");
            first = false;
            gm_fmt_str(out, f->name != NULL ? f->name : "");
            gm_fmt_str(out, ": ");
            const gm_type *ft = f->type;
            unsigned w = ft->kind == GM_K_BOOL ? 1u : ft->bits;
            unsigned __int128 raw = whole >> f->offset;
            if (w < 128) raw &= (((unsigned __int128)1) << w) - 1;
            bool sign = (ft->kind == GM_K_INT && ft->is_signed) || (ft->kind == GM_K_UNION && ft->tag_signed);
            if (sign && w > 0 && w < 128 && ((raw >> (w - 1)) & 1)) raw |= ~(unsigned __int128)0 << w;
            uint8_t tmp[16] = {0};
            if (ft->kind == GM_K_UNION) {
                gm_store_u128(tmp + ft->tag_offset, ft->tag_size, raw);
            } else {
                gm_store_u128(tmp, ft->size, raw);
            }
            gm_format(out, ft, (gm_sview){tmp, NULL, 0}, false);
        }
        gm_fmt_ch(out, ')');
        break;
    }
    }
}

GM_API size_t gm_format_view(gm_buf *b, uint8_t *scratch, const gm_type *t, gm_sview sv, const void **data, uint64_t *cap) {
    const uint8_t *v = sv.p;
    *cap = 0;
    switch (t->kind) {
    case GM_K_INT:
        *data = scratch;
        return gm_int_dec((char *)scratch, t, v);
    case GM_K_BOOL:
        *data = v[0] != 0 ? "true" : "false";
        return v[0] != 0 ? 4 : 5;
    case GM_K_SLICE:
        if (t->elem->kind == GM_K_INT && t->elem->bits == 8 && !t->elem->is_signed) {
            size_t len = (size_t)gm_load_ptr(v + sizeof(void *));
            gm_sview dv = gm_sview_slice(sv, len, 1);
            *data = dv.p;
            if (len != 0) *cap = sv.c[0];
            return len;
        }
        break;
    default: break;
    }
    gm_format(b, t, sv, true);
    *data = b->data;
    return b->len;
}

GM_API _Noreturn void gm_trap_unwrap(const gm_type *t, gm_sview v, const char *file, uint32_t line, uint32_t col) {
    gm_buf b = {0};
    gm_buf_push(&b, "unwrap of error value ", 22);
    gm_format(&b, t, v, false);
    gm_trap_bytes(b.data, b.len, file, line, col);
}
#else
static void gm_fmt_seq(gm_buf *out, const gm_type *elem, const uint8_t *data, uint64_t n) {
    gm_fmt_ch(out, '[');
    for (uint64_t i = 0; i < n; i++) {
        if (i > 0) gm_fmt_str(out, ", ");
        gm_format(out, elem, data + i * elem->size, false);
    }
    gm_fmt_ch(out, ']');
}

/* The elements of a tuple-like list of fields, separated by ", " (named ones as `name: v`). */
static void gm_fmt_fields(gm_buf *out, const gm_type *t, const uint8_t *v) {
    for (uint32_t i = 0; i < t->nfields; i++) {
        const gm_field *f = &t->fields[i];
        if (i > 0) gm_fmt_str(out, ", ");
        if (t->named && f->name != NULL) {
            gm_fmt_str(out, f->name);
            gm_fmt_str(out, ": ");
        }
        gm_format(out, f->type, v + f->offset, false);
    }
}

GM_API void gm_format(gm_buf *out, const gm_type *t, const void *vp, bool top) {
    const uint8_t *v = (const uint8_t *)vp;
    switch (t->kind) {
    case GM_K_INT: gm_fmt_int(out, t, v); break;
    case GM_K_FLOAT: gm_fmt_float(out, t, v); break;
    case GM_K_BOOL: gm_fmt_str(out, v[0] != 0 ? "true" : "false"); break;
    case GM_K_PTR: {
        char buf[32];
        int n = snprintf(buf, sizeof buf, "0x%llx", (unsigned long long)gm_load_ptr(v));
        gm_buf_push(out, buf, (size_t)n);
        break;
    }
    case GM_K_SLICE: {
        const uint8_t *data;
        memcpy(&data, v, sizeof data);
        uint64_t n = gm_load_ptr(v + sizeof(void *));
        const gm_type *e = t->elem;
        if (e->kind == GM_K_INT && e->bits == 8 && !e->is_signed) {
            if (top) {
                gm_buf_push(out, data, (size_t)n);
            } else {
                gm_quote_bytes(out, data, (size_t)n);
            }
        } else {
            gm_fmt_seq(out, e, data, n);
        }
        break;
    }
    case GM_K_ARRAY: gm_fmt_seq(out, t->elem, v, t->len); break;
    case GM_K_TUPLE:
        gm_fmt_ch(out, '(');
        gm_fmt_fields(out, t, v);
        if (t->nfields == 1 && !t->named) gm_fmt_ch(out, ',');
        gm_fmt_ch(out, ')');
        break;
    case GM_K_OPTIONAL: {
        bool present = t->flag_offset == GM_NICHE ? gm_load_ptr(v) != 0 : v[t->flag_offset] != 0;
        if (present) {
            gm_format(out, t->elem, v, false);
        } else {
            gm_fmt_str(out, "null");
        }
        break;
    }
    case GM_K_RESULT:
        if (v[t->tag_offset] != 0) {
            gm_fmt_ch(out, '!');
            gm_format(out, t->err, v + t->payload_offset, false);
        } else {
            gm_format(out, t->elem, v + t->payload_offset, false);
        }
        break;
    case GM_K_STRUCT: {
        gm_fmt_str(out, t->name);
        gm_fmt_ch(out, '(');
        bool first = true;
        for (uint32_t i = 0; i < t->nfields; i++) {
            const gm_field *f = &t->fields[i];
            if (f->name != NULL && strcmp(f->name, "_") == 0) continue;
            if (!first) gm_fmt_str(out, ", ");
            first = false;
            gm_fmt_str(out, f->name != NULL ? f->name : "");
            gm_fmt_str(out, ": ");
            gm_format(out, f->type, v + f->offset, false);
        }
        gm_fmt_ch(out, ')');
        break;
    }
    case GM_K_UNION: {
        uint64_t raw = gm_load_uint(v + t->tag_offset, t->tag_size);
        int64_t tag = (int64_t)raw;
        if (t->tag_signed && t->tag_size > 0 && t->tag_size < 8) {
            unsigned shift = 64 - 8u * t->tag_size;
            tag = (int64_t)(raw << shift) >> shift;
        }
        const gm_variant *var = NULL;
        for (uint32_t i = 0; i < t->nvariants; i++) {
            if (t->variants[i].tag == tag) {
                var = &t->variants[i];
                break;
            }
        }
        if (var == NULL) {
            gm_fmt_str(out, ".?");
            break;
        }
        gm_fmt_ch(out, '.');
        gm_fmt_str(out, var->name);
        if (var->payload != NULL) {
            const gm_type *pt = var->payload;
            const uint8_t *pv = v + t->payload_offset;
            gm_fmt_ch(out, '(');
            if (pt->kind == GM_K_TUPLE) {
                gm_fmt_fields(out, pt, pv);
            } else {
                gm_format(out, pt, pv, false);
            }
            gm_fmt_ch(out, ')');
        }
        break;
    }
    case GM_K_OPAQUE: gm_fmt_str(out, t->name); break;
    case GM_K_BITS: {
        unsigned __int128 whole = gm_load_u128(v, t->size);
        gm_fmt_str(out, t->name);
        gm_fmt_ch(out, '(');
        bool first = true;
        for (uint32_t i = 0; i < t->nfields; i++) {
            const gm_field *f = &t->fields[i];
            if (f->name != NULL && strcmp(f->name, "_") == 0) continue;
            if (!first) gm_fmt_str(out, ", ");
            first = false;
            gm_fmt_str(out, f->name != NULL ? f->name : "");
            gm_fmt_str(out, ": ");
            const gm_type *ft = f->type;
            unsigned w = ft->kind == GM_K_BOOL ? 1u : ft->bits;
            unsigned __int128 raw = whole >> f->offset;
            if (w < 128) raw &= (((unsigned __int128)1) << w) - 1;
            /* Sign-extend signed integers and signed tags from the field's width. */
            bool sign = (ft->kind == GM_K_INT && ft->is_signed) || (ft->kind == GM_K_UNION && ft->tag_signed);
            if (sign && w > 0 && w < 128 && ((raw >> (w - 1)) & 1)) raw |= ~(unsigned __int128)0 << w;
            uint8_t tmp[16] = {0};
            if (ft->kind == GM_K_UNION) {
                /* An enum's value is its tag at the tag offset. */
                gm_store_u128(tmp + ft->tag_offset, ft->tag_size, raw);
            } else {
                gm_store_u128(tmp, ft->size, raw);
            }
            gm_format(out, ft, tmp, false);
        }
        gm_fmt_ch(out, ')');
        break;
    }
    }
}

GM_API size_t gm_format_view(gm_buf *b, uint8_t *scratch, const gm_type *t, const void *vp, const void **data) {
    const uint8_t *v = (const uint8_t *)vp;
    switch (t->kind) {
    case GM_K_INT:
        *data = scratch;
        return gm_int_dec((char *)scratch, t, v);
    case GM_K_BOOL:
        *data = v[0] != 0 ? "true" : "false";
        return v[0] != 0 ? 4 : 5;
    case GM_K_SLICE:
        if (t->elem->kind == GM_K_INT && t->elem->bits == 8 && !t->elem->is_signed) {
            const uint8_t *bytes;
            memcpy(&bytes, v, sizeof bytes);
            *data = bytes;
            return (size_t)gm_load_ptr(v + sizeof(void *));
        }
        break;
    default: break;
    }
    gm_format(b, t, v, true);
    *data = b->data;
    return b->len;
}

GM_API _Noreturn void gm_trap_unwrap(const gm_type *t, const void *v, const char *file, uint32_t line, uint32_t col) {
    gm_buf b = {0};
    gm_buf_push(&b, "unwrap of error value ", 22);
    gm_format(&b, t, v, false);
    gm_trap_bytes(b.data, b.len, file, line, col);
}
#endif

/* ---- format specs (spec §21.6.1) ----------------------------------------------- */

/* Writes head and body padded to the spec's width, counted in Unicode scalar values. */
static void gm_spec_pad(gm_buf *out, const char *head, size_t hn, const uint8_t *body, size_t bn,
                        const gm_spec *s, bool number) {
    size_t len = 0;
    for (size_t i = 0; i < hn; i++) len += ((uint8_t)head[i] & 0xc0) != 0x80;
    for (size_t i = 0; i < bn; i++) len += (body[i] & 0xc0) != 0x80;
    size_t gap = s->width > len ? s->width - len : 0, before, after;
    if (s->zero) {
        gm_buf_push(out, head, hn);
        for (size_t i = 0; i < gap; i++) gm_fmt_ch(out, '0');
        gm_buf_push(out, body, bn);
        return;
    }
    switch (s->align) {
    case 1: before = 0, after = gap; break;
    case 2: before = gap, after = 0; break;
    case 3: before = gap / 2, after = gap - gap / 2; break;
    default: before = number ? gap : 0, after = number ? 0 : gap; break;
    }
    for (size_t i = 0; i < before; i++) gm_fmt_ch(out, (char)s->fill);
    gm_buf_push(out, head, hn);
    gm_buf_push(out, body, bn);
    for (size_t i = 0; i < after; i++) gm_fmt_ch(out, (char)s->fill);
}

/* The magnitude of an integer in base 2^shift (2, 8 or 16) into body; returns whether it is
 * negative. */
static bool gm_spec_radix(gm_buf *body, const gm_type *t, const uint8_t *p, unsigned shift, bool upper) {
    size_t n = t->size;
    uint8_t mbuf[16], *m = mbuf; /* integers have at most 128 bits */
    /* Work on the little-endian bytes of the value. */
    for (size_t i = 0; i < n; i++) m[i] = *gm_ibp(p, n, i);
    unsigned bits = t->bits;
    /* Clear the bits above the width. */
    for (size_t i = 0; i < n; i++) {
        size_t lo = i * 8;
        if (lo >= bits) m[i] = 0;
        else if (lo + 8 > bits) m[i] &= (uint8_t)((1u << (bits - lo)) - 1);
    }
    bool neg = t->is_signed && bits > 0 && ((m[(bits - 1) / 8] >> ((bits - 1) % 8)) & 1);
    if (neg) {
        unsigned carry = 1;
        for (size_t i = 0; i < n; i++) {
            unsigned v = (uint8_t)~m[i] + carry;
            m[i] = (uint8_t)v;
            carry = v >> 8;
        }
        for (size_t i = 0; i < n; i++) {
            size_t lo = i * 8;
            if (lo >= bits) m[i] = 0;
            else if (lo + 8 > bits) m[i] &= (uint8_t)((1u << (bits - lo)) - 1);
        }
    }
    const char *dig = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    size_t ndig = (bits + shift - 1) / shift;
    bool started = false;
    for (size_t d = ndig; d > 0; d--) {
        size_t bit = (d - 1) * shift;
        unsigned v = 0;
        for (unsigned k = 0; k < shift; k++) {
            size_t b = bit + k;
            if (b < (size_t)n * 8) v |= (unsigned)((m[b / 8] >> (b % 8)) & 1) << k;
        }
        if (v != 0) started = true;
        if (started) gm_fmt_ch(body, dig[v]);
    }
    if (!started) gm_fmt_ch(body, '0');
    return neg;
}

/* Rewrites printf's exponent ("e+05", "e-07") at the end of body, after its offset `from`,
 * in the display style ("e5", "e-7"). */
static void gm_spec_exp(gm_buf *body, size_t from) {
    size_t e = from;
    while (body->data[e] != 'e') e++;
    int x = 0;
    for (size_t i = e + 2; i < body->len; i++) x = x * 10 + (body->data[i] - '0');
    if (body->data[e + 1] == '-') x = -x;
    body->len = e;
    char tmp[16];
    int k = snprintf(tmp, sizeof tmp, "e%d", x);
    gm_buf_push(body, tmp, (size_t)k);
}

/* Appends n bytes of unspecified content to b; returns the first. */
static char *gm_buf_extend(gm_buf *b, size_t n) {
    size_t at = b->len;
    gm_buf_push(b, NULL, 0);
    for (size_t i = 0; i < n; i++) gm_fmt_ch(b, 0);
    return (char *)b->data + at;
}

#ifdef GM_SAFE
GM_API void gm_format_spec(gm_buf *out, const gm_type *t, gm_sview sv, const gm_spec *s) {
    const uint8_t *v = sv.p;
#else
GM_API void gm_format_spec(gm_buf *out, const gm_type *t, const void *vp, const gm_spec *s) {
    const uint8_t *v = (const uint8_t *)vp;
#endif
    /* An integer kind (d x X o b) on an array or slice of integers applies to each element. */
    bool int_kind = (s->kind >= 1 && s->kind <= 4) || s->kind == 7;
    if (int_kind && (t->kind == GM_K_ARRAY || t->kind == GM_K_SLICE) && t->elem->kind == GM_K_INT) {
        const uint8_t *data = v;
        uint64_t n = t->len;
        if (t->kind == GM_K_SLICE) {
            n = gm_load_ptr(v + sizeof(void *));
#ifdef GM_SAFE
            data = gm_sview_slice(sv, n, t->elem->size).p;
#else
            memcpy(&data, v, sizeof data);
#endif
        }
        gm_fmt_ch(out, '[');
        for (uint64_t i = 0; i < n; i++) {
            if (i > 0) gm_fmt_str(out, ", ");
#ifdef GM_SAFE
            gm_format_spec(out, t->elem, (gm_sview){data + i * t->elem->size, NULL, 0}, s);
#else
            gm_format_spec(out, t->elem, data + i * t->elem->size, s);
#endif
        }
        gm_fmt_ch(out, ']');
        return;
    }
    gm_buf body = {0};
    bool neg = false, finite = true, nan = false, number = true;
    if (t->kind == GM_K_INT) {
        if (s->kind >= 1 && s->kind <= 4) {
            unsigned shift = s->kind <= 2 ? 4 : s->kind == 3 ? 3 : 1;
            neg = gm_spec_radix(&body, t, v, shift, s->kind == 2);
        } else {
            gm_fmt_int(&body, t, v);
            if (body.len > 0 && body.data[0] == '-') {
                neg = true;
                memmove(body.data, body.data + 1, --body.len);
            }
        }
    } else if (t->kind == GM_K_FLOAT) {
        double x;
        if (t->bits == 16) {
            uint16_t h;
            memcpy(&h, v, 2);
            x = gm_f16_to_f64(h);
        } else if (t->bits == 32) {
            float f;
            memcpy(&f, v, 4);
            x = (double)f;
        } else {
            memcpy(&x, v, 8);
        }
        nan = __builtin_isnan(x);
        finite = !nan && !__builtin_isinf(x);
        neg = !nan && __builtin_signbit(x);
        double a = __builtin_fabs(x);
        if (nan) {
            gm_fmt_str(&body, "nan");
        } else if (!finite) {
            gm_fmt_str(&body, "inf");
        } else if (s->kind == 5 && s->precision >= 0) {
            int k = snprintf(NULL, 0, "%.*e", s->precision, a);
            size_t from = body.len;
            snprintf(gm_buf_extend(&body, (size_t)k + 1), (size_t)k + 1, "%.*e", s->precision, a);
            body.len--;
            gm_spec_exp(&body, from);
        } else if (s->kind == 5) {
            if (a == 0) {
                gm_fmt_str(&body, "0e0");
            } else {
                char digits[24], tmp[16];
                int e;
                gm_shortest(a, t->bits, digits, &e);
                gm_fmt_ch(&body, digits[0]);
                if (digits[1] != '\0') {
                    gm_fmt_ch(&body, '.');
                    gm_fmt_str(&body, digits + 1);
                }
                int k = snprintf(tmp, sizeof tmp, "e%d", e);
                gm_buf_push(&body, tmp, (size_t)k);
            }
        } else if (s->precision >= 0) {
            int k = snprintf(NULL, 0, "%.*f", s->precision, a);
            snprintf(gm_buf_extend(&body, (size_t)k + 1), (size_t)k + 1, "%.*f", s->precision, a);
            body.len--;
        } else {
            uint8_t pos[8];
            if (t->bits == 16) {
                uint16_t h = gm_f64_to_f16(a);
                memcpy(pos, &h, 2);
            } else if (t->bits == 32) {
                float f = (float)a;
                memcpy(pos, &f, 4);
            } else {
                memcpy(pos, &a, 8);
            }
            gm_fmt_float(&body, t, pos);
        }
    } else {
        number = false;
#ifdef GM_SAFE
        gm_format(&body, t, sv, s->kind != 6);
#else
        gm_format(&body, t, v, s->kind != 6);
#endif
        gm_spec_pad(out, "", 0, body.data, body.len, s, false);
        gm_buf_free(&body);
        return;
    }
    char head[4];
    size_t hn = 0;
    if (neg) head[hn++] = '-';
    else if (s->plus && !nan) head[hn++] = '+';
    if (s->alt) {
        head[hn++] = '0';
        head[hn++] = s->kind <= 2 ? 'x' : s->kind == 3 ? 'o' : 'b';
    }
    if (s->zero && !finite) {
        gm_spec s2 = *s;
        s2.zero = 0;
        s2.align = 2;
        gm_spec_pad(out, head, hn, body.data, body.len, &s2, number);
    } else {
        gm_spec_pad(out, head, hn, body.data, body.len, s, number);
    }
    gm_buf_free(&body);
}

