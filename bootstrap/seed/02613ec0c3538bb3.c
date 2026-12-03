#define GM_RT_SEPARATE 1
#define GM_RT_PROGRAM 1
/* The runtime of programs compiled by the Gamma C back end.
 *
 * The runtime is linked into a program in one of two ways. Normally the compiler
 * emits one C translation unit: this header, gm_rt.c, then the generated code, and
 * everything here is `static` so the unit is self-contained (and the optimizer sees
 * the whole program). With GM_RT_SEPARATE defined, this header and gm_rt.c are
 * compiled on their own into an object that is reused across programs, and the
 * generated code includes only this header: the declarations marked GM_API and
 * GM_API_VAR then have external linkage. The generated code also defines GM_RT_PROGRAM,
 * which leaves out the system headers that only gm_rt.c needs.
 * GNU C11 is required (statement expressions, zero-size arrays, __int128,
 * __builtin_*_overflow).
 */
#ifndef GM_RT_H
#define GM_RT_H

#ifdef GM_FREESTANDING
/* A freestanding target (spec 3.7.1): no operating system and no C library beyond the
 * functions every freestanding toolchain provides (memcpy, memmove, memset, memcmp). The
 * parts of the runtime that need an operating system are left out, and there is one thread
 * of execution. */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>
void *memcpy(void *, const void *, size_t);
void *memmove(void *, const void *, size_t);
void *memset(void *, int, size_t);
int memcmp(const void *, const void *, size_t);
#define strlen gm_strlen
static inline size_t gm_strlen(const char *s) {
    size_t n = 0;
    while (s[n]) n++;
    return n;
}
#define snprintf gm_snprintf
static int gm_snprintf(char *dst, size_t cap, const char *fmt, ...);
#define GM_TLS
/* The context switch is private to the object: only the program's exports are symbols. */
#define GM_ASM_GLOBL ".local "
#else
#define GM_ASM_GLOBL ".globl "
#if defined(__wasi__)
/* WASI (wasm32-wasi): a hosted target with files, clocks, arguments and the environment,
 * but no threads, child processes, sockets or signals; the runtime's functions for those
 * report IoError.Unsupported. There is one thread of execution, and fibers switch stacks
 * through Binaryen's Asyncify transformation, which the compiler applies to the module
 * (see "context switching" in gm_rt.c). */
#define GM_WASI 1
#define GM_TLS
#else
#define GM_TLS _Thread_local
#endif

#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* pthread_getattr_np */
#endif

#if defined(_WIN32)
/* The Windows API level of the runtime (WaitOnAddress, GetCurrentThreadStackLimits), set
 * before any system header fixes a lower one. */
#if defined(_WIN32_WINNT) && _WIN32_WINNT < 0x0A00
#undef _WIN32_WINNT
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#endif

#if defined(GM_RT_PROGRAM) && defined(GM_RT_SEPARATE)
/* The generated code of a program that is linked with the separately compiled runtime
 * needs only the declarations below, which use nothing from the operating system's headers;
 * parsing those would take the C compiler about as long as a small program (on Windows,
 * where every unit of a split build would parse <windows.h> and Winsock, much longer). */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#else
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#ifndef GM_WASI
#include <signal.h>
#endif
#include <sys/types.h>
#include <sys/stat.h>
#if defined(_WIN32)
/* Windows (MinGW-w64): the Win32 API and Winsock 2 stand in for the POSIX headers. */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
#include <io.h>
#include <direct.h>
#include <process.h>
#include <bcrypt.h>
#elif defined(GM_WASI)
#include <unistd.h>
#include <dirent.h>
#else
#include <unistd.h>
#include <dirent.h>
#include <sys/socket.h>
#include <netdb.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <sched.h>
#include <poll.h>
#include <sys/wait.h>
#include <sys/ioctl.h>
#if defined(__linux__) && !defined(__FILC__)
#include <sys/syscall.h>
#endif
/* glibc's posix_spawn starts a child without copying the parent's address space (clone with
 * CLONE_VM | CLONE_VFORK), reports a failed exec, and can change the child's directory
 * (2.29): Proc.spawn uses it instead of fork, which costs time in proportion to the
 * parent's memory. */
#if defined(__GLIBC__) && !defined(__FILC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 29))
#define GM_POSIX_SPAWN 1
#include <spawn.h>
#endif
#endif
#endif /* GM_RT_PROGRAM */
#endif /* GM_FREESTANDING */

/* GM_API: the linkage of the runtime's functions (and of its variables' definitions);
 * GM_API_VAR: of the declarations of its variables here. */
#ifdef GM_RT_SEPARATE
#define GM_API
#define GM_API_VAR extern
#else
#define GM_API static
#define GM_API_VAR static
#endif

/* GM_HUGE_FN: marks a generated function with an enormous body (a very long chain of
 * operations). GCC's points-to analysis and jump threading take time that grows much
 * faster than such a function, so they are switched off for it. */
#if defined(__GNUC__) && !defined(__clang__)
#define GM_HUGE_FN __attribute__((optimize("no-tree-pta", "no-thread-jumps")))
#else
#define GM_HUGE_FN
#endif

/* GM_LONG_FN: marks a generated function with a very long body (thousands of operations,
 * such as a long chain). From LLVM 19 on, Clang's early common-subexpression pass asks for
 * the known bits of values through the selects and checks of such a body at a cost that
 * grows with its length, so the whole function takes time that grows about with the cube
 * of its length (minutes for ten thousand links, hours for fifty thousand). Such a function
 * is compiled without optimization there. Apple numbers its Clang differently: Apple clang
 * 17 is the first based on LLVM 19. */
#if defined(__clang__) && ((defined(__apple_build_version__) && __clang_major__ >= 17) || \
                           (!defined(__apple_build_version__) && __clang_major__ >= 19))
#define GM_LONG_FN __attribute__((optnone, noinline))
#else
#define GM_LONG_FN
#endif

#define GM_XSTR(x) GM_STR(x)
#define GM_STR(x) #x
/* The assembler name of C symbol `s` (macOS prefixes an underscore). */
#define GM_SYM(s) GM_XSTR(__USER_LABEL_PREFIX__) s

/* ---- byte order ------------------------------------------------------------
 *
 * Integers (of up to 128 bits) are stored as one number in the target's byte order. Code
 * that addresses the bytes of an integer goes through gm_ibp, which names the i-th least
 * significant byte, so it does not depend on the order. */
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define GM_BIG_ENDIAN 1
#else
#define GM_BIG_ENDIAN 0
#endif

/* The i-th least significant byte of the integer of `size` bytes at p. */
static inline uint8_t *gm_ibp(const void *p, size_t size, size_t i) {
    uint8_t *b = (uint8_t *)p;
    if (!GM_BIG_ENDIAN) return b + i;
    return b + (size - 1 - i);
}

/* The unsigned integer of `size` (at most 16) bytes at p. */
static inline unsigned __int128 gm_load_u128(const void *p, size_t size) {
    unsigned __int128 v = 0;
    for (size_t i = size; i > 0; i--) v = (v << 8) | *gm_ibp(p, size, i - 1);
    return v;
}

/* Stores the low `size` (at most 16) bytes of v at p. */
static inline void gm_store_u128(void *p, size_t size, unsigned __int128 v) {
    for (size_t i = 0; i < size; i++) *gm_ibp(p, size, i) = (uint8_t)(v >> (8 * i));
}

/* a * b on __int128, wrapping, into *r; returns whether the product overflowed. Clang
 * turns __builtin_mul_overflow on signed __int128 into a call of compiler-rt's __muloti4,
 * which libgcc (the library Linux links) lacks: this uses 64 x 64-bit products only. */
static inline bool gm_mul_ovf_i128(__int128 a, __int128 b, __int128 *r) {
    unsigned __int128 ua = a < 0 ? -(unsigned __int128)a : (unsigned __int128)a;
    unsigned __int128 ub = b < 0 ? -(unsigned __int128)b : (unsigned __int128)b;
    uint64_t ah = (uint64_t)(ua >> 64), al = (uint64_t)ua, bh = (uint64_t)(ub >> 64), bl = (uint64_t)ub;
    bool o = ah != 0 && bh != 0;
    unsigned __int128 c1 = (unsigned __int128)ah * bl, c2 = (unsigned __int128)al * bh;
    unsigned __int128 cross = c1 + c2;
    if ((c1 >> 64) || (c2 >> 64) || (cross >> 64)) o = true;
    unsigned __int128 lo = (unsigned __int128)al * bl;
    unsigned __int128 m = lo + (cross << 64);
    if (m < lo) o = true;
    bool neg = (a < 0) != (b < 0);
    unsigned __int128 lim = (unsigned __int128)1 << 127;
    if (neg ? m > lim : m >= lim) o = true;
    *r = (__int128)(neg ? -m : m);
    return o;
}

/* ---- memory helpers ------------------------------------------------------ */

/* GM_LD loads a value of C type T from address p (any alignment); GM_ST stores the value
 * v of C type T at address p. Under Fil-C a memcpy is a call into its runtime, and one
 * on a local makes the local escape to the heap, so they are typed accesses through a
 * packed struct (alignment 1, any type may alias) instead. */
#ifdef __FILC__
#define GM_UNALIGNED(T, p) (((struct __attribute__((packed, may_alias)) { T v; } *)(p))->v)
#define GM_LD(T, p) ({ T gm_ld_v_ = GM_UNALIGNED(T, p); gm_ld_v_; })
#define GM_ST(T, p, v) do { T gm_st_v_ = (v); GM_UNALIGNED(T, p) = gm_st_v_; } while (0)
#else
#define GM_LD(T, p) ({ T gm_ld_v_; memcpy(&gm_ld_v_, (const void *)(p), sizeof(T)); gm_ld_v_; })
#define GM_ST(T, p, v) do { T gm_st_v_ = (v); memcpy((void *)(p), &gm_st_v_, sizeof(T)); } while (0)
#endif
/* The value v as C type T of the same size: a blob as its mirror or back. */
#define GM_CONV(T, v) ({ union { __typeof__(v) s; T d; } gm_cv_u_; gm_cv_u_.s = (v); gm_cv_u_.d; })
/* Round half to even. The MinGW C library lacks roundeven; rint does it in the default
 * rounding mode, which programs never change. */
#ifdef _WIN32
#define GM_ROUNDEVEN(x) __builtin_rint(x)
#else
#define GM_ROUNDEVEN(x) __builtin_roundeven(x)
#endif
/* `#fast_math` functions: float contraction and reassociation are permitted (§5.3). */
#if defined(__clang__)
#define GM_FAST_MATH_ATTR
#define GM_FAST_MATH_BODY _Pragma("clang fp contract(fast) reassociate(on)")
#else
#define GM_FAST_MATH_ATTR __attribute__((optimize("associative-math", "no-signed-zeros", "no-trapping-math", "fp-contract=fast")))
#define GM_FAST_MATH_BODY
#endif
/* Pointer arithmetic and tagging. Under Fil-C a pointer keeps its capability only while
 * it is computed as a pointer (an integer turned back into a pointer has none), so the
 * address is changed with zmkptr, which keeps the capability; elsewhere through
 * uintptr_t, whose arithmetic wraps. GM_PTR_ADD adds a byte offset (any value: a
 * negative offset wraps around). GM_PTR_TAG and GM_PTR_UNTAG set and clear a mark on a
 * function's address, and GM_PTR_TAGGED tells whether it is set: bit 0, as the generated
 * functions are aligned; on WebAssembly, where a function's "address" is its index in the
 * function table and alignment means nothing, the top bit, as no table is that large. */
#ifdef __FILC__
#include <stdfil.h>
#define GM_PTR_ADD(p, n) zmkptr((void *)(p), (unsigned long)(p) + (unsigned long)(n))
#define GM_PTR_TAG(p) zorptr((void *)(p), 1)
#define GM_PTR_UNTAG(p) zandptr((void *)(p), ~1ul)
/* An address as a pointer (`to_ptr`): it grants no access. The empty asm hides where
 * the address came from: the optimizer could fold a plain cast back into the pointer it
 * was taken from, which keeps its capability. (zmkptr(NULL, n) is no better: filcc 0.686
 * at -O1 and above drops an access through it instead of trapping.) */
#define GM_INT_TO_PTR(n) ({ uintptr_t gm_n_ = (n); __asm__("" : "+r"(gm_n_)); (void *)gm_n_; })
#else
#define GM_INT_TO_PTR(n) ((void *)(uintptr_t)(n))
#define GM_PTR_ADD(p, n) ((void *)((uintptr_t)(p) + (uintptr_t)(n)))
#ifdef __wasm__
#define GM_PTR_TAG_BIT ((uintptr_t)1 << (sizeof(uintptr_t) * 8 - 1))
#else
#define GM_PTR_TAG_BIT ((uintptr_t)1)
#endif
#define GM_PTR_TAG(p) ((void *)((uintptr_t)(p) | GM_PTR_TAG_BIT))
#define GM_PTR_UNTAG(p) ((void *)((uintptr_t)(p) & ~GM_PTR_TAG_BIT))
#endif
#ifdef __FILC__
#define GM_PTR_TAGGED(p) (((uintptr_t)(p) & 1) != 0)
#else
#define GM_PTR_TAGGED(p) (((uintptr_t)(p) & GM_PTR_TAG_BIT) != 0)
#endif
/* Rounds a double to the nearest binary16 (ties to even); returns its bits. */
static inline uint16_t gm_f64_to_f16(double x) {
    uint64_t bits;
    memcpy(&bits, &x, 8);
    uint16_t sign = (uint16_t)((bits >> 63) << 15);
    int exp = (int)((bits >> 52) & 0x7ff);
    uint64_t man = bits & ((1ull << 52) - 1);
    if (exp == 0x7ff) return man == 0 ? (uint16_t)(sign | 0x7c00) : (uint16_t)(sign | 0x7e00);
    if (exp == 0) return sign;
    int e = exp - 1023;
    int he = e + 15;
    if (he >= 1) {
        if (he >= 0x1f) return (uint16_t)(sign | 0x7c00);
        uint32_t keep = (uint32_t)(man >> 42);
        uint64_t rem = man & ((1ull << 42) - 1);
        uint64_t half = 1ull << 41;
        uint32_t r = ((uint32_t)he << 10) | keep;
        if (rem > half || (rem == half && (keep & 1) == 1)) r += 1;
        return (uint16_t)(sign | r);
    }
    unsigned __int128 m = ((unsigned __int128)1 << 52) | man;
    int shift = 28 - e;
    if (shift >= 120) return sign;
    unsigned __int128 q = m >> shift;
    unsigned __int128 rem = m & (((unsigned __int128)1 << shift) - 1);
    unsigned __int128 half = (unsigned __int128)1 << (shift - 1);
    uint32_t r = (uint32_t)q;
    if (rem > half || (rem == half && (r & 1) == 1)) r += 1;
    return (uint16_t)(sign | r);
}

/* The number x converted to f16. Fil-C (as of 0.686) miscompiles the compiler's own
 * routines for converting to _Float16 (__truncdfhf2 and the like), so Fil-C builds round
 * with gm_f64_to_f16 instead (every source value converts to double exactly or, if an
 * integer, beyond f16's range either way); on x86-64 they also have the F16C
 * instructions (-mf16c) do float <-> f16 for arithmetic. */
#ifdef __FILC__
static inline _Float16 gm_f16_from(double d) {
    uint16_t h = gm_f64_to_f16(d);
    _Float16 f;
    memcpy(&f, &h, sizeof f);
    return f;
}
#define GM_F16(x) gm_f16_from((double)(x))
#else
#define GM_F16(x) ((_Float16)(x))
#endif
/* A zero value of C type T (scalar or blob). */
#define GM_ZERO(T) ((T){})

typedef struct { uint8_t b[0]; } gm_unit;

/* ---- traps ---------------------------------------------------------------- */

/* Debug builds keep a chain of the running Gamma functions: each pushes a gm_bt on entry,
 * pops it on exit, and records in it the location of each call it makes. Functions of the
 * core library have no name; backtraces leave them out. Each thread and each fiber has a
 * chain of its own; a fiber's continues into the chain of the `with` that runs it. */
typedef struct gm_bt {
    struct gm_bt *prev;
    const char *fn;
    const char *file;
    uint32_t line, col;
} gm_bt;
/* Records in the gm_bt `b` the location of the call about to be made. */
#define GM_BT_AT(b, f, l, c) ((b).file = (f), (b).line = (l), (b).col = (c))
GM_API_VAR GM_TLS gm_bt *gm_bt_top;

/* Stops the program: flushes stdout, writes "trap: <msg>\n  at <file>:<line>:<col>\n" to
 * stderr (the second line only if file is not NULL), followed in Debug builds by the calls
 * leading there, and exits with status 134. */
GM_API _Noreturn void gm_trap(const char *msg, const char *file, uint32_t line, uint32_t col);
/* As gm_trap, with a message given as bytes (not NUL-terminated). */
GM_API _Noreturn void gm_trap_bytes(const uint8_t *msg, size_t len, const char *file, uint32_t line, uint32_t col);
/* The trap of a pointer cast to a type of alignment `align` that `addr` lacks. */
GM_API _Noreturn void gm_trap_misaligned(uintptr_t addr, unsigned align, const char *file, uint32_t line, uint32_t col);
/* The traps of failed checks, which format their messages here rather than in the
 * generated code: index `i` out of bounds for length `len`; slice bounds lo..hi invalid for
 * length `len`; a shift amount `n` too large for the integer type named `ty`; a vector load
 * or store (`what`) of `lanes` lanes with a slice of `len` elements. */
GM_API _Noreturn void gm_trap_index(uint64_t i, uint64_t len, const char *file, uint32_t line, uint32_t col);
GM_API _Noreturn void gm_trap_slice(uint64_t lo, uint64_t hi, uint64_t len, const char *file, uint32_t line, uint32_t col);
GM_API _Noreturn void gm_trap_shift(uint64_t n, const char *ty, const char *file, uint32_t line, uint32_t col);
GM_API _Noreturn void gm_trap_lanes(const char *what, uint32_t lanes, uint64_t len, const char *file, uint32_t line,
                                    uint32_t col);

/* ---- growable byte buffer --------------------------------------------------- */

typedef struct { uint8_t *data; size_t len, cap; } gm_buf;
GM_API void gm_buf_push(gm_buf *b, const void *data, size_t len);
GM_API void gm_buf_free(gm_buf *b);

/* Traps: "integer overflow in `pow` (<base>^<n>)", for an integer `base` of `bits` bits
 * stored in the size of its type. */
GM_API _Noreturn void gm_trap_pow(const uint8_t *base, uint32_t bits, bool sgn, uint32_t n, const char *file,
                                  uint32_t line, uint32_t col);

/* ---- type descriptors (for formatting, spec §21.6.1) -------------------------- */

typedef enum {
    GM_K_INT,      /* bits, is_signed; storage `size` bytes, target byte order */
    GM_K_FLOAT,    /* bits: 16, 32 or 64 */
    GM_K_BOOL,
    GM_K_PTR,      /* any pointer or function pointer: printed as 0x<hex> */
    GM_K_SLICE,    /* elem; {ptr at 0, len (uintptr_t) at sizeof(void*)} */
    GM_K_ARRAY,    /* elem, len */
    GM_K_TUPLE,    /* fields (named == true: print "name: "); 1 unnamed elem prints "(x,)" */
    GM_K_OPTIONAL, /* elem = payload at offset 0; if flag_offset == GM_NICHE the payload is a
                      pointer and null is address 0, else present iff byte at flag_offset != 0 */
    GM_K_RESULT,   /* elem = ok, err; is_err iff byte at tag_offset != 0; payload at payload_offset */
    GM_K_STRUCT,   /* name, fields; fields named "_" are skipped */
    GM_K_UNION,    /* name, variants; tag (tag_size bytes, tag_signed) at tag_offset;
                      payload at payload_offset */
    GM_K_OPAQUE,   /* printed as `name` verbatim (e.g. "<handler>") */
    GM_K_BITS      /* a #bits struct: name, fields with *bit* offsets, packed into an unsigned
                      integer of `size` bytes. A field's width is 1 for GM_K_BOOL and `bits` for
                      GM_K_INT, GM_K_BITS and GM_K_UNION (the tag's width); fields named "_" are
                      skipped like a struct's */
} gm_kind;

#define GM_NICHE 0xffffffffu

typedef struct gm_type gm_type;

typedef struct {
    const char *name;     /* field / element name, or NULL for unnamed tuple elements */
    uint32_t offset;
    const gm_type *type;
} gm_field;

typedef struct {
    const char *name;
    int64_t tag;          /* the tag value (as a signed 64-bit number) */
    const gm_type *payload; /* NULL if the variant has no payload */
} gm_variant;

struct gm_type {
    gm_kind kind;
    uint32_t size, align;
    const char *name;
    uint16_t bits;
    bool is_signed;
    const gm_type *elem;
    const gm_type *err;
    uint64_t len;
    uint32_t nfields;
    const gm_field *fields;
    bool named;
    uint32_t flag_offset;
    uint32_t tag_offset, payload_offset;
    uint8_t tag_size;
    bool tag_signed;
    uint32_t nvariants;
    const gm_variant *variants;
};

/* Appends the display form of the value of type t at address v (§21.6.1). `top` is true for
 * the argument itself: a []u8 / []const u8 slice is then written raw, otherwise quoted. */
GM_API void gm_format(gm_buf *out, const gm_type *t, const void *v, bool top);
/* The display form of the value of type t at address v, as `gm_format` with `top` gives
 * it, where it already is or can cheaply be put: a string's own bytes, the digits of an
 * integer in `scratch` (GM_VIEW_SCRATCH bytes); any other value is formatted into `b`
 * (empty on entry, to be freed if it has data). Sets *data and returns the length. */
#define GM_VIEW_SCRATCH 48
GM_API size_t gm_format_view(gm_buf *b, uint8_t *scratch, const gm_type *t, const void *v, const void **data);
/* Traps: "unwrap of error value <v>", the error `v` of type `t`. */
GM_API _Noreturn void gm_trap_unwrap(const gm_type *t, const void *v, const char *file, uint32_t line, uint32_t col);

/* A placeholder's format spec (§21.6.1). align: 0 auto, 1 left, 2 right, 3 center; kind:
 * 0 display, 1 x, 2 X, 3 o, 4 b, 5 e; precision -1 when absent. */
typedef struct {
    uint8_t fill, align, plus, alt, zero, kind;
    uint32_t width;
    int32_t precision;
} gm_spec;

/* Appends the value of type t at address v as a placeholder with the spec s. */
GM_API void gm_format_spec(gm_buf *out, const gm_type *t, const void *v, const gm_spec *s);

/* A template known when the write runs (the one body that the instances of a generic
 * function share whatever their templates, §21.6.1): its n placeholders, the n + 1 pieces
 * of text around them, and for each placeholder the argument it writes and its spec (fmt,
 * NULL for the default). The tables are static data of the generated code. The field names
 * are words the runtime uses already: an exported Gamma function may not take a name that
 * the runtime uses (§19.4). */
typedef struct {
    const uint8_t *ptr;
    size_t len;
} gm_tmpl_piece;
typedef struct {
    uint32_t n;
    const gm_tmpl_piece *text;
    const uint32_t *arg;
    const gm_spec *const *fmt;
} gm_tmpl;

/* ---- ambient effects ---------------------------------------------------------- */

GM_API void gm_write_out(const uint8_t *p, size_t len);  /* buffered stdout */
GM_API void gm_write_err(const uint8_t *p, size_t len);  /* stderr, flushed */
GM_API void gm_flush(void);                              /* flushes stdout */

/* Statement coverage: `n` counters, written out at exit to the file `path` (if not NULL). */
GM_API void gm_cover_init(uint32_t n, const char *path);
GM_API_VAR uint32_t *gm_cover_counts;
#define GM_COVER(i) (gm_cover_counts != NULL ? (void)__atomic_fetch_add(&gm_cover_counts[i], 1, __ATOMIC_RELAXED) : (void)0)

/* Process arguments as a Gamma `[]const string`: returns a pointer to `argc` slices
 * ({ptr, len} pairs, each 2 * sizeof(void*) bytes). Set by gm_set_args at startup. */
GM_API void gm_set_args(int argc, char **argv);
/* The index of the test that a test binary is to run: its first argument. Without one,
 * prints its usage and returns -1. */
GM_API long gm_test_index(int argc, char **argv);
GM_API const void *gm_args(size_t *count);
/* Looks up an environment variable; returns false if unset. */
GM_API bool gm_env_var(const uint8_t *name, size_t len, const uint8_t **value, size_t *value_len);

/* ---- system services (behind the core library's default handlers, §12.9) --------- */

/* Operations that can fail return a count, or an error code: -1 - i for the i-th
 * variant of IoError other than Other, and -1000 - errno for Other(errno). */
GM_API int64_t gm_io_error(int err);
GM_API int64_t gm_sys_read(void *p, size_t n);      /* standard input */
GM_API uint64_t gm_clock_now(void);                 /* monotonic nanoseconds */
GM_API int64_t gm_clock_wall(void);                 /* Unix time in nanoseconds */
GM_API void gm_clock_sleep(uint64_t ns);
GM_API void gm_rand_fill(void *p, size_t n);
/* Files and directories: the flags of gm_fs_open, and handles that are file descriptors
 * (files; C runtime descriptors on Windows) or indexes into a table of open directories. */
enum { GM_FS_READ = 1, GM_FS_WRITE = 2, GM_FS_APPEND = 4, GM_FS_CREATE = 8, GM_FS_TRUNCATE = 16, GM_FS_EXCLUSIVE = 32 };
GM_API int64_t gm_fs_open(const void *path, size_t len, uint32_t flags);
GM_API int64_t gm_fs_close(int64_t f);
GM_API int64_t gm_fs_read(int64_t f, void *p, size_t n);
GM_API int64_t gm_fs_write(int64_t f, const void *p, size_t n);
GM_API int64_t gm_fs_seek(int64_t f, int64_t offset, uint32_t whence);
GM_API int64_t gm_fs_stat(const void *path, size_t len, void *out, size_t n);   /* size, kind (0 file, 1 directory, 2 symlink, 3 other), mtime, permission bits */
GM_API int64_t gm_fs_lstat(const void *path, size_t len, void *out, size_t n);   /* as stat; no final symlink followed */
GM_API int64_t gm_fs_remove(const void *path, size_t len);
GM_API int64_t gm_fs_rename(const void *from, size_t from_len, const void *to, size_t to_len);
GM_API int64_t gm_fs_make_dir(const void *path, size_t len);
GM_API int64_t gm_fs_remove_dir(const void *path, size_t len);
GM_API int64_t gm_fs_open_dir(const void *path, size_t len);
GM_API int64_t gm_fs_next_entry(int64_t d, void *p, size_t n);   /* length + kind * 2^32; 0 after the last */
GM_API int64_t gm_fs_close_dir(int64_t d);
GM_API int64_t gm_fs_truncate(int64_t f, uint64_t size);
GM_API int64_t gm_fs_sync(int64_t f);
GM_API int64_t gm_fs_cwd(void *p, size_t n);          /* length; EINVAL if it does not fit */
GM_API int64_t gm_fs_canonical(const void *path, size_t len, void *p, size_t n);   /* length; EINVAL if it does not fit */
GM_API int64_t gm_fs_read_link(const void *path, size_t len, void *p, size_t n);   /* length; EINVAL if it does not fit */
GM_API int64_t gm_fs_symlink(const void *target, size_t tlen, const void *path, size_t len);
GM_API int64_t gm_fs_set_mode(const void *path, size_t len, uint32_t mode);
GM_API int64_t gm_fs_set_modified(const void *path, size_t len, int64_t ns);   /* Unix nanoseconds */
GM_API void gm_env_exit(uint8_t code);                /* ends the process after flushing output */
/* TCP sockets; handles are file descriptors (SOCKET values on Windows). Host names are resolved with getaddrinfo;
 * a failed lookup is Other(0), as in the interpreter. */
GM_API int64_t gm_net_connect(const void *host, size_t len, uint16_t port);
GM_API int64_t gm_net_listen(const void *host, size_t len, uint16_t port);
GM_API int64_t gm_net_local_port(int64_t h);
GM_API int64_t gm_net_accept(int64_t h);
GM_API int64_t gm_net_send(int64_t h, const void *p, size_t n);
GM_API int64_t gm_net_recv(int64_t h, void *p, size_t n);
GM_API int64_t gm_net_close(int64_t h);
GM_API int64_t gm_net_shutdown(int64_t h, uint32_t how);   /* 0 read, 1 write, 2 both */
GM_API int64_t gm_net_set_timeouts(int64_t h, uint64_t recv_ns, uint64_t send_ns);   /* 0: none */
GM_API int64_t gm_net_peer(int64_t h, void *p, size_t n);   /* "host:port"; EINVAL if it does not fit */

/* Child processes. gm_proc_launch takes the argument vector, changes to the environment
 * ("NAME=value" sets a variable, "NAME" removes it; applied to ours, or to an empty environment
 * when flags has GM_PROC_CLEAR_ENV) and the working directory (empty: ours); the flags hold two
 * bits per standard stream (stdin from bit 0, stdout from bit 2, stderr from bit 4: 0 inherit,
 * 1 the null device, 2 a pipe), and GM_PROC_GROUP to start the child in a process group of its
 * own (POSIX; a job object on Windows), which gm_proc_kill then ends as a whole. It returns a
 * handle. gm_proc_read_out waits until a piped output
 * stream has data and reads from it: the length plus 2^32 for stderr, or 0 once both streams
 * have ended. gm_proc_wait returns the exit code, or the signal number plus 2^32. With
 * GM_PROC_PROGRAM the file to run is `program` (searched for in PATH if it has no separator)
 * instead of argv[0], which is then only the name the child sees. gm_proc_try_wait is
 * gm_proc_wait that does not block: 2^33 while the child runs; once it returns a status the
 * child is released as by gm_proc_wait. */
enum { GM_PROC_CLEAR_ENV = 64, GM_PROC_GROUP = 128, GM_PROC_PROGRAM = 256 };
GM_API int64_t gm_proc_launch(const void *argv, size_t argc, const void *env, size_t envc, const void *dir,
                              size_t dir_len, const void *program, size_t program_len, uint32_t flags);
GM_API int64_t gm_proc_write_in(int64_t h, const void *p, size_t n);
GM_API int64_t gm_proc_close_in(int64_t h);
GM_API int64_t gm_proc_read_out(int64_t h, void *p, size_t n);
GM_API int64_t gm_proc_wait(int64_t h);
GM_API int64_t gm_proc_try_wait(int64_t h);
GM_API int64_t gm_proc_kill(int64_t h);
/* gm_proc_fork starts a copy of this process (Linux with glibc; elsewhere IoError.Unsupported) whose
 * stdin is the null device and whose output streams are pipes read with gm_proc_read_out:
 * it returns 0 in the copy, which ends with gm_proc_fork_exit(status), and a handle here. */
GM_API int64_t gm_proc_fork(void);
GM_API void gm_proc_fork_exit(int32_t status);

/* ---- threads (§19.6) ----------------------------------------------------------------
 *
 * A thread runs a plain function `void f(void *arg)`. Fibers, handler contexts and the exit in
 * progress are per thread; the runtime's own shared tables are guarded by gm_rt_lock. */
/* The lock guarding the runtime's shared tables. */
GM_API void gm_rt_acquire(void);
GM_API void gm_rt_release(void);
GM_API int64_t gm_thread_spawn(void *f, void *arg);   /* a handle, or an error code */
GM_API int64_t gm_thread_join(int64_t h);
GM_API int64_t gm_thread_detach(int64_t h);
GM_API void gm_thread_yield(void);
/* Blocks while *addr == expected, until woken or the timeout (ns; negative: none) passes;
 * 0 or an error code. May return early. */
GM_API int64_t gm_futex_wait(uint32_t *addr, uint32_t expected, int64_t timeout_ns);
GM_API int64_t gm_futex_wake(uint32_t *addr, uint32_t n);   /* UINT32_MAX: all */
GM_API uint32_t gm_cpu_count(void);
/* Writes to standard output (fd 1, buffered like Out) or standard error (fd 2). */
GM_API void gm_sys_write(int32_t fd, const void *p, size_t n);
GM_API int64_t gm_term_size(int32_t fd);

/* ---- heap (behind the core library's @heap_alloc / @heap_free) ------------------ */

/* Returns NULL when out of memory. In debug builds (gm_debug != 0) the block is filled with
 * 0xAA, and gm_heap_free traps on double and invalid frees (it keeps track of live blocks). */
GM_API void *gm_heap_alloc(size_t size, size_t align);
GM_API void gm_heap_free(void *p, size_t size, size_t align, const char *file, uint32_t line, uint32_t col);
/* Debug builds: records the allocator (owner, vt) and site of the block at p (§18.3). */
GM_API void gm_alloc_tag(void *p, void *owner, void *vt, const uint8_t *file, size_t flen, uint32_t line, uint32_t col);
/* Debug builds: traps if the block at p was allocated by another allocator, and forgets it. */
GM_API void gm_alloc_check(void *p, void *owner, void *vt, const uint8_t *file, size_t flen, uint32_t line, uint32_t col,
                           const char *tfile, uint32_t tline, uint32_t tcol);
/* Nonzero in Debug builds (initially 1; set by the generated code). */
GM_API_VAR int gm_debug;
/* memset, called through a volatile pointer so that filling a frame that is about to die
 * (Debug builds) is not removed as a dead store. */
GM_API_VAR void *(*volatile gm_poison)(void *, int, size_t);
/* Nonzero in Debug, Checked and Safe builds; zero in Fast ones (set by the generated code). */
GM_API_VAR int gm_checks;

/* ---- frames, handler contexts and non-local exits ----------------------------------
 *
 * The calling convention of generated code is described in docs/architecture.md. Each
 * function's locals live in a frame struct starting with a gm_frame; handler contexts are
 * linked lists of gm_node; `break`, `continue`, `return`, `Env.exit`, `resume` and fiber
 * cancellation travel as the exit in progress, gm_unw.
 */

typedef struct gm_frame { struct gm_frame *up; uint8_t clause_lit; } gm_frame;
typedef struct gm_with gm_with;
typedef struct gm_node {
    uint32_t eff;
    uint8_t kind;               /* GM_LIT, GM_DECL or GM_NATIVE */
    void *const *clauses;       /* clause functions, by operation */
    void *env;                  /* literal: its frame; declaration: the handler value */
    struct gm_node *hctx;       /* the context clauses run in */
    gm_frame *with_frame;       /* the installing `with`, for clause exits */
    uint32_t with_label;
    void *result;               /* where a `break` from a clause stores the `with`'s value */
    gm_with *fw;                /* the installing `with … on`, or NULL (§14) */
    struct gm_node *next;
} gm_node;
enum { GM_LIT, GM_DECL, GM_NATIVE };
typedef struct { void *code; void *env; gm_node *cx; } gm_closure;
typedef struct { void *env; gm_node *cx; } gm_hval;
/* Exit kinds. GM_RESUME ends a `ctl` clause, after which its driver switches to the fiber
 * named by `resume`; GM_CANCEL unwinds a discarded fiber to its base. */
enum { GM_NONE, GM_BREAK, GM_CONTINUE, GM_RETURN, GM_EXIT, GM_RESUME, GM_CANCEL };
/* C11 memory orders, indexed by the tag of `MemoryOrder` (§19.6). */
static const int gm_ord[] = {__ATOMIC_RELAXED, __ATOMIC_ACQUIRE, __ATOMIC_RELEASE, __ATOMIC_ACQ_REL, __ATOMIC_SEQ_CST};
typedef struct { int kind; gm_frame *frame; uint32_t label; uint8_t is_err; uint8_t code; } gm_unwind;
/* Each thread has its own exit in progress (§19.6). */
GM_API_VAR GM_TLS gm_unwind gm_unw;

/* Runs entry `f` of the program under context `cx` on a thread with a large stack and
 * returns its exit status. */
GM_API int gm_run_main(int (*f)(gm_node *), gm_node *cx);
/* The same for a program that switches fibers: on WASI, that takes the fiber driver at the
 * bottom of the stack (which brings in the code of the switch, see gm_rt.c). */
GM_API int gm_run_main_fibers(int (*f)(gm_node *), gm_node *cx);
/* On WASI, run an exported function (called by `f`, which ignores its argument): the
 * _fibers variant under the fiber driver, unless one is already running below. */
GM_API void gm_run_export(int (*f)(gm_node *));
GM_API void gm_run_export_fibers(int (*f)(gm_node *));

/* The innermost handler of effect `eff` in context `cx`, or NULL. The innermost node, most
 * often the one, is looked at inline: a call is dear, under Fil-C especially. */
GM_API gm_node *gm_find_outer(gm_node *cx, uint32_t eff);
static inline gm_node *gm_find(gm_node *cx, uint32_t eff) {
    return cx == NULL || cx->eff == eff ? cx : gm_find_outer(cx->next, eff);
}
/* Whether errdefers run as the current exit leaves a block of frame `fr` (§8.8). */
GM_API bool gm_errdefer_runs(gm_frame *fr);

/* ---- fibers (§14) ------------------------------------------------------------------------
 *
 * A `with … on` runs its body on a fiber: a gm_fiber with its own stack. The code that runs
 * the `with` is the driver; it loops: switch to a fiber (gm_with_go), and when control comes
 * back, look at why (w->event). A fiber that performs a `ctl` operation suspends in
 * gm_ctl_perform; the driver then calls the clause (gm_with_clause) on its own stack. The
 * clause ends with `resume`, which sets w->next and exits with GM_RESUME, or with another
 * exit, which completes the `with`. A finished fiber switches to its driver for good
 * (gm_fiber_finish).
 *
 * Fiber structs are never freed: a pool reuses them, and each suspension increments the
 * fiber's epoch, so a continuation (fiber, epoch) that was already consumed is detected
 * even after the fiber is reused.
 */

#define GM_MIN_STACK 16384
/* Bytes at the bottom of a fiber stack kept for reporting an overflow. */
#define GM_STACK_RESERVE 8192

typedef struct gm_fiber gm_fiber;
/* A continuation: the suspended fiber and its epoch. The layout of `cont(R)`. */
typedef struct { gm_fiber *fiber; uintptr_t epoch; } gm_cont;
/* Calls a `ctl` clause for a pending perform: `req` holds the node and the arguments. */
typedef void (*gm_clause_thunk)(void *req, gm_cont k);

enum { GM_EV_PERFORM = 1, GM_EV_DONE };

struct gm_with {
    void *driver_sp;            /* the driver's saved context while a fiber runs */
    gm_fiber *suspended;        /* fibers suspended on this `with`'s operations, newest first */
    uint32_t nsuspended;
    gm_fiber *owned;            /* fibers created for this `with` */
    gm_node *body_cx;           /* the body's handler context (for @fiber) */
    uint8_t event;              /* why the driver runs again: GM_EV_PERFORM or GM_EV_DONE */
    gm_fiber *event_fiber;
    gm_fiber *next;             /* the fiber chosen by `resume` */
};

struct gm_fiber {
    void *sp;                   /* saved context while not running */
    uintptr_t limit;            /* the lowest address its frames may use (checked builds) */
    gm_with *owner;             /* the `with` it was created for */
    gm_with *susp_with;         /* while suspended: the `with` whose operation it performed */
    uintptr_t epoch;
    uint8_t state;              /* GM_FB_NEW, GM_FB_RUNNING, GM_FB_SUSPENDED or GM_FB_DONE */
    uint8_t cancel;             /* set by `cancel` before switching to it */
    uint8_t started;
    gm_fiber *susp_next, *susp_prev;
    gm_fiber *own_next;
    gm_fiber *pool_next;
    void (*start)(gm_fiber *);  /* the code it starts with */
    /* the pending perform */
    gm_clause_thunk thunk;
    gm_bt *bt;                  /* its backtrace chain while it is not running */
    void *req;
    void *res;                  /* where `resume` stores the operation's result */
    /* data for `start` */
    void *frame, *env, *fn, *arg;
    gm_node *cx, *inst;
};

enum { GM_FB_NEW, GM_FB_RUNNING, GM_FB_SUSPENDED, GM_FB_DONE };

/* Creates a fiber of `w` on the memory [stack, stack + len), which will run start(fiber).
 * `arg_size` bytes at the top of the stack are reserved for fiber->arg. Traps if the stack
 * is smaller than GM_MIN_STACK (checked). */
GM_API gm_fiber *gm_fiber_new(gm_with *w, uint8_t *stack, size_t len, void (*start)(gm_fiber *), size_t arg_size,
                              const char *file, uint32_t line, uint32_t col);
/* Registers a new fiber as suspended on `w` (made by @fiber) and returns its continuation. */
GM_API gm_cont gm_fiber_cont(gm_with *w, gm_fiber *fb);
/* Checked builds compare each frame's address with the lowest address the running stack
   may use: the fiber's limit, or the thread's (§14.1, §18). */
#if defined(__SANITIZE_ADDRESS__)
#define GM_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define GM_ASAN 1
#endif
#endif
#if defined(GM_ASAN) || defined(__FILC__)
/* AddressSanitizer may place frames on a separate "fake stack", and Fil-C allocates frames
   whose address is taken on its heap and runs fibers on stacks of its own, so frame
   addresses say nothing about the stack's depth; both report overflows themselves. */
#define GM_NO_FRAME_PROBES 1
#define GM_STACK_CHECK(p, n) ((void)(p))
#else
#if defined(GM_FREESTANDING) || defined(GM_WASI)
/* No signal handler or exception port to report an overflow: the probes in each function
   (against a fiber's limit, and on WASI the module's own stack) are all there is. */
#define GM_NO_FRAME_PROBES 1
#endif
/* `n` bounds the bytes of the function's other locals, which may lie below its frame `p`. */
#if defined(GM_FREESTANDING) || defined(GM_WASI)
#define GM_STACK_CHECK(p, n) do { if ((uintptr_t)(p) < gm_stack_limit + (uintptr_t)(n)) gm_stack_overflow(); } while (0)
#else
/* The frame address is above the function's locals where the C compiler keeps the frame
   record at the top of the frame (x86-64, s390x, Clang on AArch64): the frame and the
   temporaries must fit below it. GCC on AArch64 keeps the record at the bottom of the
   frame unless the function has a stack protector: without one, the frame is above the
   frame address already. */
#if defined(__aarch64__) && defined(__GNUC__) && !defined(__clang__) && !defined(__SSP__) && !defined(__SSP_STRONG__) && !defined(__SSP_ALL__)
#define GM_STACK_CHECK(p, n) do { (void)(p); if ((uintptr_t)__builtin_frame_address(0) < gm_stack_limit) gm_stack_overflow(); } while (0)
#else
#define GM_STACK_CHECK(p, n) do { if ((uintptr_t)__builtin_frame_address(0) < gm_stack_limit + (uintptr_t)(n) + sizeof(*(p))) gm_stack_overflow(); } while (0)
#endif
#endif
#endif
/* The probe of a function whose calls nest at most three deep, all of them direct calls of
   functions of the same kind (the code generator decides which are): none if its frame is
   small. At most four such frames, 1 KiB, then lie below the frame of the function that
   probed last, in the space kept below the limit (GM_STACK_RESERVE on a fiber). */
#define GM_SHALLOW_FRAME 256
#define GM_STACK_CHECK_SHALLOW(p, n) do { if (sizeof(*(p)) + (n) > GM_SHALLOW_FRAME) GM_STACK_CHECK(p, n); } while (0)
GM_API_VAR GM_TLS gm_fiber *gm_cur_fiber;   /* the running fiber, or NULL on the thread's stack */
GM_API_VAR GM_TLS uintptr_t gm_stack_limit;        /* of the running stack; 0 if unknown */
GM_API_VAR GM_TLS uintptr_t gm_thread_stack_limit; /* of the thread's own stack */
/* Records the stack limit of the calling thread (at the start of `main` or of a thread). */
GM_API void gm_thread_stack(void);
GM_API _Noreturn void gm_stack_overflow(void);
/* The trap of a call of function `name`, whose frame of `bytes` no stack can hold. */
GM_API _Noreturn void gm_frame_overflow(const char *name, uint64_t bytes);
/* Driver: switches to `fb` until something happens on `w` (an event). */
GM_API void gm_with_go(gm_with *w, gm_fiber *fb);
/* Driver: calls the clause for the pending perform of w->event_fiber. */
GM_API void gm_with_clause(gm_with *w);
/* Fiber: suspends on `w` until resumed (or cancelled: gm_unw.kind is then GM_CANCEL). */
GM_API void gm_ctl_perform(gm_with *w, gm_clause_thunk thunk, void *req, void *res);
/* Fiber: ends the running fiber and switches to its driver. */
GM_API _Noreturn void gm_fiber_finish(gm_fiber *fb);
/* Clause of `w`: consumes continuation *k for `resume`; returns where to store the value. */
GM_API void *gm_resume(gm_with *w, const void *k, const char *file, uint32_t line, uint32_t col);
/* Clause of `w`: consumes continuation *k and cancels its fiber (§14.5). */
GM_API void gm_cancel_cont(gm_with *w, const void *k, const char *file, uint32_t line, uint32_t col);
/* Driver: completes `w`. `crossing`: an exit from a fiber is leaving the `with`, so the
 * suspended fibers are discarded; otherwise any suspended fiber is a checked error (§14.4).
 * Then the fibers return to the pool. */
GM_API void gm_with_end(gm_with *w, bool crossing, const char *file, uint32_t line, uint32_t col);

#endif


#define GM_NOINLINE __attribute__((noinline))
/* The step of the structural hash: the state and the word, multiplied by an odd constant
   to 128 bits, whose halves are folded together, so that every bit of the result depends
   on every bit of both. */
static inline uint64_t gm_mix64(uint64_t h, uint64_t x) {
    unsigned __int128 m = (unsigned __int128)(h ^ x) * 0x9E3779B97F4A7C15ULL;
    return (uint64_t)m ^ (uint64_t)(m >> 64);
}
static inline uint64_t gm_mix128(uint64_t h, unsigned __int128 x) {
    return gm_mix64(gm_mix64(h, (uint64_t)x), (uint64_t)(x >> 64));
}
static inline uint64_t gm_mix_float(uint64_t h, double x) {
    uint64_t bits;
    if (x == 0) x = 0;
    memcpy(&bits, &x, 8);
    return gm_mix64(h, bits);
}
/* Mixes n bytes as little-endian words of eight, the last one of the bytes that are left. */
static uint64_t gm_mix_bytes(uint64_t h, const uint8_t *p, uint64_t n) {
    for (; n >= 8; p += 8, n -= 8) {
        uint64_t w;
        memcpy(&w, p, 8);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
        w = __builtin_bswap64(w);
#endif
        h = gm_mix64(h, w);
    }
    if (n > 0) {
        uint64_t w = 0;
        for (uint64_t i = 0; i < n; i++) w |= (uint64_t)p[i] << (8 * i);
        h = gm_mix64(h, w);
    }
    return h;
}
static double gm_fmin(double x, double y) {
    if (x != x) return y;
    if (y != y) return x;
    if (x == 0 && y == 0) return __builtin_signbit(x) ? x : y;
    return x < y ? x : y;
}
static double gm_fmax(double x, double y) {
    if (x != x) return y;
    if (y != y) return x;
    if (x == 0 && y == 0) return __builtin_signbit(x) ? y : x;
    return x > y ? x : y;
}
/* base ^ e by repeated squaring, wrapping at the width of T; *o is set when a product that
 * contributes to the result overflowed T (so the true result does not fit T). */
#define GM_POW_FN(name, T)                                                      \
    static T name(T b, uint64_t e, bool *o) {                                   \
        T r = 1;                                                                \
        for (;;) {                                                              \
            if ((e & 1) && __builtin_mul_overflow(r, b, &r)) *o = true;        \
            e >>= 1;                                                            \
            if (!e) return r;                                                   \
            if (__builtin_mul_overflow(b, b, &b)) *o = true;                    \
        }                                                                       \
    }
GM_POW_FN(gm_pow_u8, uint8_t)
GM_POW_FN(gm_pow_i8, int8_t)
GM_POW_FN(gm_pow_u16, uint16_t)
GM_POW_FN(gm_pow_i16, int16_t)
GM_POW_FN(gm_pow_u32, uint32_t)
GM_POW_FN(gm_pow_i32, int32_t)
GM_POW_FN(gm_pow_u64, uint64_t)
GM_POW_FN(gm_pow_i64, int64_t)
GM_POW_FN(gm_pow_u128, unsigned __int128)
static __int128 gm_pow_i128(__int128 b, uint64_t e, bool *o) {
    __int128 r = 1;
    for (;;) {
        if ((e & 1) && gm_mul_ovf_i128(r, b, &r)) *o = true;
        e >>= 1;
        if (!e) return r;
        if (gm_mul_ovf_i128(b, b, &b)) *o = true;
    }
}
/* Bit counts of the low `bits` bits of x (the caller masks the rest). */
static unsigned __int128 gm_clz(unsigned __int128 x, int bits) {
    uint64_t hi = (uint64_t)(x >> 64), lo = (uint64_t)x;
    int n = hi ? __builtin_clzll(hi) : lo ? 64 + __builtin_clzll(lo) : 128;
    return n - (128 - bits);
}
static unsigned __int128 gm_ctz(unsigned __int128 x, int bits) {
    uint64_t hi = (uint64_t)(x >> 64), lo = (uint64_t)x;
    int n = lo ? __builtin_ctzll(lo) : hi ? 64 + __builtin_ctzll(hi) : 128;
    return n < bits ? n : bits;
}
static unsigned __int128 gm_popcount(unsigned __int128 x) {
    return __builtin_popcountll((uint64_t)x) + __builtin_popcountll((uint64_t)(x >> 64));
}
static unsigned __int128 gm_bswap(unsigned __int128 x, int bits) {
    unsigned __int128 r = ((unsigned __int128)__builtin_bswap64((uint64_t)x) << 64) | __builtin_bswap64((uint64_t)(x >> 64));
    return r >> (128 - bits);
}
static unsigned __int128 gm_bitreverse(unsigned __int128 x, int bits) {
    unsigned __int128 r = 0;
    for (int i = 0; i < 4; i++) {
        uint32_t w = (uint32_t)(x >> (32 * i));
        w = ((w >> 1) & 0x55555555u) | ((w & 0x55555555u) << 1);
        w = ((w >> 2) & 0x33333333u) | ((w & 0x33333333u) << 2);
        w = ((w >> 4) & 0x0f0f0f0fu) | ((w & 0x0f0f0f0fu) << 4);
        w = __builtin_bswap32(w);
        r |= (unsigned __int128)w << (32 * (3 - i));
    }
    return r >> (128 - bits);
}
/* Rotates the low `bits` bits of x left by k (taken modulo bits). */
static unsigned __int128 gm_rotl(unsigned __int128 x, uint64_t k, int bits) {
    unsigned __int128 mask = bits == 128 ? ~(unsigned __int128)0 : (((unsigned __int128)1 << bits) - 1);
    x &= mask;
    k %= (uint64_t)bits;
    if (k == 0) return x;
    return ((x << k) | (x >> ((uint64_t)bits - k))) & mask;
}
typedef struct { _Alignas(1) uint8_t b[0]; } gm_b0_1;
typedef struct { _Alignas(8) uint8_t b[16]; } gm_b16_8;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; } gm_t66j1im9ip128;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; void * f1; void * f2; } gm_tbbqefuhv2r8h;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_t88rcucg1b7uk a[3]; } gm_t10fqegjtup5b;
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; } gm_t2i8ne5ibd7v4;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(types: usize, values: usize, fns: usize, consts: usize)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; } f1; } gm_t8588ma2cr9d7;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; gm_b16_8 f2; uint8_t f3; uint8_t f4; uint8_t pe[6]; } gm_t91vm1g0k2rpm;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t9qkh0rsooc8d v0; gm_b16_8 v1; } f1; } gm_tabb710d9mq2e;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tbbqefuhv2r8h) == 24 && _Alignof(gm_tbbqefuhv2r8h) == 8 && offsetof(gm_tbbqefuhv2r8h, f0) == 0 && offsetof(gm_tbbqefuhv2r8h, f1) == 8 && offsetof(gm_tbbqefuhv2r8h, f2) == 16, "layout of `Arm`");
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_t66j1im9ip128 f0; uint8_t f1; uint8_t pe[7]; } gm_td8hfgklo8dil;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; } f1; } gm_tftb1odc739t5;
typedef struct { gm_b16_8 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tgabaikr08mjg;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; } gm_thsh8t5u55gps;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tf5srh4mp4b3i f1; uint8_t f2; uint8_t pe[7]; } gm_tjpqvfd72o62u;
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_t3mf58gv9kf3n v1; } f1; } gm_tlr9dp305htm7;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t9qkh0rsooc8d v0; void * v1; } f1; } gm_tq7s98ihonkju;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_ts78ca2amthgu;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t10fqegjtup5b) == 12 && _Alignof(gm_t10fqegjtup5b) == 4 && offsetof(gm_t10fqegjtup5b, a) == 0, "layout of `[3]Ty`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; gm_tkn42u7na3t81 v1; } f1; } gm_t1qr0p6kln6tf;
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t2i8ne5ibd7v4) == 16 && _Alignof(gm_t2i8ne5ibd7v4) == 4 && offsetof(gm_t2i8ne5ibd7v4, f0) == 0 && offsetof(gm_t2i8ne5ibd7v4, f1) == 4, "layout of `(ty: Ty, span: Span)`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t8588ma2cr9d7) == 12 && _Alignof(gm_t8588ma2cr9d7) == 4 && offsetof(gm_t8588ma2cr9d7, f0) == 0 && offsetof(gm_t8588ma2cr9d7, f1) == 4, "layout of `Builtin`");
typedef struct { gm_tjpqvfd72o62u f0; uint8_t f1; uint8_t pe[7]; } gm_t8cc1mtbrhlpt;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_t2i8ne5ibd7v4 f0; uint8_t f1; uint8_t pe[3]; } gm_t8uadrbfpr7kk;
_Static_assert(sizeof(gm_t91vm1g0k2rpm) == 40 && _Alignof(gm_t91vm1g0k2rpm) == 8 && offsetof(gm_t91vm1g0k2rpm, f0) == 0 && offsetof(gm_t91vm1g0k2rpm, f1) == 4 && offsetof(gm_t91vm1g0k2rpm, f2) == 16 && offsetof(gm_t91vm1g0k2rpm, f3) == 32 && offsetof(gm_t91vm1g0k2rpm, f4) == 33, "layout of `NumericObligation`");
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; } gm_t9ldr1q5hn9fq;
typedef struct { gm_t8588ma2cr9d7 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_t9q8lhljes74c;
_Static_assert(sizeof(gm_tabb710d9mq2e) == 24 && _Alignof(gm_tabb710d9mq2e) == 8 && offsetof(gm_tabb710d9mq2e, f0) == 0 && offsetof(gm_tabb710d9mq2e, f1) == 8, "layout of `AllocError![]u8`");
typedef struct { void * f0; gm_th2lqbo77pvsc f1; } gm_tagc77imt2chm;
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
_Static_assert(sizeof(gm_td8hfgklo8dil) == 40 && _Alignof(gm_td8hfgklo8dil) == 8 && offsetof(gm_td8hfgklo8dil, f0) == 0 && offsetof(gm_td8hfgklo8dil, f1) == 32, "layout of `?(types: usize, values: usize, fns: usize, consts: usize)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
_Static_assert(sizeof(gm_tftb1odc739t5) == 2 && _Alignof(gm_tftb1odc739t5) == 1 && offsetof(gm_tftb1odc739t5, f0) == 0 && offsetof(gm_tftb1odc739t5, f1) == 1, "layout of `AllocError!()`");
_Static_assert(sizeof(gm_tgabaikr08mjg) == 40 && _Alignof(gm_tgabaikr08mjg) == 8 && offsetof(gm_tgabaikr08mjg, f0) == 0 && offsetof(gm_tgabaikr08mjg, f1) == 16 && offsetof(gm_tgabaikr08mjg, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_tbngattl1fo51 f0; uint8_t f1; uint8_t pe[3]; } gm_thetuhtouve7f;
_Static_assert(sizeof(gm_thsh8t5u55gps) == 20 && _Alignof(gm_thsh8t5u55gps) == 4 && offsetof(gm_thsh8t5u55gps, f0) == 0 && offsetof(gm_thsh8t5u55gps, f1) == 4 && offsetof(gm_thsh8t5u55gps, f2) == 8, "layout of `(from: Ty, to: Ty, span: Span)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tjpqvfd72o62u) == 32 && _Alignof(gm_tjpqvfd72o62u) == 8 && offsetof(gm_tjpqvfd72o62u, f0) == 0 && offsetof(gm_tjpqvfd72o62u, f1) == 8 && offsetof(gm_tjpqvfd72o62u, f2) == 24, "layout of `SoaInfo`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlr9dp305htm7) == 24 && _Alignof(gm_tlr9dp305htm7) == 8 && offsetof(gm_tlr9dp305htm7, f0) == 0 && offsetof(gm_tlr9dp305htm7, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2i8ne5ibd7v4 v0; gm_thsh8t5u55gps v1; gm_t2i8ne5ibd7v4 v2; gm_t91vm1g0k2rpm v3; } f1; } gm_tpm220j5qhjke;
_Static_assert(sizeof(gm_tq7s98ihonkju) == 16 && _Alignof(gm_tq7s98ihonkju) == 8 && offsetof(gm_tq7s98ihonkju, f0) == 0 && offsetof(gm_tq7s98ihonkju, f1) == 8, "layout of `AllocError!^HandlerDecl`");
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_ts78ca2amthgu) == 40 && _Alignof(gm_ts78ca2amthgu) == 8 && offsetof(gm_ts78ca2amthgu, f0) == 0 && offsetof(gm_ts78ca2amthgu, f1) == 8 && offsetof(gm_ts78ca2amthgu, f2) == 24, "layout of `(ty: Ty, name: string, span: Span)`");
_Static_assert(sizeof(gm_t1qr0p6kln6tf) == 12 && _Alignof(gm_t1qr0p6kln6tf) == 4 && offsetof(gm_t1qr0p6kln6tf, f0) == 0 && offsetof(gm_t1qr0p6kln6tf, f1) == 4, "layout of `LabelValue`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
_Static_assert(sizeof(gm_t8cc1mtbrhlpt) == 40 && _Alignof(gm_t8cc1mtbrhlpt) == 8 && offsetof(gm_t8cc1mtbrhlpt, f0) == 0 && offsetof(gm_t8cc1mtbrhlpt, f1) == 32, "layout of `?SoaInfo`");
typedef struct { gm_th2lqbo77pvsc f0; uint32_t f1; uint8_t f2; uint8_t p3[3]; gm_t1qr0p6kln6tf f3; uint8_t pe[4]; } gm_t8enl5g7b22jb;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t8uadrbfpr7kk) == 20 && _Alignof(gm_t8uadrbfpr7kk) == 4 && offsetof(gm_t8uadrbfpr7kk, f0) == 0 && offsetof(gm_t8uadrbfpr7kk, f1) == 16, "layout of `?(ty: Ty, at: Span)`");
_Static_assert(sizeof(gm_t9ldr1q5hn9fq) == 4 && _Alignof(gm_t9ldr1q5hn9fq) == 1 && offsetof(gm_t9ldr1q5hn9fq, f0) == 0 && offsetof(gm_t9ldr1q5hn9fq, f1) == 2, "layout of `(BinOp, BinOp)`");
_Static_assert(sizeof(gm_t9q8lhljes74c) == 32 && _Alignof(gm_t9q8lhljes74c) == 8 && offsetof(gm_t9q8lhljes74c, f0) == 0 && offsetof(gm_t9q8lhljes74c, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tagc77imt2chm) == 32 && _Alignof(gm_tagc77imt2chm) == 8 && offsetof(gm_tagc77imt2chm, f0) == 0 && offsetof(gm_tagc77imt2chm, f1) == 8, "layout of `PathPattern`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_thetuhtouve7f) == 12 && _Alignof(gm_thetuhtouve7f) == 4 && offsetof(gm_thetuhtouve7f, f0) == 0 && offsetof(gm_thetuhtouve7f, f1) == 8, "layout of `?(inclusive: bool, elem: Ty)`");
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; } gm_tngtuiuskn938;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_t08olq97rscn3 v1; void * v2; gm_tlcl4u558l6p5 v3; void * v4; gm_tagc77imt2chm v5; gm_b16_8 v6; } f1; } gm_to361lgknsu69;
_Static_assert(sizeof(gm_tpm220j5qhjke) == 48 && _Alignof(gm_tpm220j5qhjke) == 8 && offsetof(gm_tpm220j5qhjke, f0) == 0 && offsetof(gm_tpm220j5qhjke, f1) == 8, "layout of `Obligation`");
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_to361lgknsu69 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t0d02142k4tu8;
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_t8enl5g7b22jb) == 48 && _Alignof(gm_t8enl5g7b22jb) == 8 && offsetof(gm_t8enl5g7b22jb, f0) == 0 && offsetof(gm_t8enl5g7b22jb, f1) == 24 && offsetof(gm_t8enl5g7b22jb, f2) == 28 && offsetof(gm_t8enl5g7b22jb, f3) == 32, "layout of `LabelInfo`");
typedef struct { gm_t8enl5g7b22jb f0; uint8_t f1; uint8_t pe[7]; } gm_te5gbhu3us3k4;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; gm_tngtuiuskn938 v1; uint8_t v2; } f1; } gm_tkhefsnf04npe;
_Static_assert(sizeof(gm_tngtuiuskn938) == 96 && _Alignof(gm_tngtuiuskn938) == 8 && offsetof(gm_tngtuiuskn938, f0) == 0 && offsetof(gm_tngtuiuskn938, f1) == 48, "layout of `Rat`");
_Static_assert(sizeof(gm_to361lgknsu69) == 40 && _Alignof(gm_to361lgknsu69) == 8 && offsetof(gm_to361lgknsu69, f0) == 0 && offsetof(gm_to361lgknsu69, f1) == 8, "layout of `PatternKind`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
_Static_assert(sizeof(gm_t0d02142k4tu8) == 64 && _Alignof(gm_t0d02142k4tu8) == 8 && offsetof(gm_t0d02142k4tu8, f0) == 0 && offsetof(gm_t0d02142k4tu8, f1) == 8 && offsetof(gm_t0d02142k4tu8, f2) == 48, "layout of `Pattern`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tkhefsnf04npe v1; uint32_t v2; gm_ts78ca2amthgu v3; gm_t88rcucg1b7uk v4; } f1; } gm_ta6d02vm4prht;
_Static_assert(sizeof(gm_te5gbhu3us3k4) == 56 && _Alignof(gm_te5gbhu3us3k4) == 8 && offsetof(gm_te5gbhu3us3k4, f0) == 0 && offsetof(gm_te5gbhu3us3k4, f1) == 48, "layout of `?LabelInfo`");
_Static_assert(sizeof(gm_tkhefsnf04npe) == 104 && _Alignof(gm_tkhefsnf04npe) == 8 && offsetof(gm_tkhefsnf04npe, f0) == 0 && offsetof(gm_tkhefsnf04npe, f1) == 8, "layout of `Untyped`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbci5ospk5nnn v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tkn42u7na3t81 v8; gm_t88rcucg1b7uk v9; gm_t3rcjibl8kkg4 v10; gm_t08olq97rscn3 v11; uint32_t v12; gm_tcc1rq4n1avb2 v13; gm_t3877pk7lv748 v14; void * v15; gm_tbl8il92l97ut v16; gm_tlcl4u558l6p5 v17; gm_tao63pk3r18v5 v18; void * v19; void * v20; void * v21; void * v22; uint32_t v23; uint32_t v24; uint32_t v25; gm_t8ghgl2jj0qha v26; gm_trl9d7m1k5lbd v27; gm_ta612fil812pm v28; gm_t8jsc4n9vp2ib v29; gm_t9q8lhljes74c v30; gm_to76jli3bqddq v31; gm_b16_8 v32; gm_b16_8 v33; void * v34; gm_ttggq7ng4kp3p v35; void * v36; gm_tsplfr33dsvji v37; gm_t3dcoc7077t1q v38; gm_t083kd7b1kkag v39; gm_tlcl4u558l6p5 v40; gm_tkaapcii86udk v41; gm_tlcl4u558l6p5 v42; void * v43; gm_trl2khmuphncd v44; gm_t710lsrq1m8gk v45; gm_teo9d4mncjfdu v46; gm_te9hrk0u35rev v47; gm_ttggq7ng4kp3p v48; void * v49; gm_t3mf58gv9kf3n v50; void * v51; void * v52; void * v53; void * v54; gm_tandvbt63uk7n v55; gm_t710lsrq1m8gk v56; } f1; } gm_tmun1frmr8p8u;
typedef struct { gm_t1s75i08qtptd f0; gm_t0d02142k4tu8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tnrgict8sthcv;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
typedef struct { gm_t0d02142k4tu8 f0; uint8_t f1; uint8_t pe[7]; } gm_toqf51949ppls;
_Static_assert(sizeof(gm_ta6d02vm4prht) == 112 && _Alignof(gm_ta6d02vm4prht) == 8 && offsetof(gm_ta6d02vm4prht, f0) == 0 && offsetof(gm_ta6d02vm4prht, f1) == 8, "layout of `LocalBinding`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tmun1frmr8p8u f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_th7vjdre624ls;
_Static_assert(sizeof(gm_tmun1frmr8p8u) == 64 && _Alignof(gm_tmun1frmr8p8u) == 8 && offsetof(gm_tmun1frmr8p8u, f0) == 0 && offsetof(gm_tmun1frmr8p8u, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_tnrgict8sthcv) == 120 && _Alignof(gm_tnrgict8sthcv) == 8 && offsetof(gm_tnrgict8sthcv, f0) == 0 && offsetof(gm_tnrgict8sthcv, f1) == 40 && offsetof(gm_tnrgict8sthcv, f2) == 104, "layout of `PatArg`");
_Static_assert(sizeof(gm_toqf51949ppls) == 72 && _Alignof(gm_toqf51949ppls) == 8 && offsetof(gm_toqf51949ppls, f0) == 0 && offsetof(gm_toqf51949ppls, f1) == 64, "layout of `?Pattern`");
_Static_assert(sizeof(gm_th7vjdre624ls) == 88 && _Alignof(gm_th7vjdre624ls) == 8 && offsetof(gm_th7vjdre624ls, f0) == 0 && offsetof(gm_th7vjdre624ls, f1) == 8 && offsetof(gm_th7vjdre624ls, f2) == 72, "layout of `Expr`");
struct gm_fr_block_of_2gjl2i1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_block_q09sn1p {
    gm_frame h;
    void * ret;
};
struct gm_fr_bool_ty_pn2p277 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_coercion_steps_ibqvhta {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_counting_loop_s4u2ugd {
    gm_frame h;
    gm_trqfvmjtt4sij l9; /* cond */
    gm_trqfvmjtt4sij l10; /* more */
    void * ret;
};
struct gm_fr_deinit_pal9hnf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_q21h982 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_emit_dph5v1e {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_3v2gjd4_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fv6i5s8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ilis91k {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lmbdkhb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qm5tp1g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r9g5q6n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vj3ckdj_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_error_89glhjr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_error_9huj44a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_error_expr_o6qt7e2 {
    gm_frame h;
    void * ret;
};
struct gm_fr_error_ki8i3k6 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_extend_nkql463 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_for_each_value_5qklbg7 {
    gm_frame h;
    gm_tl874t2atnlh3 l4; /* span */
    gm_trqfvmjtt4sij l19; /* stmts */
    gm_trqfvmjtt4sij l35; /* items */
    gm_trqfvmjtt4sij l42; /* stmts */
    gm_trqfvmjtt4sij l48; /* stmts */
    gm_trqfvmjtt4sij l57; /* stmts */
    void * ret;
};
struct gm_fr_for_loop_b6hjsbq {
    gm_frame h;
    void * ret;
};
struct gm_fr_format_2bpp75h {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_ftgbk9j {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_h1n6lc9 {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_t00o2ec {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_format_vc9g56o {
    gm_frame h;
    gm_tabb710d9mq2e ret;
};
struct gm_fr_has_infer_3o82a0b {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_in_expr_su8ofmp {
    gm_frame h;
    gm_trqfvmjtt4sij l20; /* vals */
    gm_trqfvmjtt4sij l29; /* members */
    gm_trqfvmjtt4sij l30; /* etys */
    gm_trqfvmjtt4sij l42; /* lets */
    gm_trqfvmjtt4sij l59; /* items */
    gm_trqfvmjtt4sij l60; /* jts */
    gm_trqfvmjtt4sij l66; /* stmts */
    void * ret;
};
struct gm_fr_increment_12n73t5 {
    gm_frame h;
    gm_trcmmd12cefb1 ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_join_members_97aedtg {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* all */
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_list_58nr42v_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_6l26q4a {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ir0h3tc_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nof7vfj {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s1kpkpr {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ttksl9g {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_v5d1o9b_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_local_44kdsq2 {
    gm_frame h;
    void * ret;
};
struct gm_fr_local_i91hglv {
    gm_frame h;
    void * ret;
};
struct gm_fr_loop_with_pattern_d8vl0mj {
    gm_frame h;
    gm_t0d02142k4tu8 l8; /* pat_ast */
    gm_trqfvmjtt4sij l9; /* args */
    gm_t0d02142k4tu8 l12; /* p */
    gm_trqfvmjtt4sij l14; /* binds */
    gm_trqfvmjtt4sij l20; /* arms */
    gm_trqfvmjtt4sij l22; /* stmts */
    void * ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_pop_570g79n {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_pop_8sodrk9 {
    gm_frame h;
    gm_td8hfgklo8dil ret;
};
struct gm_fr_pop_dt2bd2s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* x */
    gm_tqetrgo0q24b5 ret;
};
struct gm_fr_pop_ruvva9t {
    gm_frame h;
    gm_t8enl5g7b22jb l2; /* x */
    gm_te5gbhu3us3k4 ret;
};
struct gm_fr_pop_scope_g5j7o4e {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_7koe9lk {
    gm_frame h;
    gm_tpm220j5qhjke l1; /* x */
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_bpovr2k_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_d6c76ud_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_d943vgp_2 {
    gm_frame h;
    gm_th7vjdre624ls l1; /* x */
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_eb7kbhp_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_l74t9rq {
    gm_frame h;
    gm_tnrgict8sthcv l1; /* x */
    gm_tftb1odc739t5 ret;
};
struct gm_fr_push_pf02nv6 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_range_loop_44fv3au {
    gm_frame h;
    gm_tl874t2atnlh3 l6; /* span */
    gm_trqfvmjtt4sij l11; /* stmts */
    gm_trqfvmjtt4sij l14; /* stop */
    gm_trqfvmjtt4sij l15; /* more */
    gm_trqfvmjtt4sij l16; /* parts */
    gm_trqfvmjtt4sij l18; /* cond */
    void * ret;
};
struct gm_fr_range_test_tqcppmu {
    gm_frame h;
    gm_t88rcucg1b7uk l5; /* ty */
    gm_tl874t2atnlh3 l8; /* span */
    uint32_t l10; /* tmp */
    gm_trqfvmjtt4sij l14; /* stmts */
    void * ret;
};
struct gm_fr_regrow_4bta8ne_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_5719f1b {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_emnjbt3 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_h08har5_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_h9tbucc_2 {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_regrow_t5pgl2t {
    gm_frame h;
    gm_tftb1odc739t5 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_restore_scope_edqq1v8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_show_8uijkbs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_fsnl6fa {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_slice_5dt9121 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_temp_ilbvj8q {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_truncate_7r782uc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_daelje0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_dsb08pk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_upeumbt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tuple_elem_join_om8llaj {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_tuple_l3i6trt {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_x_dmu97o4 {
    gm_frame h;
    void * ret;
};
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbqb4gb1d92(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_array_th8sdi3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_block_expected_bv4ukm2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_block_q09sn1p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
__attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_counting_loop_s4u2ugd(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint32_t a3, gm_t88rcucg1b7uk a4, void * a5, void * a6);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_3l5mhoj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_binds_rk1ncsj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_deinit_pal9hnf(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_q21h982(void * a0);
__attribute__((aligned(4))) void gm_f_early_fallback_error_4lq49mb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fv6i5s8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ilis91k(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qm5tp1g(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r9g5q6n(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
__attribute__((aligned(4))) uint8_t gm_f_eq_allowed_d841u9b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_extend_nkql463(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_for_each_value_5qklbg7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_for_iterator_cc5qo7n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_for_loop_b6hjsbq(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_forget_label_breaks_vl4mn72(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_format_2bpp75h(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void gm_f_format_fdoda7b(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_ftgbk9j(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_h1n6lc9(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void gm_f_format_roumpdn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_format_t00o2ec(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_format_vc9g56o(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_has_spread_bndtpd6(gm_b16_8 a0);
__attribute__((aligned(4))) void * gm_f_in_expr_su8ofmp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_in_patterns_mi6p7hb(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_increment_12n73t5(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_irrefutable_lpkmeii(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_is_pattern_operand_p51tban(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_is_positional_array_6sufsk8(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_join_members_97aedtg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_join_type_cck70vp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6l26q4a(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ttksl9g(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void * gm_f_local_44kdsq2(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void * gm_f_local_i91hglv(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_loop_with_pattern_d8vl0mj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_b16_8 a4, void * a5);
__attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_tq7s98ihonkju gm_f_new_dsbahke(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_label_3207tcb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2, gm_t1qr0p6kln6tf a3);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_note_embedded_read_65rhfav(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_packed_place_5ck3439(void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_pattern_5gn6kid(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4);
__attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_place_mutability_0tlm4g8(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_8sodrk9(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_dt2bd2s(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_ruvva9t(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_pop_scope_g5j7o4e(void * a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_7koe9lk(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_bpovr2k_2(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d6c76ud_2(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d943vgp_2(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_eb7kbhp_2(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_k3l9nic(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_l74t9rq(void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_push_o4ckdr1(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_pf02nv6(void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_scope_mu7j3lg(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_range_loop_44fv3au(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, gm_t88rcucg1b7uk a4, uint8_t a5);
__attribute__((aligned(4))) gm_thetuhtouve7f gm_f_range_of_dmmo768(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_range_test_tqcppmu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, void * a3, void * a4, gm_t88rcucg1b7uk a5, uint8_t a6, uint8_t a7, gm_tl874t2atnlh3 a8);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_4bta8ne_2(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_5719f1b(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_61fb705_2(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_emnjbt3(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_h08har5_2(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_h9tbucc_2(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_j4iu2lk(void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_raw_4ag1s1i(void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_t5pgl2t(void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_restore_scope_edqq1v8(void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_set_fallback_s66n99d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_soa_deref_uiefo9t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_soa_for_ovoqsoj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, const void * a3);
__attribute__((aligned(4))) void gm_f_soa_of_jufdcj2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_to_c2nvemb(gm_cseahvg8v7p0vs a0, gm_cseahvg8v7p0vs a1);
inline __attribute__((aligned(4))) void gm_f_truncate_7r782uc(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_daelje0(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_dsb08pk(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_upeumbt(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_tuple_elem_join_om8llaj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_tuple_l3i6trt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unify_operands_5sp7j1j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_using_slice_792h6nm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void * gm_f_x_dmu97o4(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern uint8_t gm_kjm99s387um[40] __attribute__((aligned(8)));
extern const uint8_t gm_s5958kaiuh54g[84];
extern const uint8_t gm_sa4nk3mrdf2d0[36];
extern const uint8_t gm_sg50kn7lo9hgn[86];
extern const uint8_t gm_sg8s3e7n1hsck[34];
extern const uint8_t gm_shv1k5m05egbe[6];
extern const uint8_t gm_skue5huof65fj[80];
extern const uint8_t gm_sl4ns6hobicht[6];
extern const uint8_t gm_smdscldu1a8hg[42];
extern const uint8_t gm_so4bvja70211d[63];
extern const uint8_t gm_so4k586t2v79t[64];
extern const uint8_t gm_sp1srk1sv0crk[52];
extern const uint8_t gm_sp6ona76fn0di[13];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_srclfnv05vuf0b8[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ssk8mqd1u6nn7[52];
extern const uint8_t gm_su22guvkav5b5[21];
extern const gm_tmpl gm_tplaggdk85jgg2m;
extern const gm_tmpl gm_tplb2ihdc8dbskd;
extern const gm_tmpl gm_tplkun0h8smcrq9;
extern const gm_tmpl gm_tpllqboe50ngs7g;
extern const gm_tmpl gm_tplvqpq1chrhvno;
extern const gm_type gm_tyo86ks9qkvt;
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eqbqb4gb1d92(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)1) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)2) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)3) return gm_eqehhdtpeti1(a + 1, b + 1);
    return true;
}
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_block_of_2gjl2i1 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* stmts */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_l1;
    gm_tl874t2atnlh3 t6 = gm_l2;
    void * t7 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t4, t5, ((void *)0), t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t7;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_block_q09sn1p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_block_q09sn1p F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    uint8_t gm_l2; /* value */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_tkn42u7na3t81 t5;
    memset(&t5, 0, sizeof t5);
    void * t6 = gm_f_block_expected_bv4ukm2((void *)NULL, cx, NULL, t2, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t6;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_bool_ty_pn2p277 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t53at80pfdus3 t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)4ULL));
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t4;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_coercion_steps_ibqvhta F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* src */
    gm_t88rcucg1b7uk gm_l2; /* target */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_f_steps_for_768gb3b((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_deinit_pal9hnf(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_pal9hnf F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 16));
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 24) + 8));
        void * t7 = GM_LD(void *, (((uint8_t *)t6) + 16));
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, (((uint8_t *)t8) + 24));
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, ((uint8_t *)t10));
        void * t12 = t11;
        void * t13 = gm_l0;
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 16));
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)8ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 146, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))GM_PTR_UNTAG(t18))(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_fv6i5s8();
    GM_ST(gm_b16_8, ((uint8_t *)t20), t21);
    void * t22 = gm_l0;
    GM_ST(uint64_t, (((uint8_t *)t22) + 16), ((uint64_t)0ULL));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_deinit_q21h982(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_q21h982 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 16));
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    if (t4) {
        void * t5 = gm_l0;
        void * t6 = GM_LD(void *, ((((uint8_t *)t5) + 24) + 8));
        void * t7 = GM_LD(void *, (((uint8_t *)t6) + 16));
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, (((uint8_t *)t8) + 24));
        void * t10 = gm_l0;
        void * t11 = GM_LD(void *, ((uint8_t *)t10));
        void * t12 = t11;
        void * t13 = gm_l0;
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 16));
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)4ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 146, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))GM_PTR_UNTAG(t18))(t9, t12, t17, ((uint64_t)4ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_rcd2jln();
    GM_ST(gm_b16_8, ((uint8_t *)t20), t21);
    void * t22 = gm_l0;
    GM_ST(uint64_t, (((uint8_t *)t22) + 16), ((uint64_t)0ULL));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_emit_dph5v1e F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    gm_f_push_o4ckdr1(t4, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3v2gjd4_2 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_5nn7ph0 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_d914i5u F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)4ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fv6i5s8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fv6i5s8 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_g3tddrb_2 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 88)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ijtp9lo F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)1ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ilis91k(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ilis91k F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lmbdkhb_2 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qm5tp1g(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qm5tp1g F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r9g5q6n(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_r9g5q6n F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 120)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_rcd2jln F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)4ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vj3ckdj_2 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 641, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_error_89glhjr F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    gm_tl874t2atnlh3 t5 = gm_l1;
    gm_b16_8 t6 = gm_l2;
    gm_b0_1 t7 = gm_f_report_eardf07((void *)NULL, cx, NULL, t4, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_error_9huj44a F;
    void * gm_l0; /* cx */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* msg */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_b0_1 t6 = gm_f_error_89glhjr((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_error_expr_o6qt7e2 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 156u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_f_empty_slice_g3tddrb_2();
    gm_tl874t2atnlh3 t6 = gm_l1;
    gm_tmun1frmr8p8u t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)34ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 8), t5);
    void * t8 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t4, &t7, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t8;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_error_ki8i3k6 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t53at80pfdus3 t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)26ULL));
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t4;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_extend_nkql463(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_extend_nkql463 F;
    void * gm_l0; /* l */
    gm_b16_8 gm_l1; /* xs */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tftb1odc739t5 gm_l3;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint64_t r7; bool o8 = __builtin_sub_overflow(t5, t6, &r7);
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 80, 8);
    uint64_t t9 = r7;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t11 = (t9 < t10);
    if (t11) {
        void * t12 = gm_l0;
        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t14 = gm_l1;
        gm_tftb1odc739t5 t15 = gm_f_regrow_h08har5_2(t12, t13, t14);
        gm_l3 = t15;
        uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t16) {
        } else {
            gm_t9qkh0rsooc8d t17 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
            gm_tftb1odc739t5 t18;
            ((uint8_t *)&t18)[0] = 1;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t18 + 1), t17);
            F.ret = t18;
            goto gm_fret;
        }
    } else {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, ((uint8_t *)t19));
        uint64_t t21 = gm_l2;
        uint64_t t22 = gm_l2;
        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r24; bool o25 = __builtin_add_overflow(t22, t23, &r24);
        if (o25) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 84, 36);
        uint64_t t26 = r24;
        uint64_t t27 = ((uintptr_t)t26) - (uintptr_t)t21;
        gm_b16_8 t28;
        GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t20 + (uintptr_t)t21 * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
        gm_b16_8 t29 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t28) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t28)), GM_LD(void *, ((uint8_t *)&t29)), GM_LD(uintptr_t, ((uint8_t *)&t28) + 8) * 32);
    }
    void * t30 = gm_l0;
    void * t31 = gm_l0;
    void * t32 = GM_LD(void *, ((uint8_t *)t31));
    uint64_t t33 = gm_l2;
    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t r35; bool o36 = __builtin_add_overflow(t33, t34, &r35);
    if (o36) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 86, 30);
    uint64_t t37 = r35;
    uint64_t t38 = ((uintptr_t)t37) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t39;
    GM_ST(void *, (uint8_t *)&t39, (void *)(((uint8_t *)t32 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(t38));
    GM_ST(gm_b16_8, ((uint8_t *)t30), t39);
    gm_tftb1odc739t5 t40;
    GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
    ((uint8_t *)&t40)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t40 + 1), GM_ZERO(gm_b0_1));
    F.ret = t40;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_format_2bpp75h(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_2bpp75h F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so4bvja70211d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(62));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplkun0h8smcrq9), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_format_ftgbk9j(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ftgbk9j F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5958kaiuh54g));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(83));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tplb2ihdc8dbskd), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_format_h1n6lc9(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h1n6lc9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp1srk1sv0crk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tpllqboe50ngs7g), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_format_t00o2ec(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_t00o2ec F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg50kn7lo9hgn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(85));
    gm_t6j6smj7qoctu t3 = GM_LD(gm_t6j6smj7qoctu, ((uint8_t *)a0));
    gm_f_format_fdoda7b((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, &t3, ((void *)&gm_tplaggdk85jgg2m), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_format_vc9g56o(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vc9g56o F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssk8mqd1u6nn7));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_f_format_roumpdn((void *)&(*(gm_tabb710d9mq2e *)gm_out), (void *)NULL, cx, NULL, t2, ((void *)&gm_tplvqpq1chrhvno), t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_infer_3o82a0b F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 53u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 40));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 40) + 8));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    uint64_t t6 = (uint64_t)t5;
    if ((uintptr_t)t6 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t6, t4, gm_src0ih77f43mhf2, 252, 57);
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t6 * 1));
    uint8_t t8 = (uint8_t)(t7 & ((uint8_t)2ULL));
    uint8_t t9 = (!(t8 == ((uint8_t)0ULL)));
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_error_8k27gd1 F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 140u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_t53at80pfdus3 t4;
    gm_f_kind_jcnt4hm((void *)&t4, t2, GM_CONV(gm_csguankko4lmhd, t3));
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t6 = (uint8_t)((t5 == ((uint8_t)26ULL)));
    gm_t53at80pfdus3 t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)26ULL));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_jcnt4hm F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    uint64_t t6 = (uint64_t)t5;
    if ((uintptr_t)t6 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t6, t4, gm_src0ih77f43mhf2, 151, 54);
    memmove(gm_out, (((uint8_t *)t3) + (uintptr_t)t6 * 56), 56);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_58nr42v_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3v2gjd4_2();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcrgc9bkquf6nr, 13, 97);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t4);
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_6l26q4a(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6l26q4a F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ilis91k();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcrgc9bkquf6nr, 13, 97);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t4);
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcrgc9bkquf6nr, 13, 97);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t4);
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ir0h3tc_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vj3ckdj_2();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcrgc9bkquf6nr, 13, 97);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t4);
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nof7vfj F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rcd2jln();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcrgc9bkquf6nr, 13, 97);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t4);
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_s1kpkpr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s1kpkpr F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fv6i5s8();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcrgc9bkquf6nr, 13, 97);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t4);
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_ttksl9g(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ttksl9g F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r9g5q6n();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcrgc9bkquf6nr, 13, 97);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t4);
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uvfu1k1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ijtp9lo();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcrgc9bkquf6nr, 13, 97);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t4);
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_v5d1o9b_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lmbdkhb_2();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcrgc9bkquf6nr, 13, 97);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t4);
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vp1djv1_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g3tddrb_2();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcrgc9bkquf6nr, 13, 97);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t4);
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void * gm_f_local_44kdsq2(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_local_44kdsq2 F;
    uint32_t gm_l0; /* id */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t88rcucg1b7uk t2 = gm_l1;
    uint32_t t3 = gm_l0;
    gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_for_each_value_5qklbg7 *)((&F.h)->up))->l4));
    gm_tmun1frmr8p8u t5;
    memset(&t5, 0, sizeof t5);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)14ULL));
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t3);
    void * t6 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t5, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t6;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_local_i91hglv(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_local_i91hglv F;
    uint32_t gm_l0; /* id */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t88rcucg1b7uk t2 = gm_l1;
    uint32_t t3 = gm_l0;
    gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_range_loop_44fv3au *)((&F.h)->up))->l6));
    gm_tmun1frmr8p8u t5;
    memset(&t5, 0, sizeof t5);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)14ULL));
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t3);
    void * t6 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t5, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t6;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_one_08qg1op F;
    GM_STACK_CHECK(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_f_from_u64_ud13q5v((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, ((uint64_t)1ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_570g79n F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    uint32_t gm_l2; /* x */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l1 = t3;
    uint64_t t4 = gm_l1;
    uint8_t t5 = ((t4 == ((uint64_t)0ULL)));
    if (t5) {
        gm_t9805qtonbsag t6;
        memset(&t6, 0, sizeof t6);
        F.ret = t6;
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    uint64_t t10 = gm_l1;
    uint64_t r11; bool o12 = __builtin_sub_overflow(t10, ((uint64_t)1ULL), &r11);
    if (o12) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 133, 18);
    uint64_t t13 = r11;
    if ((uintptr_t)t13 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t13, t9, gm_srcrgc9bkquf6nr, 133, 10);
    uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)t8) + (uintptr_t)t13 * 4));
    gm_l2 = t14;
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t16) + 8));
    uint64_t t19 = gm_l1;
    uint64_t r20; bool o21 = __builtin_sub_overflow(t19, ((uint64_t)1ULL), &r20);
    if (o21) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 134, 26);
    uint64_t t22 = r20;
    uint64_t t23 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t24 = (uintptr_t)t22;
    if (t23 > t24 || t24 > (uintptr_t)t18) gm_trap_slice(t23, t24, t18, gm_srcrgc9bkquf6nr, 134, 15);
    uint64_t t25 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t26);
    uint32_t t27 = gm_l2;
    gm_t9805qtonbsag t28;
    GM_ST(uint8_t, (uint8_t *)&t28 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t28 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t28), t27);
    ((uint8_t *)&t28)[4] = 1;
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_8sodrk9(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_8sodrk9 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    gm_t66j1im9ip128 gm_l2; /* x */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l1 = t3;
    uint64_t t4 = gm_l1;
    uint8_t t5 = ((t4 == ((uint64_t)0ULL)));
    if (t5) {
        memset(&(*(gm_td8hfgklo8dil *)gm_out), 0, sizeof (*(gm_td8hfgklo8dil *)gm_out));
        goto gm_fdone;
    }
    {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
        uint64_t t9 = gm_l1;
        uint64_t r10; bool o11 = __builtin_sub_overflow(t9, ((uint64_t)1ULL), &r10);
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 133, 18);
        uint64_t t12 = r10;
        if ((uintptr_t)t12 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t12, t8, gm_srcrgc9bkquf6nr, 133, 10);
        memmove(((uint8_t *)&gm_l2), (((uint8_t *)t7) + (uintptr_t)t12 * 32), 32);
    }
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
    uint64_t t17 = gm_l1;
    uint64_t r18; bool o19 = __builtin_sub_overflow(t17, ((uint64_t)1ULL), &r18);
    if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 134, 26);
    uint64_t t20 = r18;
    uint64_t t21 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t22 = (uintptr_t)t20;
    if (t21 > t22 || t22 > (uintptr_t)t16) gm_trap_slice(t21, t22, t16, gm_srcrgc9bkquf6nr, 134, 15);
    uint64_t t23 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t15 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
    GM_ST(gm_b16_8, ((uint8_t *)t13), t24);
    {
        gm_t66j1im9ip128 t25 = GM_LD(gm_t66j1im9ip128, ((uint8_t *)&gm_l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_td8hfgklo8dil *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_td8hfgklo8dil *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_td8hfgklo8dil *)gm_out) + 36, 0);
        GM_ST(gm_t66j1im9ip128, ((uint8_t *)&(*(gm_td8hfgklo8dil *)gm_out)), t25);
        ((uint8_t *)&(*(gm_td8hfgklo8dil *)gm_out))[32] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_dt2bd2s(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_dt2bd2s F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l1 = t3;
    uint64_t t4 = gm_l1;
    uint8_t t5 = ((t4 == ((uint64_t)0ULL)));
    if (t5) {
        memset(&(*(gm_tqetrgo0q24b5 *)gm_out), 0, sizeof (*(gm_tqetrgo0q24b5 *)gm_out));
        goto gm_fdone;
    }
    {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
        uint64_t t9 = gm_l1;
        uint64_t r10; bool o11 = __builtin_sub_overflow(t9, ((uint64_t)1ULL), &r10);
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 133, 18);
        uint64_t t12 = r10;
        if ((uintptr_t)t12 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t12, t8, gm_srcrgc9bkquf6nr, 133, 10);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t12 * 40), 40);
    }
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
    uint64_t t17 = gm_l1;
    uint64_t r18; bool o19 = __builtin_sub_overflow(t17, ((uint64_t)1ULL), &r18);
    if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 134, 26);
    uint64_t t20 = r18;
    uint64_t t21 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t22 = (uintptr_t)t20;
    if (t21 > t22 || t22 > (uintptr_t)t16) gm_trap_slice(t21, t22, t16, gm_srcrgc9bkquf6nr, 134, 15);
    uint64_t t23 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t15 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
    GM_ST(gm_b16_8, ((uint8_t *)t13), t24);
    {
        gm_trqfvmjtt4sij t25 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out) + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out) + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out) + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out)), t25);
        ((uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out))[40] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_ruvva9t(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_ruvva9t F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l1 = t3;
    uint64_t t4 = gm_l1;
    uint8_t t5 = ((t4 == ((uint64_t)0ULL)));
    if (t5) {
        memset(&(*(gm_te5gbhu3us3k4 *)gm_out), 0, sizeof (*(gm_te5gbhu3us3k4 *)gm_out));
        goto gm_fdone;
    }
    {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
        uint64_t t9 = gm_l1;
        uint64_t r10; bool o11 = __builtin_sub_overflow(t9, ((uint64_t)1ULL), &r10);
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 133, 18);
        uint64_t t12 = r10;
        if ((uintptr_t)t12 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t12, t8, gm_srcrgc9bkquf6nr, 133, 10);
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t12 * 48), 48);
    }
    void * t13 = gm_l0;
    void * t14 = gm_l0;
    void * t15 = GM_LD(void *, ((uint8_t *)t14));
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t14) + 8));
    uint64_t t17 = gm_l1;
    uint64_t r18; bool o19 = __builtin_sub_overflow(t17, ((uint64_t)1ULL), &r18);
    if (o19) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 134, 26);
    uint64_t t20 = r18;
    uint64_t t21 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t22 = (uintptr_t)t20;
    if (t21 > t22 || t22 > (uintptr_t)t16) gm_trap_slice(t21, t22, t16, gm_srcrgc9bkquf6nr, 134, 15);
    uint64_t t23 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t15 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
    GM_ST(gm_b16_8, ((uint8_t *)t13), t24);
    {
        gm_t8enl5g7b22jb t25 = GM_LD(gm_t8enl5g7b22jb, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_te5gbhu3us3k4 *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_te5gbhu3us3k4 *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_te5gbhu3us3k4 *)gm_out) + 52, 0);
        GM_ST(gm_t8enl5g7b22jb, ((uint8_t *)&(*(gm_te5gbhu3us3k4 *)gm_out)), t25);
        ((uint8_t *)&(*(gm_te5gbhu3us3k4 *)gm_out))[48] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_pop_scope_g5j7o4e(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_scope_g5j7o4e F;
    void * gm_l0; /* cx */
    gm_t66j1im9ip128 gm_l1; /* m */
    GM_STACK_CHECK_SHALLOW(&F, 201u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_td8hfgklo8dil gm_l2;
    void * t4 = gm_l0;
    void * t5 = (void *)(((uint8_t *)t4) + 56);
    gm_tqetrgo0q24b5 t6;
    gm_f_pop_dt2bd2s((void *)&t6, t5);
    void * t7 = gm_l0;
    void * t8 = (void *)(((uint8_t *)t7) + 600);
    gm_t9805qtonbsag t9 = gm_f_pop_570g79n(t8);
    {
        {
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 640);
                gm_f_pop_8sodrk9((void *)&gm_l2, t11);
            }
            uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l2))[32] != 0);
            if (!t12) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l1), ((uint8_t *)&gm_l2), 32);
            }
            {
                void * t13 = gm_l0;
                void * t14 = GM_LD(void *, ((uint8_t *)t13));
                gm_f_restore_scope_edqq1v8(t14, &(*(gm_t66j1im9ip128 *)((uint8_t *)&gm_l1)));
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_printer_h7jigd7 F;
    void * gm_l0; /* t */
    void * gm_l1; /* out */
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    GM_ST(void *, ((uint8_t *)&(*(gm_tmm67r2c94d5j *)gm_out) + 0), t2);
    GM_ST(void *, ((uint8_t *)&(*(gm_tmm67r2c94d5j *)gm_out) + 8), t3);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_tmm67r2c94d5j *)gm_out) + 16), ((uint32_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_tmm67r2c94d5j *)gm_out) + 20), ((uint32_t)0ULL));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_7koe9lk(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_7koe9lk F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_tftb1odc739t5 gm_l3;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_qm5tp1g();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_emnjbt3(t8, ((uint64_t)1ULL), t10);
        gm_l3 = t11;
        uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t12) {
        } else {
            gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
            gm_tftb1odc739t5 t14;
            ((uint8_t *)&t14)[0] = 1;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 1), t13);
            F.ret = t14;
            goto gm_fret;
        }
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = gm_l2;
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 48), ((uint8_t *)&F.l1), 48);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t18), t26);
    gm_tftb1odc739t5 t27;
    GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
    ((uint8_t *)&t27)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t27 + 1), GM_ZERO(gm_b0_1));
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_bpovr2k_2(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_bpovr2k_2 F;
    void * gm_l0; /* l */
    gm_tbbqefuhv2r8h gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tftb1odc739t5 gm_l3;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_3v2gjd4_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_h9tbucc_2(t8, ((uint64_t)1ULL), t10);
        gm_l3 = t11;
        uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t12) {
        } else {
            gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
            gm_tftb1odc739t5 t14;
            ((uint8_t *)&t14)[0] = 1;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 1), t13);
            F.ret = t14;
            goto gm_fret;
        }
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = gm_l2;
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 24), ((uint8_t *)a1), 24);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t18), t26);
    gm_tftb1odc739t5 t27;
    GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
    ((uint8_t *)&t27)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t27 + 1), GM_ZERO(gm_b0_1));
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d6c76ud_2(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_d6c76ud_2 F;
    void * gm_l0; /* l */
    gm_trcmmd12cefb1 gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_tftb1odc739t5 gm_l3;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_h08har5_2(t8, ((uint64_t)1ULL), t10);
        gm_l3 = t11;
        uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t12) {
        } else {
            gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
            gm_tftb1odc739t5 t14;
            ((uint8_t *)&t14)[0] = 1;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 1), t13);
            F.ret = t14;
            goto gm_fret;
        }
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = gm_l2;
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 32), ((uint8_t *)&gm_l1), 32);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t18), t26);
    gm_tftb1odc739t5 t27;
    GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
    ((uint8_t *)&t27)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t27 + 1), GM_ZERO(gm_b0_1));
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_d943vgp_2(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_d943vgp_2 F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_tftb1odc739t5 gm_l3;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_61fb705_2(t8, ((uint64_t)1ULL), t10);
        gm_l3 = t11;
        uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t12) {
        } else {
            gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
            gm_tftb1odc739t5 t14;
            ((uint8_t *)&t14)[0] = 1;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 1), t13);
            F.ret = t14;
            goto gm_fret;
        }
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = gm_l2;
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 88), ((uint8_t *)&F.l1), 88);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 88)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t18), t26);
    gm_tftb1odc739t5 t27;
    GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
    ((uint8_t *)&t27)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t27 + 1), GM_ZERO(gm_b0_1));
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_eb7kbhp_2(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_eb7kbhp_2 F;
    void * gm_l0; /* l */
    gm_tlr9dp305htm7 gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_tftb1odc739t5 gm_l3;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_lmbdkhb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_4bta8ne_2(t8, ((uint64_t)1ULL), t10);
        gm_l3 = t11;
        uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t12) {
        } else {
            gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
            gm_tftb1odc739t5 t14;
            ((uint8_t *)&t14)[0] = 1;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 1), t13);
            F.ret = t14;
            goto gm_fret;
        }
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = gm_l2;
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 24), ((uint8_t *)&gm_l1), 24);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t18), t26);
    gm_tftb1odc739t5 t27;
    GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
    ((uint8_t *)&t27)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t27 + 1), GM_ZERO(gm_b0_1));
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_k3l9nic(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_k3l9nic F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_tftb1odc739t5 gm_l3;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_rcd2jln();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_j4iu2lk(t8, ((uint64_t)1ULL), t10);
        gm_l3 = t11;
        uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t12) {
        } else {
            gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
            gm_tftb1odc739t5 t14;
            ((uint8_t *)&t14)[0] = 1;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 1), t13);
            F.ret = t14;
            goto gm_fret;
        }
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = gm_l2;
    gm_t88rcucg1b7uk t18 = gm_l1;
    GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t16) + (uintptr_t)t17 * 4), t18);
    void * t19 = gm_l0;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    uint64_t t22 = gm_l2;
    uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
    uint64_t t25 = r23;
    uint64_t t26 = ((uintptr_t)t25) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t27;
    GM_ST(void *, (uint8_t *)&t27, (void *)(((uint8_t *)t21 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(t26));
    GM_ST(gm_b16_8, ((uint8_t *)t19), t27);
    gm_tftb1odc739t5 t28;
    GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
    ((uint8_t *)&t28)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t28 + 1), GM_ZERO(gm_b0_1));
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_l74t9rq(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_l74t9rq F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_tftb1odc739t5 gm_l3;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_r9g5q6n();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_t5pgl2t(t8, ((uint64_t)1ULL), t10);
        gm_l3 = t11;
        uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t12) {
        } else {
            gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
            gm_tftb1odc739t5 t14;
            ((uint8_t *)&t14)[0] = 1;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 1), t13);
            F.ret = t14;
            goto gm_fret;
        }
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = gm_l2;
    memmove((((uint8_t *)t16) + (uintptr_t)t17 * 120), ((uint8_t *)&F.l1), 120);
    void * t18 = gm_l0;
    void * t19 = gm_l0;
    void * t20 = GM_LD(void *, ((uint8_t *)t19));
    uint64_t t21 = gm_l2;
    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
    uint64_t t24 = r22;
    uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 120)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t18), t26);
    gm_tftb1odc739t5 t27;
    GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
    ((uint8_t *)&t27)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t27 + 1), GM_ZERO(gm_b0_1));
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tftb1odc739t5 gm_f_push_pf02nv6(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_push_pf02nv6 F;
    void * gm_l0; /* l */
    void * gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tftb1odc739t5 gm_l3;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_fv6i5s8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_tftb1odc739t5 t11 = gm_f_regrow_5719f1b(t8, ((uint64_t)1ULL), t10);
        gm_l3 = t11;
        uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
        if (t12) {
        } else {
            gm_t9qkh0rsooc8d t13 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 1));
            gm_tftb1odc739t5 t14;
            ((uint8_t *)&t14)[0] = 1;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t14 + 1), t13);
            F.ret = t14;
            goto gm_fret;
        }
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = gm_l2;
    void * t18 = gm_l1;
    GM_ST(void *, (((uint8_t *)t16) + (uintptr_t)t17 * 8), t18);
    void * t19 = gm_l0;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    uint64_t t22 = gm_l2;
    uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
    uint64_t t25 = r23;
    uint64_t t26 = ((uintptr_t)t25) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t27;
    GM_ST(void *, (uint8_t *)&t27, (void *)(((uint8_t *)t21 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(t26));
    GM_ST(gm_b16_8, ((uint8_t *)t19), t27);
    gm_tftb1odc739t5 t28;
    GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
    ((uint8_t *)&t28)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t28 + 1), GM_ZERO(gm_b0_1));
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_4bta8ne_2(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_4bta8ne_2 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    gm_b16_8 gm_l2; /* tail */
    GM_STACK_CHECK(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = t2;
    uint64_t t4 = gm_l1;
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t6 = t5;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_5719f1b(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_5719f1b F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    gm_b16_8 gm_l2; /* tail */
    GM_STACK_CHECK(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = t2;
    uint64_t t4 = gm_l1;
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t6 = t5;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_61fb705_2(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_61fb705_2 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    gm_b16_8 gm_l2; /* tail */
    GM_STACK_CHECK(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = t2;
    uint64_t t4 = gm_l1;
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t6 = t5;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_emnjbt3(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_emnjbt3 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    gm_b16_8 gm_l2; /* tail */
    GM_STACK_CHECK(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = t2;
    uint64_t t4 = gm_l1;
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t6 = t5;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_h08har5_2(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_h08har5_2 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    gm_b16_8 gm_l2; /* tail */
    GM_STACK_CHECK(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = t2;
    uint64_t t4 = gm_l1;
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t6 = t5;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)32ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_h9tbucc_2(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_h9tbucc_2 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    gm_b16_8 gm_l2; /* tail */
    GM_STACK_CHECK(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = t2;
    uint64_t t4 = gm_l1;
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t6 = t5;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_j4iu2lk(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_j4iu2lk F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    gm_b16_8 gm_l2; /* tail */
    GM_STACK_CHECK(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = t2;
    uint64_t t4 = gm_l1;
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t6 = t5;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tftb1odc739t5 gm_f_regrow_t5pgl2t(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_regrow_t5pgl2t F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    gm_b16_8 gm_l2; /* tail */
    GM_STACK_CHECK(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = t2;
    uint64_t t4 = gm_l1;
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l2));
    void * t6 = t5;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_tftb1odc739t5 t8 = gm_f_regrow_raw_4ag1s1i(t3, t4, t6, t7, ((uint64_t)120ULL), ((uint64_t)8ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_report_eardf07 F;
    void * gm_l0; /* ds */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 256u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_t4gut2c9fj1kt t5;
    gm_f_error_s6hn871((void *)&t5, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_push_o4ckdr1(t2, &t5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_restore_scope_edqq1v8(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_restore_scope_edqq1v8 F;
    void * gm_l0; /* s */
    gm_t66j1im9ip128 gm_l1; /* mark */
    GM_STACK_CHECK_SHALLOW(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 1608);
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)a1));
    gm_f_truncate_7r782uc(t3, t4);
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 1648);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
    gm_f_truncate_daelje0(t6, t7);
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 1728);
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)a1) + 16));
    gm_f_truncate_dsb08pk(t9, t10);
    void * t11 = gm_l0;
    void * t12 = (void *)(((uint8_t *)t11) + 1688);
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)a1) + 24));
    gm_f_truncate_upeumbt(t12, t13);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_8uijkbs F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b16_8 t5 = gm_f_show_kmjeh8s((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t5;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_fsnl6fa F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b16_8 t5 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t5;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_kmjeh8s F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tmm67r2c94d5j gm_l3; /* p */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    {
        void * t3 = gm_l0;
        void * t4 = (void *)((uint8_t *)&F.l2);
        gm_tmm67r2c94d5j t5;
        gm_f_printer_h7jigd7((void *)&t5, t3, t4);
        gm_l3 = t5;
    }
    void * t6 = (void *)((uint8_t *)&gm_l3);
    gm_t88rcucg1b7uk t7 = gm_l1;
    gm_b0_1 t8 = gm_f_ty_vka2r8h((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
    F.ret = t10;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_slice_5dt9121 F;
    void * gm_l0; /* t */
    uint8_t gm_l1; /* is_const */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    GM_STACK_CHECK(&F, 102u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = gm_l1;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_tbngattl1fo51 t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), t3);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t5 + 4), t4);
    gm_t53at80pfdus3 t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)10ULL));
    GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t6 + 8), t5);
    gm_t88rcucg1b7uk t7 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t7;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_temp_ilbvj8q F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shv1k5m05egbe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tl874t2atnlh3 t5 = gm_l2;
    uint32_t t6 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1), t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t6;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_truncate_7r782uc(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_7r782uc F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 125, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_daelje0(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_daelje0 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 125, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_dsb08pk(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_dsb08pk F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 125, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_upeumbt(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_upeumbt F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 125, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 128)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_tuple_l3i6trt(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_tuple_l3i6trt F;
    void * gm_l0; /* t */
    gm_b16_8 gm_l1; /* elems */
    GM_STACK_CHECK(&F, 180u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_empty_slice_5nn7ph0();
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_t53at80pfdus3 t7;
    GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t7 + 40, 0);
    GM_ST(uint64_t, (uint8_t *)&t7 + 48, 0);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)12ULL));
    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t7 + 8), t6);
    gm_t88rcucg1b7uk t8 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t8;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_2age34u F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 180u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_f_empty_slice_rcd2jln();
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    gm_b16_8 t5 = gm_f_empty_slice_5nn7ph0();
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_t6j6smj7qoctu t7;
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 16), t6);
    gm_t53at80pfdus3 t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 40, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 48, 0);
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)12ULL));
    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t8 + 8), t7);
    gm_t88rcucg1b7uk t9 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t9;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_usize_ty_qnrd30f F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t53at80pfdus3 t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)1ULL));
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t4;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_x_dmu97o4(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_x_dmu97o4 F;
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t88rcucg1b7uk t2 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_range_test_tqcppmu *)((&F.h)->up))->l5));
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_range_test_tqcppmu *)((&F.h)->up))->l10));
    gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_range_test_tqcppmu *)((&F.h)->up))->l8));
    gm_tmun1frmr8p8u t5;
    memset(&t5, 0, sizeof t5);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)14ULL));
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t3);
    void * t6 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t5, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t6;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_go2qg0b((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t2);
    goto gm_fdone;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void * gm_f_counting_loop_s4u2ugd(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint32_t a3, gm_t88rcucg1b7uk a4, void * a5, void * a6) {
    struct gm_fr_counting_loop_s4u2ugd F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    uint32_t gm_l3; /* i */
    gm_t88rcucg1b7uk gm_l4; /* ity */
    void * gm_l5; /* bound */
    void * gm_l6; /* item */
    gm_tl874t2atnlh3 gm_l7; /* span */
    void * gm_l8; /* lt */
    GM_STACK_CHECK(&F, 632u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_tftb1odc739t5 gm_l11;
    gm_tftb1odc739t5 gm_l12;
    void * t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t2) + 104));
    gm_l7 = t3;
    {
        void * t4 = gm_l0;
        void * t5 = GM_LD(void *, ((uint8_t *)t4));
        void * t6 = (void *)(((uint8_t *)t5) + 8);
        gm_t88rcucg1b7uk t7 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t8 = gm_l4;
        uint32_t t9 = gm_l3;
        gm_tl874t2atnlh3 t10 = gm_l7;
        gm_ts6oqppjh0ba3 t11;
        GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)10ULL));
        gm_tmun1frmr8p8u t12;
        memset(&t12, 0, sizeof t12);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)14ULL));
        GM_ST(uint32_t, ((uint8_t *)&t12 + 8), t9);
        void * t13 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t8, &t12, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t14 = gm_l5;
        gm_trl9d7m1k5lbd t15;
        GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t15 + 0), t11);
        GM_ST(void *, ((uint8_t *)&t15 + 8), t13);
        GM_ST(void *, ((uint8_t *)&t15 + 16), t14);
        gm_tl874t2atnlh3 t16 = gm_l7;
        gm_tmun1frmr8p8u t17;
        memset(&t17, 0, sizeof t17);
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)29ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t17 + 8), t15);
        void * t18 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t7, &t17, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t18;
    }
    {
        gm_trqfvmjtt4sij t19;
        gm_f_list_v5d1o9b_2((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t19;
    }
    {
        void * t20 = (void *)((uint8_t *)&F.l9);
        void * t21 = gm_l8;
        gm_tlr9dp305htm7 t22;
        GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t22 + 8), t21);
        gm_tftb1odc739t5 t23 = gm_f_push_eb7kbhp_2(t20, &t22);
        gm_l11 = t23;
    }
    uint8_t t24 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (!t24) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l11) + 1, gm_srclfnv05vuf0b8, 267, 5);
    {
        gm_trqfvmjtt4sij t25;
        gm_f_list_ir0h3tc_2((void *)&t25, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t25;
    }
    {
        void * t26 = (void *)((uint8_t *)&F.l10);
        uint32_t t27 = gm_l3;
        gm_t88rcucg1b7uk t28 = gm_l4;
        gm_tl874t2atnlh3 t29 = gm_l7;
        gm_trcmmd12cefb1 t30;
        gm_f_increment_12n73t5((void *)&t30, (void *)NULL, cx, NULL, t27, t28, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tftb1odc739t5 t31 = gm_f_push_d6c76ud_2(t26, &t30);
        gm_l12 = t31;
    }
    uint8_t t32 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (!t32) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l12) + 1, gm_srclfnv05vuf0b8, 269, 5);
    void * t33 = gm_l0;
    void * t34 = gm_l1;
    gm_t88rcucg1b7uk t35 = gm_l2;
    void * t36 = gm_l6;
    gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
    void * t38 = gm_l0;
    void * t39 = GM_LD(void *, ((uint8_t *)t38));
    gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
    gm_tl874t2atnlh3 t41 = gm_l7;
    void * t42 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t39, t40, t41);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t43 = gm_f_loop_with_pattern_d8vl0mj((void *)NULL, cx, NULL, t33, t34, t35, t36, t37, t42);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t43;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_for_each_value_5qklbg7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_for_each_value_5qklbg7 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    void * gm_l2; /* src0 */
    void * gm_l3; /* tys */
    void * gm_l5; /* src */
    gm_tjpqvfd72o62u gm_l6; /* info */
    void * gm_l7; /* s */
    gm_t88rcucg1b7uk gm_l8; /* st */
    void * gm_l9; /* slice */
    gm_t88rcucg1b7uk gm_l10; /* elem */
    gm_t88rcucg1b7uk gm_l11; /* e */
    gm_t88rcucg1b7uk gm_l12; /* e */
    gm_t88rcucg1b7uk gm_l13; /* e */
    gm_tqs5p4n2tq19v gm_l14; /* m */
    uint8_t gm_l15; /* x */
    uint32_t gm_l16; /* t */
    gm_t88rcucg1b7uk gm_l17; /* sty */
    void * gm_l18; /* s */
    uint8_t gm_l20; /* c */
    gm_t88rcucg1b7uk gm_l21; /* pointee */
    gm_t88rcucg1b7uk gm_l22; /* e */
    gm_t88rcucg1b7uk gm_l23; /* e */
    void * gm_l24; /* arr */
    gm_b16_8 gm_l25; /* elems */
    gm_t88rcucg1b7uk gm_l26; /* e0 */
    gm_tkn42u7na3t81 gm_l27; /* joined */
    gm_t88rcucg1b7uk gm_l28; /* j */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* <tmp> */
    uint64_t gm_l31; /* k */
    gm_t88rcucg1b7uk gm_l32; /* a */
    gm_t88rcucg1b7uk gm_l33; /* b */
    uint32_t gm_l34; /* t */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* <tmp> */
    uint64_t gm_l38; /* k */
    void * gm_l39; /* field */
    void * gm_l40; /* arr */
    void * gm_l41; /* lp */
    gm_tbngattl1fo51 gm_l43; /* r */
    uint32_t gm_l44; /* t */
    void * gm_l45; /* lo */
    void * gm_l46; /* hi */
    void * gm_l47; /* lp */
    gm_t88rcucg1b7uk gm_l49; /* sty */
    gm_t88rcucg1b7uk gm_l50; /* usize_t */
    uint32_t gm_l51; /* s */
    uint32_t gm_l52; /* i */
    gm_closure gm_l53; /* local */
    void * gm_l54; /* len */
    void * gm_l55; /* item */
    void * gm_l56; /* lp */
    GM_STACK_CHECK(&F, 4979u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t8cc1mtbrhlpt gm_l58;
    void * gm_l59;
    gm_t53at80pfdus3 gm_l60;
    gm_tftb1odc739t5 gm_l61;
    gm_t53at80pfdus3 gm_l62;
    uint8_t gm_l63;
    uint8_t gm_l64;
    gm_t9qkh0rsooc8d gm_l65;
    gm_tabb710d9mq2e gm_l66;
    gm_tftb1odc739t5 gm_l67;
    void * gm_l68;
    gm_tftb1odc739t5 gm_l69;
    gm_tftb1odc739t5 gm_l70;
    gm_thetuhtouve7f gm_l71;
    gm_tabb710d9mq2e gm_l72;
    gm_tftb1odc739t5 gm_l73;
    gm_tftb1odc739t5 gm_l74;
    gm_tftb1odc739t5 gm_l75;
    gm_tftb1odc739t5 gm_l76;
    gm_tftb1odc739t5 gm_l77;
    {
        void * t45 = gm_l0;
        void * t46 = GM_LD(void *, ((uint8_t *)t45));
        void * t47 = (void *)(((uint8_t *)t46) + 8);
        gm_l3 = t47;
        void * t48 = gm_l1;
        gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t48) + 104));
        F.l4 = t49;
        void * t50 = gm_l0;
        void * t51 = gm_l2;
        void * t52 = gm_f_soa_deref_uiefo9t((void *)NULL, cx, NULL, t50, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t52;
        {
            {
                {
                    void * t53 = gm_l0;
                    void * t54 = gm_l5;
                    gm_f_soa_of_jufdcj2((void *)&gm_l58, (void *)NULL, cx, NULL, t53, t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l58))[32] != 0);
                if (!t55) {
                    goto gm_lb2;
                }
                {
                    memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l58), 32);
                }
                {
                    void * t56 = gm_l0;
                    void * t57 = gm_l1;
                    void * t58 = gm_l5;
                    void * t59 = gm_f_soa_for_ovoqsoj((void *)NULL, cx, NULL, t56, t57, t58, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l6)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t59;
                    goto gm_fret;
                }
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                void * t60 = gm_l0;
                void * t61 = gm_l5;
                void * t62 = gm_f_using_slice_792h6nm((void *)NULL, cx, NULL, t60, t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l59 = t62;
                uint8_t t63 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l59)) != 0);
                if (!t63) {
                    goto gm_lb4;
                }
                void * t64 = GM_LD(void *, ((uint8_t *)&gm_l59));
                gm_l7 = t64;
                void * t65 = gm_l7;
                gm_l5 = t65;
                goto gm_lb3;
            }
gm_lb4:;
            void * t66 = gm_l0;
            void * t67 = gm_l5;
            gm_th2lqbo77pvsc t68;
            memset(&t68, 0, sizeof t68);
            gm_b0_1 t69 = gm_f_note_embedded_read_65rhfav((void *)NULL, cx, NULL, t66, t67, &t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
gm_lb3:;
        void * t70 = gm_l0;
        void * t71 = (void *)(((uint8_t *)t70) + 96);
        void * t72 = gm_l0;
        void * t73 = GM_LD(void *, ((uint8_t *)t72));
        void * t74 = gm_l5;
        gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t74));
        gm_t88rcucg1b7uk t76 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t71, t73, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t76;
        void * t77 = gm_l5;
        gm_l9 = t77;
        gm_t88rcucg1b7uk t78 = gm_l8;
        gm_l10 = t78;
        void * t79 = gm_l3;
        gm_t88rcucg1b7uk t80 = gm_l8;
        gm_f_kind_jcnt4hm((void *)&gm_l60, t79, GM_CONV(gm_csguankko4lmhd, t80));
        {
            {
                {
                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)10ULL));
                    if (!t82) {
                        goto gm_lb6;
                    }
                    gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l60) + 8) + 4));
                    gm_l11 = t83;
                    gm_t88rcucg1b7uk t84 = gm_l11;
                    gm_l10 = t84;
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    {
                        {
                            uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                            uint8_t t86 = (uint8_t)(t85 == ((uint8_t)11ULL));
                            if (!t86) {
                                goto gm_lb9;
                            }
                            gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l60) + 8) + 8));
                            gm_l12 = t87;
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                            uint8_t t89 = (uint8_t)(t88 == ((uint8_t)20ULL));
                            if (!t89) {
                                goto gm_lb10;
                            }
                            gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l60) + 8) + 4));
                            gm_l12 = t90;
                            goto gm_lb8;
                        }
gm_lb10:;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_t88rcucg1b7uk t91 = gm_l12;
                    gm_l10 = t91;
                    void * t92 = gm_l0;
                    void * t93 = gm_l5;
                    gm_tqs5p4n2tq19v t94 = gm_f_place_mutability_0tlm4g8(t92, t93);
                    gm_l14 = t94;
                    void * t95 = gm_l0;
                    void * t96 = GM_LD(void *, ((uint8_t *)t95));
                    void * t97 = gm_l5;
                    uint8_t t98 = gm_f_packed_place_5ck3439(t96, t97);
                    if (t98) {
                        gm_tqs5p4n2tq19v t99;
                        memset(&t99, 0, sizeof t99);
                        gm_l14 = t99;
                    }
                    {
                        {
                            uint8_t t100 = (uint8_t)((((uint8_t *)&gm_l14))[1] != 0);
                            if (!t100) {
                                goto gm_lb12;
                            }
                            uint8_t t101 = GM_LD(uint8_t, ((uint8_t *)&gm_l14));
                            gm_l15 = t101;
                            {
                                void * t102 = gm_l3;
                                uint8_t t103 = gm_l15;
                                uint8_t t104 = (uint8_t)!t103;
                                gm_t88rcucg1b7uk t105 = gm_l12;
                                gm_t88rcucg1b7uk t106 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t102, t104, t105);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t107 = gm_l5;
                                gm_tao63pk3r18v5 t108;
                                GM_ST(uint8_t, (uint8_t *)&t108 + 25, 0);
                                GM_ST(uint16_t, (uint8_t *)&t108 + 26, 0);
                                GM_ST(uint32_t, (uint8_t *)&t108 + 28, 0);
                                GM_ST(void *, ((uint8_t *)&t108 + 0), t107);
                                GM_ST(void *, ((uint8_t *)&t108 + 8), ((void *)0));
                                GM_ST(void *, ((uint8_t *)&t108 + 16), ((void *)0));
                                GM_ST(uint8_t, ((uint8_t *)&t108 + 24), ((uint8_t)0));
                                gm_tl874t2atnlh3 t109 = F.l4;
                                gm_tmun1frmr8p8u t110;
                                GM_ST(uint8_t, (uint8_t *)&t110 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t110 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t110 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t110 + 40, 0);
                                GM_ST(uint64_t, (uint8_t *)&t110 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&t110 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)20ULL));
                                GM_ST(gm_tao63pk3r18v5, ((uint8_t *)&t110 + 8), t108);
                                void * t111 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t106, &t110, t109);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l9 = t111;
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        void * t112 = gm_l0;
                        gm_t88rcucg1b7uk t113 = gm_l8;
                        gm_tl874t2atnlh3 t114 = F.l4;
                        uint32_t t115 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t112, t113, t114);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l16 = t115;
                        void * t116 = gm_l3;
                        gm_t88rcucg1b7uk t117 = gm_l12;
                        gm_t88rcucg1b7uk t118 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t116, ((uint8_t)1), t117);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l17 = t118;
                        {
                            gm_t88rcucg1b7uk t119 = gm_l17;
                            gm_t88rcucg1b7uk t120 = gm_l8;
                            uint32_t t121 = gm_l16;
                            gm_tl874t2atnlh3 t122 = F.l4;
                            gm_tmun1frmr8p8u t123;
                            memset(&t123, 0, sizeof t123);
                            GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)14ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t123 + 8), t121);
                            void * t124 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t120, &t123, t122);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tao63pk3r18v5 t125;
                            GM_ST(uint8_t, (uint8_t *)&t125 + 25, 0);
                            GM_ST(uint16_t, (uint8_t *)&t125 + 26, 0);
                            GM_ST(uint32_t, (uint8_t *)&t125 + 28, 0);
                            GM_ST(void *, ((uint8_t *)&t125 + 0), t124);
                            GM_ST(void *, ((uint8_t *)&t125 + 8), ((void *)0));
                            GM_ST(void *, ((uint8_t *)&t125 + 16), ((void *)0));
                            GM_ST(uint8_t, ((uint8_t *)&t125 + 24), ((uint8_t)0));
                            gm_tl874t2atnlh3 t126 = F.l4;
                            gm_tmun1frmr8p8u t127;
                            GM_ST(uint8_t, (uint8_t *)&t127 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t127 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t127 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 40, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 48, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 56, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)20ULL));
                            GM_ST(gm_tao63pk3r18v5, ((uint8_t *)&t127 + 8), t125);
                            void * t128 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t119, &t127, t126);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t128;
                        }
                        {
                            gm_trqfvmjtt4sij t129;
                            gm_f_list_ir0h3tc_2((void *)&t129, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l19 = t129;
                        }
                        {
                            void * t130 = (void *)((uint8_t *)&F.l19);
                            uint32_t t131 = gm_l16;
                            void * t132 = gm_l5;
                            gm_ttggq7ng4kp3p t133;
                            GM_ST(uint32_t, (uint8_t *)&t133 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t133 + 0), t131);
                            GM_ST(void *, ((uint8_t *)&t133 + 8), t132);
                            gm_trcmmd12cefb1 t134;
                            GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t134 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t134 + 8), t133);
                            gm_tftb1odc739t5 t135 = gm_f_push_d6c76ud_2(t130, &t134);
                            gm_l61 = t135;
                        }
                        uint8_t t136 = (uint8_t)!((((uint8_t *)&gm_l61))[0] != 0);
                        if (!t136) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l61) + 1, gm_srclfnv05vuf0b8, 340, 17);
                        gm_t88rcucg1b7uk t137 = gm_l17;
                        gm_b16_8 t138 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                        void * t139 = gm_l18;
                        gm_tl874t2atnlh3 t140 = F.l4;
                        void * t141 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t137, t138, t139, t140);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l9 = t141;
                    }
gm_lb11:;
                    goto gm_lb5;
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t142 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t143 = (uint8_t)(t142 == ((uint8_t)8ULL));
                    if (!t143) {
                        goto gm_lb13;
                    }
                    uint8_t t144 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 8));
                    gm_l20 = t144;
                    gm_t88rcucg1b7uk t145 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l60) + 8) + 4));
                    gm_l21 = t145;
                    void * t146 = gm_l3;
                    gm_t88rcucg1b7uk t147 = gm_l21;
                    gm_f_kind_jcnt4hm((void *)&gm_l62, t146, GM_CONV(gm_csguankko4lmhd, t147));
                    {
                        {
                            {
                                {
                                    uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                                    uint8_t t149 = (uint8_t)(t148 == ((uint8_t)11ULL));
                                    if (!t149) {
                                        goto gm_lb17;
                                    }
                                    gm_t88rcucg1b7uk t150 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l62) + 8) + 8));
                                    gm_l22 = t150;
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    uint8_t t151 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                                    uint8_t t152 = (uint8_t)(t151 == ((uint8_t)20ULL));
                                    if (!t152) {
                                        goto gm_lb18;
                                    }
                                    gm_t88rcucg1b7uk t153 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l62) + 8) + 4));
                                    gm_l22 = t153;
                                    goto gm_lb16;
                                }
gm_lb18:;
                                goto gm_lb15;
                            }
gm_lb16:;
                            gm_t88rcucg1b7uk t154 = gm_l22;
                            gm_l10 = t154;
                            {
                                gm_t88rcucg1b7uk t155 = gm_l21;
                                void * t156 = gm_l5;
                                gm_tl874t2atnlh3 t157 = F.l4;
                                gm_tmun1frmr8p8u t158;
                                memset(&t158, 0, sizeof t158);
                                GM_ST(uint8_t, ((uint8_t *)&t158 + 0), ((uint8_t)17ULL));
                                GM_ST(void *, ((uint8_t *)&t158 + 8), t156);
                                void * t159 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t155, &t158, t157);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l24 = t159;
                            }
                            {
                                void * t160 = gm_l3;
                                uint8_t t161 = gm_l20;
                                gm_t88rcucg1b7uk t162 = gm_l22;
                                gm_t88rcucg1b7uk t163 = gm_f_slice_5dt9121((void *)NULL, cx, NULL, t160, t161, t162);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t164 = gm_l24;
                                gm_tao63pk3r18v5 t165;
                                GM_ST(uint8_t, (uint8_t *)&t165 + 25, 0);
                                GM_ST(uint16_t, (uint8_t *)&t165 + 26, 0);
                                GM_ST(uint32_t, (uint8_t *)&t165 + 28, 0);
                                GM_ST(void *, ((uint8_t *)&t165 + 0), t164);
                                GM_ST(void *, ((uint8_t *)&t165 + 8), ((void *)0));
                                GM_ST(void *, ((uint8_t *)&t165 + 16), ((void *)0));
                                GM_ST(uint8_t, ((uint8_t *)&t165 + 24), ((uint8_t)0));
                                gm_tl874t2atnlh3 t166 = F.l4;
                                gm_tmun1frmr8p8u t167;
                                GM_ST(uint8_t, (uint8_t *)&t167 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t167 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t167 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t167 + 40, 0);
                                GM_ST(uint64_t, (uint8_t *)&t167 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&t167 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t167 + 0), ((uint8_t)20ULL));
                                GM_ST(gm_tao63pk3r18v5, ((uint8_t *)&t167 + 8), t165);
                                void * t168 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t163, &t167, t166);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l9 = t168;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            F.ret = ((void *)0);
                            goto gm_fret;
                        }
gm_lb19:;
                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 345, 13);
                    }
gm_lb14:;
                    goto gm_lb5;
                }
gm_lb13:;
                {
                    uint8_t t169 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t170 = (uint8_t)(t169 == ((uint8_t)26ULL));
                    if (!t170) {
                        goto gm_lb20;
                    }
                    void * t171 = gm_l0;
                    void * t172 = GM_LD(void *, ((uint8_t *)t171));
                    gm_tl874t2atnlh3 t173 = F.l4;
                    void * t174 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t172, t173);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t174;
                    goto gm_fret;
                }
gm_lb20:;
                {
                    uint8_t t175 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t176 = (uint8_t)(t175 == ((uint8_t)12ULL));
                    if (!t176) {
                        goto gm_lb21;
                    }
                    gm_b16_8 t177 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l60) + 8));
                    gm_l25 = t177;
                    uint64_t t178 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    uint8_t t179 = ((t178 == ((uint64_t)0ULL)));
                    if (t179) {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    void * t180 = GM_LD(void *, ((uint8_t *)&gm_l25));
                    uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t181)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t181, gm_srclfnv05vuf0b8, 359, 19);
                    gm_t88rcucg1b7uk t182 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t180) + (uintptr_t)((uint64_t)0ULL) * 4));
                    gm_l26 = t182;
                    void * t183 = gm_l0;
                    gm_b16_8 t184 = gm_l25;
                    gm_tkn42u7na3t81 t185 = gm_f_tuple_elem_join_om8llaj((void *)NULL, cx, NULL, t183, t184);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l27 = t185;
                    {
                        {
                            uint8_t t186 = (uint8_t)((((uint8_t *)&gm_l27))[4] != 0);
                            if (!t186) {
                                goto gm_lb23;
                            }
                            gm_t88rcucg1b7uk t187 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l27));
                            gm_l28 = t187;
                            gm_t88rcucg1b7uk t188 = gm_l28;
                            gm_l26 = t188;
                            goto gm_lb22;
                        }
gm_lb23:;
                    }
gm_lb22:;
                    gm_l30 = ((uint64_t)1ULL);
                    uint64_t t189 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    gm_l29 = t189;
                    {
                        for (;;) {
                            uint64_t t191 = gm_l30;
                            uint64_t t192 = gm_l29;
                            uint8_t t193 = (t191 < t192);
                            if (!t193) {
                                goto gm_lb24;
                            }
                            {
                                {
                                    {
                                        uint64_t t194 = gm_l30;
                                        gm_l31 = t194;
                                        {
                                            {
                                                {
                                                    {
                                                        uint8_t t195 = (uint8_t)((((uint8_t *)&gm_l27))[4] != 0);
                                                        if (t195) {
                                                            goto gm_lb32;
                                                        }
                                                        gm_l63 = ((uint8_t)1);
                                                        goto gm_lb31;
                                                    }
gm_lb32:;
                                                    {
                                                        gm_l63 = ((uint8_t)0);
                                                        goto gm_lb31;
                                                    }
gm_lb33:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 364, 20);
                                                }
gm_lb31:;
                                                uint8_t t196 = gm_l63;
                                                if (!t196) {
                                                    goto gm_lb30;
                                                }
                                                void * t197 = gm_l0;
                                                void * t198 = (void *)(((uint8_t *)t197) + 96);
                                                void * t199 = gm_l3;
                                                gm_t88rcucg1b7uk t200 = gm_l26;
                                                void * t201 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                                uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                uint64_t t203 = gm_l31;
                                                gm_t88rcucg1b7uk t204 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t201) + (uintptr_t)t203 * 4));
                                                gm_t9qkh0rsooc8d t205 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t198, t199, t200, t204);
                                                if (gm_unw.kind) {
                                                    goto gm_ll190;
                                                }
                                                gm_l65 = t205;
                                                {
                                                    {
                                                        uint8_t t206 = (uint8_t)!((((uint8_t *)&gm_l65))[0] != 0);
                                                        if (t206) {
                                                            goto gm_lb35;
                                                        }
                                                        gm_l64 = ((uint8_t)1);
                                                        goto gm_lb34;
                                                    }
gm_lb35:;
                                                    {
                                                        gm_l64 = ((uint8_t)0);
                                                        goto gm_lb34;
                                                    }
gm_lb36:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 364, 39);
                                                }
gm_lb34:;
                                                uint8_t t207 = gm_l64;
                                                if (!t207) {
                                                    goto gm_lb30;
                                                }
                                                void * t208 = gm_l0;
                                                void * t209 = (void *)(((uint8_t *)t208) + 96);
                                                void * t210 = gm_l0;
                                                void * t211 = GM_LD(void *, ((uint8_t *)t210));
                                                gm_t88rcucg1b7uk t212 = gm_l26;
                                                gm_t88rcucg1b7uk t213 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t209, t211, t212);
                                                if (gm_unw.kind) {
                                                    goto gm_ll190;
                                                }
                                                gm_l32 = t213;
                                                void * t214 = gm_l0;
                                                void * t215 = (void *)(((uint8_t *)t214) + 96);
                                                void * t216 = gm_l0;
                                                void * t217 = GM_LD(void *, ((uint8_t *)t216));
                                                void * t218 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                                uint64_t t219 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                uint64_t t220 = gm_l31;
                                                gm_t88rcucg1b7uk t221 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t218) + (uintptr_t)t220 * 4));
                                                gm_t88rcucg1b7uk t222 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t215, t217, t221);
                                                if (gm_unw.kind) {
                                                    goto gm_ll190;
                                                }
                                                gm_l33 = t222;
                                                {
                                                    void * t223 = gm_l0;
                                                    void * t224 = gm_l1;
                                                    void * t225 = GM_LD(void *, (((uint8_t *)t224) + 56));
                                                    gm_tl874t2atnlh3 t226 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t225) + 72));
                                                    void * t227 = gm_l0;
                                                    gm_t88rcucg1b7uk t228 = gm_l32;
                                                    gm_b16_8 t229 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t227, t228);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll190;
                                                    }
                                                    void * t230 = gm_l0;
                                                    gm_t88rcucg1b7uk t231 = gm_l33;
                                                    gm_b16_8 t232 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t230, t231);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll190;
                                                    }
                                                    gm_t6j6smj7qoctu t233;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t233 + 0), t229);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t233 + 16), t232);
                                                    gm_f_format_t00o2ec((void *)&gm_l66, (void *)NULL, cx, NULL, &t233);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll190;
                                                    }
                                                    uint8_t t234 = (uint8_t)!((((uint8_t *)&gm_l66))[0] != 0);
                                                    if (!t234) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l66) + 8, gm_srclfnv05vuf0b8, 367, 43);
                                                    gm_b16_8 t235 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l66) + 8));
                                                    gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&t235));
                                                    gm_b0_1 t237 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t223, t226, t236);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll190;
                                                    }
                                                }
                                                void * t238 = gm_l0;
                                                void * t239 = GM_LD(void *, ((uint8_t *)t238));
                                                gm_tl874t2atnlh3 t240 = F.l4;
                                                void * t241 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t239, t240);
                                                if (gm_unw.kind) {
                                                    goto gm_ll190;
                                                }
                                                F.ret = t241;
                                                goto gm_fret;
                                            }
gm_lb30:;
                                        }
gm_lb29:;
                                        goto gm_lb27;
                                    }
gm_lb28:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 363, 13);
                                }
gm_lb27:;
                            }
gm_lb26:;
                            uint64_t t242 = gm_l30;
                            uint64_t r243; bool o244 = __builtin_add_overflow(t242, ((uint64_t)1ULL), &r243);
                            uint64_t t245 = r243;
                            gm_l30 = t245;
                        }
                    }
                    goto gm_ls246;
gm_ll190:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb24; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb26; }
                    }
                    goto gm_lad;
gm_ls246:;
gm_lb24:;
                    void * t247 = gm_l0;
                    gm_t88rcucg1b7uk t248 = gm_l8;
                    gm_tl874t2atnlh3 t249 = F.l4;
                    uint32_t t250 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t247, t248, t249);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l34 = t250;
                    {
                        gm_trqfvmjtt4sij t251;
                        gm_f_list_vp1djv1_2((void *)&t251, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l35 = t251;
                    }
                    gm_l37 = ((uint64_t)0ULL);
                    uint64_t t252 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                    gm_l36 = t252;
                    {
                        for (;;) {
                            uint64_t t254 = gm_l37;
                            uint64_t t255 = gm_l36;
                            uint8_t t256 = (t254 < t255);
                            if (!t256) {
                                goto gm_lb37;
                            }
                            {
                                {
                                    {
                                        uint64_t t257 = gm_l37;
                                        gm_l38 = t257;
                                        {
                                            void * t258 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                            uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                            uint64_t t260 = gm_l38;
                                            gm_t88rcucg1b7uk t261 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t258) + (uintptr_t)t260 * 4));
                                            gm_t88rcucg1b7uk t262 = gm_l8;
                                            uint32_t t263 = gm_l34;
                                            gm_tl874t2atnlh3 t264 = F.l4;
                                            gm_tmun1frmr8p8u t265;
                                            memset(&t265, 0, sizeof t265);
                                            GM_ST(uint8_t, ((uint8_t *)&t265 + 0), ((uint8_t)14ULL));
                                            GM_ST(uint32_t, ((uint8_t *)&t265 + 8), t263);
                                            void * t266 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t262, &t265, t264);
                                            if (gm_unw.kind) {
                                                goto gm_ll253;
                                            }
                                            uint64_t t267 = gm_l38;
                                            if (!((uint64_t)(t267) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srclfnv05vuf0b8, 374, 79);
                                            uint32_t t268 = (uint32_t)t267;
                                            gm_tbl8il92l97ut t269;
                                            GM_ST(uint32_t, (uint8_t *)&t269 + 12, 0);
                                            GM_ST(void *, ((uint8_t *)&t269 + 0), t266);
                                            GM_ST(uint32_t, ((uint8_t *)&t269 + 8), t268);
                                            gm_tl874t2atnlh3 t270 = F.l4;
                                            gm_tmun1frmr8p8u t271;
                                            memset(&t271, 0, sizeof t271);
                                            GM_ST(uint8_t, ((uint8_t *)&t271 + 0), ((uint8_t)18ULL));
                                            GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t271 + 8), t269);
                                            void * t272 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t261, &t271, t270);
                                            if (gm_unw.kind) {
                                                goto gm_ll253;
                                            }
                                            gm_l39 = t272;
                                        }
                                        {
                                            void * t273 = (void *)((uint8_t *)&F.l35);
                                            void * t274 = gm_l0;
                                            void * t275 = gm_l39;
                                            gm_t88rcucg1b7uk t276 = gm_l26;
                                            void * t277 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t274, t275, t276);
                                            if (gm_unw.kind) {
                                                goto gm_ll253;
                                            }
                                            gm_tftb1odc739t5 t278 = gm_f_push_d943vgp_2(t273, &(*(gm_th7vjdre624ls *)((uint8_t *)t277)));
                                            gm_l67 = t278;
                                        }
                                        uint8_t t279 = (uint8_t)!((((uint8_t *)&gm_l67))[0] != 0);
                                        if (!t279) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l67) + 1, gm_srclfnv05vuf0b8, 375, 17);
                                        goto gm_lb40;
                                    }
gm_lb41:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 373, 13);
                                }
gm_lb40:;
                            }
gm_lb39:;
                            uint64_t t280 = gm_l37;
                            uint64_t r281; bool o282 = __builtin_add_overflow(t280, ((uint64_t)1ULL), &r281);
                            uint64_t t283 = r281;
                            gm_l37 = t283;
                        }
                    }
                    goto gm_ls284;
gm_ll253:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb37; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb39; }
                    }
                    goto gm_lad;
gm_ls284:;
gm_lb37:;
                    {
                        void * t285 = gm_l3;
                        uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                        uint64_t t287 = (uint64_t)t286;
                        gm_t88rcucg1b7uk t288 = gm_l26;
                        gm_t88rcucg1b7uk t289 = gm_f_array_th8sdi3((void *)NULL, cx, NULL, t285, t287, t288);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t290 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                        gm_tl874t2atnlh3 t291 = F.l4;
                        gm_tmun1frmr8p8u t292;
                        memset(&t292, 0, sizeof t292);
                        GM_ST(uint8_t, ((uint8_t *)&t292 + 0), ((uint8_t)35ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t292 + 8), t290);
                        void * t293 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t289, &t292, t291);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l40 = t293;
                    }
                    void * t294 = gm_l0;
                    void * t295 = gm_l1;
                    void * t296 = gm_l40;
                    void * t297 = gm_f_for_each_value_5qklbg7((void *)NULL, cx, NULL, t294, t295, t296);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l68 = t297;
                    uint8_t t298 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l68)) != 0);
                    if (t298) {
                        void * t299 = GM_LD(void *, ((uint8_t *)&gm_l68));
                        gm_l41 = t299;
                    } else {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    {
                        gm_trqfvmjtt4sij t300;
                        gm_f_list_ir0h3tc_2((void *)&t300, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l42 = t300;
                    }
                    {
                        void * t301 = (void *)((uint8_t *)&F.l42);
                        uint32_t t302 = gm_l34;
                        void * t303 = gm_l5;
                        gm_ttggq7ng4kp3p t304;
                        GM_ST(uint32_t, (uint8_t *)&t304 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t304 + 0), t302);
                        GM_ST(void *, ((uint8_t *)&t304 + 8), t303);
                        gm_trcmmd12cefb1 t305;
                        GM_ST(uint8_t, (uint8_t *)&t305 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t305 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t305 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t305 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t305 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t305 + 8), t304);
                        gm_tftb1odc739t5 t306 = gm_f_push_d6c76ud_2(t301, &t305);
                        gm_l69 = t306;
                    }
                    uint8_t t307 = (uint8_t)!((((uint8_t *)&gm_l69))[0] != 0);
                    if (!t307) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l69) + 1, gm_srclfnv05vuf0b8, 380, 13);
                    {
                        void * t308 = (void *)((uint8_t *)&F.l42);
                        void * t309 = gm_l41;
                        gm_trcmmd12cefb1 t310;
                        GM_ST(uint8_t, (uint8_t *)&t310 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t310 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t310 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t310 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t310 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t310 + 0), ((uint8_t)4ULL));
                        GM_ST(void *, ((uint8_t *)&t310 + 8), t309);
                        gm_tftb1odc739t5 t311 = gm_f_push_d6c76ud_2(t308, &t310);
                        gm_l70 = t311;
                    }
                    uint8_t t312 = (uint8_t)!((((uint8_t *)&gm_l70))[0] != 0);
                    if (!t312) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l70) + 1, gm_srclfnv05vuf0b8, 381, 13);
                    void * t313 = gm_l0;
                    void * t314 = GM_LD(void *, ((uint8_t *)t313));
                    gm_b16_8 t315 = GM_LD(gm_b16_8, ((uint8_t *)&F.l42));
                    gm_tl874t2atnlh3 t316 = F.l4;
                    void * t317 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t314, t315, t316);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t317;
                    goto gm_fret;
                }
gm_lb21:;
            }
            {
                {
                    uint8_t t318 = GM_LD(uint8_t, (((uint8_t *)&gm_l60) + 0));
                    uint8_t t319 = (uint8_t)(t318 == ((uint8_t)17ULL));
                    if (!t319) {
                        goto gm_lb42;
                    }
                    void * t320 = gm_l0;
                    void * t321 = GM_LD(void *, ((uint8_t *)t320));
                    gm_t88rcucg1b7uk t322 = gm_l8;
                    gm_thetuhtouve7f t323 = gm_f_range_of_dmmo768((void *)NULL, cx, NULL, t321, t322);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l71 = t323;
                    uint8_t t324 = (uint8_t)((((uint8_t *)&gm_l71))[8] != 0);
                    if (t324) {
                        gm_tbngattl1fo51 t325 = GM_LD(gm_tbngattl1fo51, ((uint8_t *)&gm_l71));
                        gm_l43 = t325;
                    } else {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    void * t326 = gm_l3;
                    gm_t88rcucg1b7uk t327 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                    uint8_t t328 = gm_f_is_integer_8d4f9ek(t326, GM_CONV(gm_csguankko4lmhd, t327));
                    uint8_t t329 = (uint8_t)!t328;
                    if (t329) {
                        void * t330 = gm_l0;
                        void * t331 = gm_l1;
                        void * t332 = GM_LD(void *, (((uint8_t *)t331) + 56));
                        gm_tl874t2atnlh3 t333 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t332) + 72));
                        void * t334 = gm_l0;
                        gm_t88rcucg1b7uk t335 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                        gm_b16_8 t336 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t334, t335);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t337;
                        GM_ST(gm_b16_8, ((uint8_t *)&t337 + 0), t336);
                        gm_f_format_h1n6lc9((void *)&gm_l72, (void *)NULL, cx, NULL, t337);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t338 = (uint8_t)!((((uint8_t *)&gm_l72))[0] != 0);
                        if (!t338) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l72) + 8, gm_srclfnv05vuf0b8, 388, 39);
                        gm_b16_8 t339 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l72) + 8));
                        gm_b16_8 t340 = GM_LD(gm_b16_8, ((uint8_t *)&t339));
                        gm_b0_1 t341 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t330, t333, t340);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t342 = gm_l0;
                        void * t343 = GM_LD(void *, ((uint8_t *)t342));
                        gm_tl874t2atnlh3 t344 = F.l4;
                        void * t345 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t343, t344);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t345;
                        goto gm_fret;
                    }
                    void * t346 = gm_l0;
                    gm_t88rcucg1b7uk t347 = gm_l8;
                    gm_tl874t2atnlh3 t348 = F.l4;
                    uint32_t t349 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t346, t347, t348);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l44 = t349;
                    {
                        gm_t88rcucg1b7uk t350 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                        gm_t88rcucg1b7uk t351 = gm_l8;
                        uint32_t t352 = gm_l44;
                        gm_tl874t2atnlh3 t353 = F.l4;
                        gm_tmun1frmr8p8u t354;
                        memset(&t354, 0, sizeof t354);
                        GM_ST(uint8_t, ((uint8_t *)&t354 + 0), ((uint8_t)14ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t354 + 8), t352);
                        void * t355 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t351, &t354, t353);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tbl8il92l97ut t356;
                        GM_ST(uint32_t, (uint8_t *)&t356 + 12, 0);
                        GM_ST(void *, ((uint8_t *)&t356 + 0), t355);
                        GM_ST(uint32_t, ((uint8_t *)&t356 + 8), ((uint32_t)0ULL));
                        gm_tl874t2atnlh3 t357 = F.l4;
                        gm_tmun1frmr8p8u t358;
                        memset(&t358, 0, sizeof t358);
                        GM_ST(uint8_t, ((uint8_t *)&t358 + 0), ((uint8_t)18ULL));
                        GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t358 + 8), t356);
                        void * t359 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t350, &t358, t357);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l45 = t359;
                    }
                    {
                        gm_t88rcucg1b7uk t360 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                        gm_t88rcucg1b7uk t361 = gm_l8;
                        uint32_t t362 = gm_l44;
                        gm_tl874t2atnlh3 t363 = F.l4;
                        gm_tmun1frmr8p8u t364;
                        memset(&t364, 0, sizeof t364);
                        GM_ST(uint8_t, ((uint8_t *)&t364 + 0), ((uint8_t)14ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t364 + 8), t362);
                        void * t365 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t361, &t364, t363);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tbl8il92l97ut t366;
                        GM_ST(uint32_t, (uint8_t *)&t366 + 12, 0);
                        GM_ST(void *, ((uint8_t *)&t366 + 0), t365);
                        GM_ST(uint32_t, ((uint8_t *)&t366 + 8), ((uint32_t)1ULL));
                        gm_tl874t2atnlh3 t367 = F.l4;
                        gm_tmun1frmr8p8u t368;
                        memset(&t368, 0, sizeof t368);
                        GM_ST(uint8_t, ((uint8_t *)&t368 + 0), ((uint8_t)18ULL));
                        GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t368 + 8), t366);
                        void * t369 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t360, &t368, t367);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l46 = t369;
                    }
                    void * t370 = gm_l0;
                    void * t371 = gm_l1;
                    void * t372 = gm_l45;
                    void * t373 = gm_l46;
                    gm_t88rcucg1b7uk t374 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l43) + 4));
                    uint8_t t375 = GM_LD(uint8_t, ((uint8_t *)&gm_l43));
                    void * t376 = gm_f_range_loop_44fv3au((void *)NULL, cx, NULL, t370, t371, t372, t373, t374, t375);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l47 = t376;
                    {
                        gm_trqfvmjtt4sij t377;
                        gm_f_list_ir0h3tc_2((void *)&t377, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l48 = t377;
                    }
                    {
                        void * t378 = (void *)((uint8_t *)&F.l48);
                        uint32_t t379 = gm_l44;
                        void * t380 = gm_l5;
                        gm_ttggq7ng4kp3p t381;
                        GM_ST(uint32_t, (uint8_t *)&t381 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t381 + 0), t379);
                        GM_ST(void *, ((uint8_t *)&t381 + 8), t380);
                        gm_trcmmd12cefb1 t382;
                        GM_ST(uint8_t, (uint8_t *)&t382 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t382 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t382 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t382 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t382 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t382 + 8), t381);
                        gm_tftb1odc739t5 t383 = gm_f_push_d6c76ud_2(t378, &t382);
                        gm_l73 = t383;
                    }
                    uint8_t t384 = (uint8_t)!((((uint8_t *)&gm_l73))[0] != 0);
                    if (!t384) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l73) + 1, gm_srclfnv05vuf0b8, 396, 13);
                    {
                        void * t385 = (void *)((uint8_t *)&F.l48);
                        void * t386 = gm_l47;
                        gm_trcmmd12cefb1 t387;
                        GM_ST(uint8_t, (uint8_t *)&t387 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t387 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t387 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t387 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t387 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t387 + 0), ((uint8_t)4ULL));
                        GM_ST(void *, ((uint8_t *)&t387 + 8), t386);
                        gm_tftb1odc739t5 t388 = gm_f_push_d6c76ud_2(t385, &t387);
                        gm_l74 = t388;
                    }
                    uint8_t t389 = (uint8_t)!((((uint8_t *)&gm_l74))[0] != 0);
                    if (!t389) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l74) + 1, gm_srclfnv05vuf0b8, 397, 13);
                    void * t390 = gm_l0;
                    void * t391 = GM_LD(void *, ((uint8_t *)t390));
                    gm_b16_8 t392 = GM_LD(gm_b16_8, ((uint8_t *)&F.l48));
                    gm_tl874t2atnlh3 t393 = F.l4;
                    void * t394 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t391, t392, t393);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t394;
                    goto gm_fret;
                }
gm_lb42:;
            }
            {
                {
                    F.ret = ((void *)0);
                    goto gm_fret;
                }
gm_lb43:;
                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 324, 5);
            }
        }
gm_lb5:;
    }
    {
        void * t395 = gm_l9;
        gm_t88rcucg1b7uk t396 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t395));
        gm_l49 = t396;
        void * t397 = gm_l3;
        gm_t88rcucg1b7uk t398 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t397);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l50 = t398;
        void * t399 = gm_l0;
        gm_t88rcucg1b7uk t400 = gm_l49;
        gm_tl874t2atnlh3 t401 = F.l4;
        uint32_t t402 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t399, t400, t401);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l51 = t402;
        void * t403 = gm_l0;
        gm_t88rcucg1b7uk t404 = gm_l50;
        gm_tl874t2atnlh3 t405 = F.l4;
        uint32_t t406 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t403, t404, t405);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l52 = t406;
        gm_closure t407 = ((gm_closure){(void *)gm_f_local_44kdsq2, (void *)&F.h, cx});
        gm_l53 = t407;
        gm_t88rcucg1b7uk t408 = gm_l50;
        gm_closure t409 = gm_l53;
        uint32_t t410 = gm_l51;
        gm_t88rcucg1b7uk t411 = gm_l49;
        gm_closure t412 = t409;
        gm_node *ccx413 = t412.cx;
        gm_node cn414; { gm_node *f = gm_find(cx, 587034433); if (f) { cn414 = *f; cn414.next = ccx413; ccx413 = &cn414; } }
        void * t415 = t412.code;
        void * t416;
        if (GM_PTR_TAGGED(t415)) {
            t416 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t415))(t410, GM_CONV(gm_csguankko4lmhd, t411));
        } else {
            t416 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t415)(t412.env, ccx413, NULL, t410, t411);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t417 = F.l4;
        gm_tmun1frmr8p8u t418;
        memset(&t418, 0, sizeof t418);
        GM_ST(uint8_t, ((uint8_t *)&t418 + 0), ((uint8_t)21ULL));
        GM_ST(void *, ((uint8_t *)&t418 + 8), t416);
        void * t419 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t408, &t418, t417);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l54 = t419;
        gm_t88rcucg1b7uk t420 = gm_l10;
        gm_closure t421 = gm_l53;
        uint32_t t422 = gm_l51;
        gm_t88rcucg1b7uk t423 = gm_l49;
        gm_closure t424 = t421;
        gm_node *ccx425 = t424.cx;
        gm_node cn426; { gm_node *f = gm_find(cx, 587034433); if (f) { cn426 = *f; cn426.next = ccx425; ccx425 = &cn426; } }
        void * t427 = t424.code;
        void * t428;
        if (GM_PTR_TAGGED(t427)) {
            t428 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t427))(t422, GM_CONV(gm_csguankko4lmhd, t423));
        } else {
            t428 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t427)(t424.env, ccx425, NULL, t422, t423);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t429 = gm_l53;
        uint32_t t430 = gm_l52;
        gm_t88rcucg1b7uk t431 = gm_l50;
        gm_closure t432 = t429;
        gm_node *ccx433 = t432.cx;
        gm_node cn434; { gm_node *f = gm_find(cx, 587034433); if (f) { cn434 = *f; cn434.next = ccx433; ccx433 = &cn434; } }
        void * t435 = t432.code;
        void * t436;
        if (GM_PTR_TAGGED(t435)) {
            t436 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t435))(t430, GM_CONV(gm_csguankko4lmhd, t431));
        } else {
            t436 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t435)(t432.env, ccx433, NULL, t430, t431);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlcl4u558l6p5 t437;
        GM_ST(uint8_t, (uint8_t *)&t437 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t437 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t437 + 20, 0);
        GM_ST(void *, ((uint8_t *)&t437 + 0), t428);
        GM_ST(void *, ((uint8_t *)&t437 + 8), t436);
        GM_ST(uint8_t, ((uint8_t *)&t437 + 16), ((uint8_t)0));
        gm_tl874t2atnlh3 t438 = F.l4;
        gm_tmun1frmr8p8u t439;
        memset(&t439, 0, sizeof t439);
        GM_ST(uint8_t, ((uint8_t *)&t439 + 0), ((uint8_t)19ULL));
        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t439 + 8), t437);
        void * t440 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t420, &t439, t438);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l55 = t440;
        void * t441 = gm_l0;
        void * t442 = gm_l1;
        gm_t88rcucg1b7uk t443 = gm_l10;
        uint32_t t444 = gm_l52;
        gm_t88rcucg1b7uk t445 = gm_l50;
        void * t446 = gm_l54;
        void * t447 = gm_l55;
        void * t448 = gm_f_counting_loop_s4u2ugd((void *)NULL, cx, NULL, t441, t442, t443, t444, t445, t446, t447);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l56 = t448;
        gm_trqfvmjtt4sij t449;
        gm_f_list_ir0h3tc_2((void *)&t449, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l57 = t449;
        void * t450 = (void *)((uint8_t *)&F.l57);
        uint32_t t451 = gm_l51;
        void * t452 = gm_l9;
        gm_ttggq7ng4kp3p t453;
        GM_ST(uint32_t, (uint8_t *)&t453 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t453 + 0), t451);
        GM_ST(void *, ((uint8_t *)&t453 + 8), t452);
        gm_trcmmd12cefb1 t454;
        GM_ST(uint8_t, (uint8_t *)&t454 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t454 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t454 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t454 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t454 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t454 + 8), t453);
        gm_tftb1odc739t5 t455 = gm_f_push_d6c76ud_2(t450, &t454);
        gm_l75 = t455;
        uint8_t t456 = (uint8_t)!((((uint8_t *)&gm_l75))[0] != 0);
        if (!t456) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l75) + 1, gm_srclfnv05vuf0b8, 412, 5);
        void * t457 = (void *)((uint8_t *)&F.l57);
        uint32_t t458 = gm_l52;
        gm_t88rcucg1b7uk t459 = gm_l50;
        gm_tbci5ospk5nnn t460;
        gm_f_zero_s25l990((void *)&t460, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t461 = F.l4;
        gm_tmun1frmr8p8u t462;
        GM_ST(uint8_t, (uint8_t *)&t462 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t462 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t462 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t462 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t462 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t462 + 8), t460);
        void * t463 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t459, &t462, t461);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ttggq7ng4kp3p t464;
        GM_ST(uint32_t, (uint8_t *)&t464 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t464 + 0), t458);
        GM_ST(void *, ((uint8_t *)&t464 + 8), t463);
        gm_trcmmd12cefb1 t465;
        GM_ST(uint8_t, (uint8_t *)&t465 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t465 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t465 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t465 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t465 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t465 + 8), t464);
        gm_tftb1odc739t5 t466 = gm_f_push_d6c76ud_2(t457, &t465);
        gm_l76 = t466;
    }
    {
        uint8_t t467 = (uint8_t)!((((uint8_t *)&gm_l76))[0] != 0);
        if (!t467) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l76) + 1, gm_srclfnv05vuf0b8, 413, 5);
        void * t468 = (void *)((uint8_t *)&F.l57);
        void * t469 = gm_l56;
        gm_trcmmd12cefb1 t470;
        GM_ST(uint8_t, (uint8_t *)&t470 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t470 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t470 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t470 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t470 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t470 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t470 + 8), t469);
        gm_tftb1odc739t5 t471 = gm_f_push_d6c76ud_2(t468, &t470);
        gm_l77 = t471;
        uint8_t t472 = (uint8_t)!((((uint8_t *)&gm_l77))[0] != 0);
        if (!t472) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l77) + 1, gm_srclfnv05vuf0b8, 414, 5);
        void * t473 = gm_l0;
        void * t474 = GM_LD(void *, ((uint8_t *)t473));
        gm_b16_8 t475 = GM_LD(gm_b16_8, ((uint8_t *)&F.l57));
        gm_tl874t2atnlh3 t476 = F.l4;
        void * t477 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t474, t475, t476);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t477;
        goto gm_fret;
    }
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_for_loop_b6hjsbq(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_for_loop_b6hjsbq F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    gm_tl874t2atnlh3 gm_l2; /* span */
    uint8_t gm_l3; /* is_range */
    gm_ts6oqppjh0ba3 gm_l4; /* op */
    void * gm_l5; /* src */
    void * gm_l6; /* e */
    gm_ts6oqppjh0ba3 gm_l7; /* op */
    void * gm_l8; /* lhs */
    void * gm_l9; /* rhs */
    void * gm_l10; /* lo */
    void * gm_l11; /* hi */
    gm_t88rcucg1b7uk gm_l12; /* elem */
    gm_t10fqegjtup5b gm_l13; /* <tmp> */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_t88rcucg1b7uk gm_l16; /* t */
    gm_t2i8ne5ibd7v4 gm_l17; /* c */
    GM_STACK_CHECK(&F, 1338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l18;
    void * gm_l19;
    gm_t8uadrbfpr7kk gm_l20;
    gm_tftb1odc739t5 gm_l21;
    void * t18 = gm_l1;
    gm_tl874t2atnlh3 t19 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t18) + 104));
    gm_l2 = t19;
    gm_l3 = ((uint8_t)0);
    {
        {
            void * t20 = gm_l1;
            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 56));
            uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)13ULL));
            if (!t23) {
                goto gm_lb2;
            }
            gm_ts6oqppjh0ba3 t24 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t21) + 8) + 8));
            gm_l4 = t24;
            gm_ts6oqppjh0ba3 t25 = gm_l4;
            gm_ts6oqppjh0ba3 t26;
            GM_ST(uint8_t, (uint8_t *)&t26 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)10ULL));
            gm_ts6oqppjh0ba3 t27;
            GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)11ULL));
            gm_t9ldr1q5hn9fq t28;
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t28 + 0), t26);
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t28 + 2), t27);
            uint8_t t29 = 0;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t28) + 0, ((uint8_t *)&t25))) t29 = 1;
            if (gm_eqbqb4gb1d92(((uint8_t *)&t28) + 2, ((uint8_t *)&t25))) t29 = 1;
            uint8_t t30 = (uint8_t)(t29);
            gm_l3 = t30;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    uint8_t t31 = gm_l3;
    uint8_t t32 = (uint8_t)!t31;
    if (t32) {
        void * t33 = gm_l1;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 56));
        {
            {
                uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t34) + 8) + 0));
                uint8_t t36 = (uint8_t)(t35 == ((uint8_t)19ULL));
                if (!t36) {
                    goto gm_lb4;
                }
                gm_l18 = ((uint8_t)1);
                goto gm_lb3;
            }
gm_lb4:;
            {
                gm_l18 = ((uint8_t)0);
                goto gm_lb3;
            }
gm_lb5:;
            gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 195, 12);
        }
gm_lb3:;
        uint8_t t37 = gm_l18;
        if (t37) {
            void * t38 = gm_l0;
            void * t39 = gm_l1;
            void * t40 = gm_f_for_iterator_cc5qo7n((void *)NULL, cx, NULL, t38, t39);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t40;
            goto gm_fret;
        }
        void * t41 = gm_l0;
        void * t42 = gm_l1;
        void * t43 = GM_LD(void *, (((uint8_t *)t42) + 56));
        gm_tkn42u7na3t81 t44;
        memset(&t44, 0, sizeof t44);
        void * t45 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t41, t43, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t45;
        {
            {
                void * t46 = gm_l0;
                void * t47 = gm_l1;
                void * t48 = gm_l5;
                void * t49 = gm_f_for_each_value_5qklbg7((void *)NULL, cx, NULL, t46, t47, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l19 = t49;
                uint8_t t50 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l19)) != 0);
                if (!t50) {
                    goto gm_lb7;
                }
                void * t51 = GM_LD(void *, ((uint8_t *)&gm_l19));
                gm_l6 = t51;
                void * t52 = gm_l6;
                F.ret = t52;
                goto gm_fret;
            }
gm_lb7:;
        }
gm_lb6:;
        void * t53 = gm_l0;
        void * t54 = gm_l1;
        void * t55 = GM_LD(void *, (((uint8_t *)t54) + 56));
        gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 72));
        gm_b16_8 t57;
        GM_ST(void *, (uint8_t *)&t57, (void *)(gm_skue5huof65fj));
        GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(79));
        gm_b0_1 t58 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t53, t56, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t59 = gm_l0;
        void * t60 = GM_LD(void *, ((uint8_t *)t59));
        gm_tl874t2atnlh3 t61 = gm_l2;
        void * t62 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t60, t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t62;
        goto gm_fret;
    }
    {
        {
            void * t63 = gm_l1;
            void * t64 = GM_LD(void *, (((uint8_t *)t63) + 56));
            uint8_t t65 = GM_LD(uint8_t, ((((uint8_t *)t64) + 8) + 0));
            uint8_t t66 = (uint8_t)(t65 == ((uint8_t)13ULL));
            if (!t66) {
                goto gm_lb9;
            }
            gm_ts6oqppjh0ba3 t67 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t64) + 8) + 8));
            gm_l7 = t67;
            void * t68 = GM_LD(void *, (((((uint8_t *)t64) + 8) + 8) + 8));
            gm_l8 = t68;
            void * t69 = GM_LD(void *, (((((uint8_t *)t64) + 8) + 8) + 16));
            gm_l9 = t69;
            void * t70 = gm_l0;
            void * t71 = gm_l8;
            gm_tkn42u7na3t81 t72;
            memset(&t72, 0, sizeof t72);
            void * t73 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t70, t71, t72);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l10 = t73;
            void * t74 = gm_l0;
            void * t75 = gm_l9;
            gm_tkn42u7na3t81 t76;
            memset(&t76, 0, sizeof t76);
            void * t77 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t74, t75, t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t77;
            void * t78 = gm_l0;
            void * t79 = gm_l10;
            gm_t88rcucg1b7uk t80 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t79));
            void * t81 = gm_l11;
            gm_t88rcucg1b7uk t82 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t81));
            void * t83 = gm_l1;
            void * t84 = GM_LD(void *, (((uint8_t *)t83) + 56));
            gm_tl874t2atnlh3 t85 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t84) + 72));
            gm_b16_8 t86;
            GM_ST(void *, (uint8_t *)&t86, (void *)(gm_sp6ona76fn0di));
            GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(12));
            gm_t88rcucg1b7uk t87 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t78, t80, t82, t85, t86);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l12 = t87;
            gm_t88rcucg1b7uk t88 = gm_l12;
            void * t89 = gm_l10;
            gm_t88rcucg1b7uk t90 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t89));
            void * t91 = gm_l11;
            gm_t88rcucg1b7uk t92 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t91));
            gm_t10fqegjtup5b t93;
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t93 + 0), t88);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t93 + 4), t90);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t93 + 8), t92);
            gm_l13 = t93;
            void * t94 = (void *)((uint8_t *)&gm_l13);
            uint64_t t95 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t96;
            GM_ST(void *, (uint8_t *)&t96, (void *)(((uint8_t *)t94 + (uintptr_t)((uint64_t)0ULL) * 4)));
            GM_ST(uintptr_t, (uint8_t *)&t96 + 8, (uintptr_t)(t95));
            gm_l14 = t96;
            gm_l15 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t97 = gm_l15;
                    uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint8_t t99 = (t97 < t98);
                    if (!t99) {
                        goto gm_lb10;
                    }
                    {
                        void * t100 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        uint64_t t101 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint64_t t102 = gm_l15;
                        {
                            {
                                gm_t88rcucg1b7uk t103 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t100) + (uintptr_t)t102 * 4));
                                gm_l16 = t103;
                                {
                                    {
                                        {
                                            void * t104 = gm_l0;
                                            void * t105 = (void *)(((uint8_t *)t104) + 96);
                                            void * t106 = gm_l0;
                                            void * t107 = GM_LD(void *, ((uint8_t *)t106));
                                            void * t108 = (void *)(((uint8_t *)t107) + 8);
                                            gm_t88rcucg1b7uk t109 = gm_l16;
                                            gm_t9qkh0rsooc8d t110;
                                            GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)1ULL));
                                            gm_f_set_fallback_s66n99d((void *)&gm_l20, (void *)NULL, cx, NULL, t105, t108, t109, t110);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint8_t t111 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
                                        if (!t111) {
                                            goto gm_lb16;
                                        }
                                        gm_t2i8ne5ibd7v4 t112 = GM_LD(gm_t2i8ne5ibd7v4, ((uint8_t *)&gm_l20));
                                        gm_l17 = t112;
                                        {
                                            void * t113 = gm_l0;
                                            void * t114 = GM_LD(void *, ((uint8_t *)t113));
                                            void * t115 = gm_l0;
                                            void * t116 = GM_LD(void *, ((uint8_t *)t115));
                                            void * t117 = gm_l1;
                                            void * t118 = GM_LD(void *, (((uint8_t *)t117) + 56));
                                            gm_tl874t2atnlh3 t119 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t118) + 72));
                                            gm_t88rcucg1b7uk t120 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l17));
                                            gm_tl874t2atnlh3 t121 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l17) + 4));
                                            gm_t4gut2c9fj1kt t122;
                                            gm_f_early_fallback_error_4lq49mb((void *)&t122, (void *)NULL, cx, NULL, t116, t119, t120, t121);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b0_1 t123 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t114, &t122);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb10;
                                    }
gm_lb16:;
                                }
gm_lb15:;
                                goto gm_lb13;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 205, 5);
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint64_t t124 = gm_l15;
                    uint64_t r125; bool o126 = __builtin_add_overflow(t124, ((uint64_t)1ULL), &r125);
                    uint64_t t127 = r125;
                    gm_l15 = t127;
                }
            }
gm_lb10:;
            {
                void * t128 = gm_l0;
                void * t129 = (void *)(((uint8_t *)t128) + 304);
                gm_t88rcucg1b7uk t130 = gm_l12;
                void * t131 = gm_l1;
                void * t132 = GM_LD(void *, (((uint8_t *)t131) + 56));
                gm_tl874t2atnlh3 t133 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t132) + 72));
                gm_b16_8 t134;
                GM_ST(void *, (uint8_t *)&t134, (void *)(gm_sl4ns6hobicht));
                GM_ST(uintptr_t, (uint8_t *)&t134 + 8, (uintptr_t)(5));
                gm_t91vm1g0k2rpm t135;
                GM_ST(uint16_t, (uint8_t *)&t135 + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&t135 + 36, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t135 + 0), t130);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t135 + 4), t133);
                GM_ST(gm_b16_8, ((uint8_t *)&t135 + 16), t134);
                GM_ST(uint8_t, ((uint8_t *)&t135 + 32), ((uint8_t)1));
                GM_ST(uint8_t, ((uint8_t *)&t135 + 33), ((uint8_t)0));
                gm_tpm220j5qhjke t136;
                GM_ST(uint8_t, (uint8_t *)&t136 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t136 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t136 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)3ULL));
                GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t136 + 8), t135);
                gm_tftb1odc739t5 t137 = gm_f_push_7koe9lk(t129, &t136);
                gm_l21 = t137;
            }
            uint8_t t138 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
            if (!t138) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l21) + 1, gm_srclfnv05vuf0b8, 211, 5);
            void * t139 = gm_l0;
            void * t140 = gm_l1;
            void * t141 = gm_l10;
            void * t142 = gm_l11;
            gm_t88rcucg1b7uk t143 = gm_l12;
            gm_ts6oqppjh0ba3 t144 = gm_l7;
            uint8_t t145 = GM_LD(uint8_t, (((uint8_t *)&t144) + 0));
            uint8_t t146 = (uint8_t)((t145 == ((uint8_t)11ULL)));
            gm_ts6oqppjh0ba3 t147;
            GM_ST(uint8_t, (uint8_t *)&t147 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)11ULL));
            void * t148 = gm_f_range_loop_44fv3au((void *)NULL, cx, NULL, t139, t140, t141, t142, t143, t146);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t148;
            goto gm_fret;
        }
gm_lb9:;
        void * t149 = gm_l0;
        void * t150 = GM_LD(void *, ((uint8_t *)t149));
        gm_tl874t2atnlh3 t151 = gm_l2;
        void * t152 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t150, t151);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t152;
        goto gm_fret;
    }
gm_lb8:;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_in_expr_su8ofmp(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint8_t a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_in_expr_su8ofmp F;
    void * gm_l0; /* cx */
    void * gm_l1; /* checked */
    void * gm_l2; /* container */
    uint8_t gm_l3; /* negated */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    void * gm_l6; /* elem */
    gm_ts6oqppjh0ba3 gm_l7; /* op */
    void * gm_l8; /* lhs */
    void * gm_l9; /* rhs */
    void * gm_l10; /* lo */
    void * gm_l11; /* hi */
    gm_t88rcucg1b7uk gm_l12; /* ty */
    gm_b16_8 gm_l13; /* elems */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    uint8_t gm_l17; /* inline */
    gm_b16_8 gm_l18; /* elems */
    gm_b16_8 gm_l19; /* elems */
    gm_t88rcucg1b7uk gm_l21; /* et */
    uint8_t gm_l22; /* wraps */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* i */
    void * gm_l26; /* v */
    gm_t88rcucg1b7uk gm_l27; /* vt */
    gm_t88rcucg1b7uk gm_l28; /* joined */
    gm_t88rcucg1b7uk gm_l31; /* jr */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    void * gm_l34; /* v */
    void * gm_l35; /* m */
    gm_t88rcucg1b7uk gm_l36; /* mt */
    void * gm_l37; /* c */
    void * gm_l38; /* s */
    gm_t88rcucg1b7uk gm_l39; /* ct */
    gm_tbngattl1fo51 gm_l40; /* r */
    uint32_t gm_l41; /* t */
    void * gm_l43; /* lo */
    void * gm_l44; /* hi */
    gm_t88rcucg1b7uk gm_l45; /* item */
    gm_t88rcucg1b7uk gm_l46; /* e */
    gm_t88rcucg1b7uk gm_l47; /* e */
    gm_t88rcucg1b7uk gm_l48; /* e */
    gm_b16_8 gm_l49; /* es */
    gm_b16_8 gm_l50; /* es */
    gm_tkn42u7na3t81 gm_l51; /* joined */
    uint64_t gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint64_t gm_l54; /* k */
    gm_t88rcucg1b7uk gm_l55; /* a */
    gm_t88rcucg1b7uk gm_l56; /* b */
    gm_t88rcucg1b7uk gm_l57; /* j */
    uint32_t gm_l58; /* t */
    uint64_t gm_l61; /* <tmp> */
    uint64_t gm_l62; /* <tmp> */
    uint64_t gm_l63; /* k */
    void * gm_l64; /* field */
    gm_t88rcucg1b7uk gm_l65; /* jt */
    void * gm_l67; /* agg */
    gm_t88rcucg1b7uk gm_l68; /* rt */
    gm_t88rcucg1b7uk gm_l69; /* ri */
    gm_t88rcucg1b7uk gm_l70; /* et */
    GM_STACK_CHECK(&F, 5791u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tftb1odc739t5 gm_l71;
    uint8_t gm_l72;
    gm_toqf51949ppls gm_l73;
    void * gm_l74;
    uint8_t gm_l75;
    uint8_t gm_l76;
    gm_t53at80pfdus3 gm_l77;
    uint8_t gm_l78;
    uint8_t gm_l79;
    gm_t53at80pfdus3 gm_l80;
    uint8_t gm_l81;
    gm_th2lqbo77pvsc gm_l82;
    gm_tftb1odc739t5 gm_l83;
    uint8_t gm_l84;
    gm_th2lqbo77pvsc gm_l85;
    gm_tftb1odc739t5 gm_l86;
    gm_tftb1odc739t5 gm_l87;
    void * gm_l88;
    gm_thetuhtouve7f gm_l89;
    gm_tftb1odc739t5 gm_l90;
    gm_t53at80pfdus3 gm_l91;
    gm_tabb710d9mq2e gm_l92;
    gm_t53at80pfdus3 gm_l93;
    uint8_t gm_l94;
    uint8_t gm_l95;
    gm_t9qkh0rsooc8d gm_l96;
    gm_tabb710d9mq2e gm_l97;
    gm_tftb1odc739t5 gm_l98;
    gm_tftb1odc739t5 gm_l99;
    gm_tftb1odc739t5 gm_l100;
    uint8_t gm_l101;
    gm_th2lqbo77pvsc gm_l102;
    gm_tabb710d9mq2e gm_l103;
    {
        void * t86 = gm_l0;
        void * t87 = GM_LD(void *, ((uint8_t *)t86));
        void * t88 = (void *)(((uint8_t *)t87) + 8);
        gm_l5 = t88;
        void * t89 = gm_l1;
        gm_l6 = t89;
        {
            {
                void * t90 = gm_l2;
                uint8_t t91 = GM_LD(uint8_t, ((((uint8_t *)t90) + 8) + 0));
                uint8_t t92 = (uint8_t)(t91 == ((uint8_t)13ULL));
                if (!t92) {
                    goto gm_lb2;
                }
                gm_ts6oqppjh0ba3 t93 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t90) + 8) + 8));
                gm_l7 = t93;
                void * t94 = GM_LD(void *, (((((uint8_t *)t90) + 8) + 8) + 8));
                gm_l8 = t94;
                void * t95 = GM_LD(void *, (((((uint8_t *)t90) + 8) + 8) + 16));
                gm_l9 = t95;
                gm_ts6oqppjh0ba3 t96 = gm_l7;
                gm_ts6oqppjh0ba3 t97;
                GM_ST(uint8_t, (uint8_t *)&t97 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)10ULL));
                gm_ts6oqppjh0ba3 t98;
                GM_ST(uint8_t, (uint8_t *)&t98 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)11ULL));
                gm_t9ldr1q5hn9fq t99;
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t99 + 0), t97);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t99 + 2), t98);
                uint8_t t100 = 0;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t99) + 0, ((uint8_t *)&t96))) t100 = 1;
                if (gm_eqbqb4gb1d92(((uint8_t *)&t99) + 2, ((uint8_t *)&t96))) t100 = 1;
                uint8_t t101 = (uint8_t)(t100);
                if (!t101) {
                    goto gm_lb2;
                }
                void * t102 = gm_l0;
                void * t103 = gm_l8;
                void * t104 = gm_l6;
                gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t104));
                gm_tkn42u7na3t81 t106;
                GM_ST(uint8_t, (uint8_t *)&t106 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t106 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t106), t105);
                ((uint8_t *)&t106)[4] = 1;
                void * t107 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t102, t103, t106);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t107;
                void * t108 = gm_l0;
                void * t109 = gm_l9;
                void * t110 = gm_l6;
                gm_t88rcucg1b7uk t111 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t110));
                gm_tkn42u7na3t81 t112;
                GM_ST(uint8_t, (uint8_t *)&t112 + 5, 0);
                GM_ST(uint16_t, (uint8_t *)&t112 + 6, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t112), t111);
                ((uint8_t *)&t112)[4] = 1;
                void * t113 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t108, t109, t112);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t113;
                void * t114 = gm_l0;
                void * t115 = gm_l6;
                gm_t88rcucg1b7uk t116 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t115));
                void * t117 = gm_l10;
                gm_t88rcucg1b7uk t118 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t117));
                gm_tl874t2atnlh3 t119 = gm_l4;
                gm_b16_8 t120;
                GM_ST(void *, (uint8_t *)&t120, (void *)(gm_su22guvkav5b5));
                GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(20));
                gm_t88rcucg1b7uk t121 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t114, t116, t118, t119, t120);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l12 = t121;
                void * t122 = gm_l0;
                gm_t88rcucg1b7uk t123 = gm_l12;
                void * t124 = gm_l11;
                gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t124));
                gm_tl874t2atnlh3 t126 = gm_l4;
                gm_b16_8 t127;
                GM_ST(void *, (uint8_t *)&t127, (void *)(gm_su22guvkav5b5));
                GM_ST(uintptr_t, (uint8_t *)&t127 + 8, (uintptr_t)(20));
                gm_t88rcucg1b7uk t128 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t122, t123, t125, t126, t127);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t129 = gm_l0;
                void * t130 = (void *)(((uint8_t *)t129) + 304);
                gm_t88rcucg1b7uk t131 = gm_l12;
                gm_tl874t2atnlh3 t132 = gm_l4;
                gm_t2i8ne5ibd7v4 t133;
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t133 + 0), t131);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t133 + 4), t132);
                gm_tpm220j5qhjke t134;
                GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t134 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t134 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t134 + 40, 0);
                GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t2i8ne5ibd7v4, ((uint8_t *)&t134 + 8), t133);
                gm_tftb1odc739t5 t135 = gm_f_push_7koe9lk(t130, &t134);
                gm_l71 = t135;
                uint8_t t136 = (uint8_t)!((((uint8_t *)&gm_l71))[0] != 0);
                if (!t136) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l71) + 1, gm_srclfnv05vuf0b8, 14, 9);
                void * t137 = gm_l0;
                void * t138 = gm_l6;
                gm_b16_8 t139 = gm_f_empty_slice_vj3ckdj_2();
                gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&t139));
                void * t141 = gm_l10;
                void * t142 = gm_l11;
                gm_t88rcucg1b7uk t143 = gm_l12;
                gm_ts6oqppjh0ba3 t144 = gm_l7;
                uint8_t t145 = GM_LD(uint8_t, (((uint8_t *)&t144) + 0));
                uint8_t t146 = (uint8_t)((t145 == ((uint8_t)11ULL)));
                uint8_t t147 = gm_l3;
                gm_tl874t2atnlh3 t148 = gm_l4;
                gm_ts6oqppjh0ba3 t149;
                GM_ST(uint8_t, (uint8_t *)&t149 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)11ULL));
                void * t150 = gm_f_range_test_tqcppmu((void *)NULL, cx, NULL, t137, t138, t140, t141, t142, t143, t146, t147, t148);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t150;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        {
            {
                void * t151 = gm_l2;
                uint8_t t152 = GM_LD(uint8_t, ((((uint8_t *)t151) + 8) + 0));
                uint8_t t153 = (uint8_t)(t152 == ((uint8_t)10ULL));
                if (!t153) {
                    goto gm_lb4;
                }
                gm_b16_8 t154 = GM_LD(gm_b16_8, ((((uint8_t *)t151) + 8) + 8));
                gm_l13 = t154;
                gm_b16_8 t155 = gm_l13;
                gm_b16_8 t156 = GM_LD(gm_b16_8, ((uint8_t *)&t155));
                uint8_t t157 = gm_f_has_spread_bndtpd6(t156);
                uint8_t t158 = (uint8_t)!t157;
                if (!t158) {
                    goto gm_lb4;
                }
                gm_l15 = ((uint64_t)0ULL);
                uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                gm_l14 = t159;
                {
                    for (;;) {
                        uint64_t t160 = gm_l15;
                        uint64_t t161 = gm_l14;
                        uint8_t t162 = (t160 < t161);
                        if (!t162) {
                            goto gm_lb5;
                        }
                        {
                            {
                                {
                                    uint64_t t163 = gm_l15;
                                    gm_l16 = t163;
                                    void * t164 = gm_l0;
                                    void * t165 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                    uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint64_t t167 = gm_l16;
                                    void * t168 = (void *)((((uint8_t *)t165) + (uintptr_t)t167 * 136) + 40);
                                    void * t169 = gm_l6;
                                    gm_t88rcucg1b7uk t170 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t169));
                                    gm_f_is_pattern_operand_p51tban((void *)&gm_l73, (void *)NULL, cx, NULL, t164, t168, t170);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    {
                                        {
                                            uint8_t t171 = (uint8_t)((((uint8_t *)&gm_l73))[64] != 0);
                                            if (t171) {
                                                goto gm_lb11;
                                            }
                                            gm_l72 = ((uint8_t)0);
                                            goto gm_lb10;
                                        }
gm_lb11:;
                                        {
                                            gm_l72 = ((uint8_t)1);
                                            goto gm_lb10;
                                        }
gm_lb12:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 21, 16);
                                    }
gm_lb10:;
                                    uint8_t t172 = gm_l72;
                                    if (t172) {
                                        void * t173 = gm_l0;
                                        void * t174 = gm_l6;
                                        gm_b16_8 t175 = gm_l13;
                                        gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&t175));
                                        uint8_t t177 = gm_l3;
                                        gm_tl874t2atnlh3 t178 = gm_l4;
                                        void * t179 = gm_f_in_patterns_mi6p7hb((void *)NULL, cx, NULL, t173, t174, t176, t177, t178);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t179;
                                        goto gm_fret;
                                    }
                                    goto gm_lb8;
                                }
gm_lb9:;
                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 20, 9);
                            }
gm_lb8:;
                        }
gm_lb7:;
                        uint64_t t180 = gm_l15;
                        uint64_t r181; bool o182 = __builtin_add_overflow(t180, ((uint64_t)1ULL), &r181);
                        uint64_t t183 = r181;
                        gm_l15 = t183;
                    }
                }
gm_lb5:;
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
        gm_l17 = ((uint8_t)0);
        {
            {
                void * t184 = gm_l2;
                uint8_t t185 = GM_LD(uint8_t, ((((uint8_t *)t184) + 8) + 0));
                uint8_t t186 = (uint8_t)(t185 == ((uint8_t)10ULL));
                if (!t186) {
                    goto gm_lb14;
                }
                gm_b16_8 t187 = GM_LD(gm_b16_8, ((((uint8_t *)t184) + 8) + 8));
                gm_l18 = t187;
                gm_b16_8 t188 = gm_l18;
                gm_b16_8 t189 = GM_LD(gm_b16_8, ((uint8_t *)&t188));
                uint8_t t190 = gm_f_has_spread_bndtpd6(t189);
                uint8_t t191 = (uint8_t)!t190;
                if (!t191) {
                    goto gm_lb14;
                }
                gm_l17 = ((uint8_t)1);
                goto gm_lb13;
            }
gm_lb14:;
        }
gm_lb13:;
    }
    {
        {
            {
                {
                    {
                        uint8_t t194 = gm_l17;
                        if (!t194) {
                            goto gm_lb16;
                        }
                        void * t195 = gm_l2;
                        uint8_t t196 = GM_LD(uint8_t, ((((uint8_t *)t195) + 8) + 0));
                        uint8_t t197 = (uint8_t)(t196 == ((uint8_t)10ULL));
                        if (!t197) {
                            goto gm_lb16;
                        }
                        gm_b16_8 t198 = GM_LD(gm_b16_8, ((((uint8_t *)t195) + 8) + 8));
                        gm_l19 = t198;
                        {
                            {
                                gm_trqfvmjtt4sij t200;
                                gm_f_list_s1kpkpr((void *)&t200, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll193;
                                }
                                F.l20 = t200;
                                void * t201 = gm_l0;
                                void * t202 = (void *)(((uint8_t *)t201) + 96);
                                void * t203 = gm_l0;
                                void * t204 = GM_LD(void *, ((uint8_t *)t203));
                                void * t205 = gm_l6;
                                gm_t88rcucg1b7uk t206 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t205));
                                gm_t88rcucg1b7uk t207 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t202, t204, t206);
                                if (gm_unw.kind) {
                                    goto gm_ld199_1;
                                }
                                gm_l21 = t207;
                                void * t208 = gm_l5;
                                gm_t88rcucg1b7uk t209 = gm_l21;
                                gm_f_kind_jcnt4hm((void *)&gm_l77, t208, GM_CONV(gm_csguankko4lmhd, t209));
                                {
                                    {
                                        uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&gm_l77) + 0));
                                        uint8_t t211 = (uint8_t)(t210 == ((uint8_t)13ULL));
                                        if (!t211) {
                                            goto gm_lb19;
                                        }
                                        gm_l76 = ((uint8_t)1);
                                        goto gm_lb18;
                                    }
gm_lb19:;
                                    {
                                        uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&gm_l77) + 0));
                                        uint8_t t213 = (uint8_t)(t212 == ((uint8_t)14ULL));
                                        if (!t213) {
                                            goto gm_lb20;
                                        }
                                        gm_l76 = ((uint8_t)1);
                                        goto gm_lb18;
                                    }
gm_lb20:;
                                    {
                                        gm_l76 = ((uint8_t)0);
                                        goto gm_lb18;
                                    }
gm_lb21:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 34, 18);
                                }
gm_lb18:;
                                uint8_t t214 = gm_l76;
                                if (t214) {
                                    void * t215 = gm_l5;
                                    gm_t88rcucg1b7uk t216 = gm_l21;
                                    uint8_t t217 = gm_f_has_infer_3o82a0b(t215, GM_CONV(gm_csguankko4lmhd, t216));
                                    uint8_t t218 = (uint8_t)!t217;
                                    gm_l75 = t218;
                                } else {
                                    gm_l75 = ((uint8_t)0);
                                }
                                uint8_t t219 = gm_l75;
                                gm_l22 = t219;
                                gm_l24 = ((uint64_t)0ULL);
                                uint64_t t220 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                gm_l23 = t220;
                                {
                                    for (;;) {
                                        uint64_t t221 = gm_l24;
                                        uint64_t t222 = gm_l23;
                                        uint8_t t223 = (t221 < t222);
                                        if (!t223) {
                                            goto gm_lb22;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t224 = gm_l24;
                                                    gm_l25 = t224;
                                                    void * t225 = gm_l0;
                                                    void * t226 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                                    uint64_t t227 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                                    uint64_t t228 = gm_l25;
                                                    void * t229 = (void *)((((uint8_t *)t226) + (uintptr_t)t228 * 136) + 40);
                                                    void * t230 = gm_l6;
                                                    gm_t88rcucg1b7uk t231 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t230));
                                                    gm_tkn42u7na3t81 t232;
                                                    GM_ST(uint8_t, (uint8_t *)&t232 + 5, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t232 + 6, 0);
                                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t232), t231);
                                                    ((uint8_t *)&t232)[4] = 1;
                                                    void * t233 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t225, t229, t232);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld199_1;
                                                    }
                                                    gm_l26 = t233;
                                                    void * t234 = gm_l0;
                                                    void * t235 = (void *)(((uint8_t *)t234) + 96);
                                                    void * t236 = gm_l0;
                                                    void * t237 = GM_LD(void *, ((uint8_t *)t236));
                                                    void * t238 = gm_l26;
                                                    gm_t88rcucg1b7uk t239 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t238));
                                                    gm_t88rcucg1b7uk t240 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t235, t237, t239);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld199_1;
                                                    }
                                                    gm_l27 = t240;
                                                    {
                                                        {
                                                            uint8_t t241 = gm_l22;
                                                            if (!t241) {
                                                                goto gm_lb28;
                                                            }
                                                            gm_t88rcucg1b7uk t242 = gm_l27;
                                                            gm_t88rcucg1b7uk t243 = gm_l21;
                                                            uint8_t t244 = (!gm_eq9m6mvtmgde(((uint8_t *)&t242), ((uint8_t *)&t243)));
                                                            if (!t244) {
                                                                goto gm_lb28;
                                                            }
                                                            void * t245 = gm_l5;
                                                            gm_t88rcucg1b7uk t246 = gm_l27;
                                                            gm_f_kind_jcnt4hm((void *)&gm_l80, t245, GM_CONV(gm_csguankko4lmhd, t246));
                                                            {
                                                                {
                                                                    uint8_t t247 = GM_LD(uint8_t, (((uint8_t *)&gm_l80) + 0));
                                                                    uint8_t t248 = (uint8_t)(t247 == ((uint8_t)23ULL));
                                                                    if (!t248) {
                                                                        goto gm_lb30;
                                                                    }
                                                                    gm_l79 = ((uint8_t)1);
                                                                    goto gm_lb29;
                                                                }
gm_lb30:;
                                                                {
                                                                    gm_l79 = ((uint8_t)0);
                                                                    goto gm_lb29;
                                                                }
gm_lb31:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 38, 44);
                                                            }
gm_lb29:;
                                                            uint8_t t249 = gm_l79;
                                                            if (t249) {
                                                                gm_l78 = ((uint8_t)1);
                                                            } else {
                                                                void * t250 = gm_l0;
                                                                gm_t88rcucg1b7uk t251 = gm_l27;
                                                                gm_t88rcucg1b7uk t252 = gm_l21;
                                                                gm_f_coercion_steps_ibqvhta((void *)&gm_l82, (void *)NULL, cx, NULL, t250, t251, t252);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ld199_1;
                                                                }
                                                                {
                                                                    {
                                                                        uint8_t t253 = (uint8_t)((((uint8_t *)&gm_l82))[16] != 0);
                                                                        if (t253) {
                                                                            goto gm_lb33;
                                                                        }
                                                                        gm_l81 = ((uint8_t)0);
                                                                        goto gm_lb32;
                                                                    }
gm_lb33:;
                                                                    {
                                                                        gm_l81 = ((uint8_t)1);
                                                                        goto gm_lb32;
                                                                    }
gm_lb34:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 38, 73);
                                                                }
gm_lb32:;
                                                                uint8_t t254 = gm_l81;
                                                                gm_l78 = t254;
                                                            }
                                                            uint8_t t255 = gm_l78;
                                                            if (!t255) {
                                                                goto gm_lb28;
                                                            }
                                                            void * t256 = gm_l0;
                                                            void * t257 = gm_l26;
                                                            gm_t88rcucg1b7uk t258 = gm_l21;
                                                            void * t259 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t256, t257, t258);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld199_1;
                                                            }
                                                            gm_l26 = t259;
                                                            goto gm_lb27;
                                                        }
gm_lb28:;
                                                    }
gm_lb27:;
                                                    void * t260 = (void *)((uint8_t *)&F.l20);
                                                    void * t261 = gm_l26;
                                                    gm_tftb1odc739t5 t262 = gm_f_push_pf02nv6(t260, t261);
                                                    gm_l83 = t262;
                                                    uint8_t t263 = (uint8_t)!((((uint8_t *)&gm_l83))[0] != 0);
                                                    if (!t263) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l83) + 1, gm_srclfnv05vuf0b8, 41, 13);
                                                    goto gm_lb25;
                                                }
gm_lb26:;
                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 35, 9);
                                            }
gm_lb25:;
                                        }
gm_lb24:;
                                        uint64_t t264 = gm_l24;
                                        uint64_t r265; bool o266 = __builtin_add_overflow(t264, ((uint64_t)1ULL), &r265);
                                        uint64_t t267 = r265;
                                        gm_l24 = t267;
                                    }
                                }
gm_lb22:;
                            }
                            {
                                void * t268 = gm_l0;
                                void * t269 = gm_l6;
                                gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
                                gm_t88rcucg1b7uk t272 = gm_f_join_members_97aedtg((void *)NULL, cx, NULL, t268, t269, t271);
                                if (gm_unw.kind) {
                                    goto gm_ld199_1;
                                }
                                gm_l28 = t272;
                                gm_t88rcucg1b7uk t273 = gm_l28;
                                void * t274 = gm_l6;
                                gm_t88rcucg1b7uk t275 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t274));
                                uint8_t t276 = (!gm_eq9m6mvtmgde(((uint8_t *)&t273), ((uint8_t *)&t275)));
                                if (t276) {
                                    void * t277 = gm_l0;
                                    void * t278 = gm_l6;
                                    gm_t88rcucg1b7uk t279 = gm_l28;
                                    void * t280 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t277, t278, t279);
                                    if (gm_unw.kind) {
                                        goto gm_ld199_1;
                                    }
                                    gm_l6 = t280;
                                }
                                gm_trqfvmjtt4sij t281;
                                gm_f_list_vp1djv1_2((void *)&t281, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ld199_1;
                                }
                                F.l29 = t281;
                                gm_trqfvmjtt4sij t282;
                                gm_f_list_nof7vfj((void *)&t282, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ld199_1;
                                }
                                F.l30 = t282;
                                void * t283 = gm_l0;
                                void * t284 = (void *)(((uint8_t *)t283) + 96);
                                void * t285 = gm_l0;
                                void * t286 = GM_LD(void *, ((uint8_t *)t285));
                                gm_t88rcucg1b7uk t287 = gm_l28;
                                gm_t88rcucg1b7uk t288 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t284, t286, t287);
                                if (gm_unw.kind) {
                                    goto gm_ld199_1;
                                }
                                gm_l31 = t288;
                                gm_b16_8 t289 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                gm_l32 = t289;
                                gm_l33 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t290 = gm_l33;
                                        uint64_t t291 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                        uint8_t t292 = (t290 < t291);
                                        if (!t292) {
                                            goto gm_lb35;
                                        }
                                        {
                                            void * t293 = GM_LD(void *, ((uint8_t *)&gm_l32));
                                            uint64_t t294 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                            uint64_t t295 = gm_l33;
                                            {
                                                {
                                                    void * t296 = GM_LD(void *, (((uint8_t *)t293) + (uintptr_t)t295 * 8));
                                                    gm_l34 = t296;
                                                    void * t297 = gm_l34;
                                                    gm_l35 = t297;
                                                    void * t298 = gm_l0;
                                                    void * t299 = (void *)(((uint8_t *)t298) + 96);
                                                    void * t300 = gm_l0;
                                                    void * t301 = GM_LD(void *, ((uint8_t *)t300));
                                                    void * t302 = gm_l35;
                                                    gm_t88rcucg1b7uk t303 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t302));
                                                    gm_t88rcucg1b7uk t304 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t299, t301, t303);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld199_1;
                                                    }
                                                    gm_l36 = t304;
                                                    {
                                                        {
                                                            gm_t88rcucg1b7uk t305 = gm_l36;
                                                            gm_t88rcucg1b7uk t306 = gm_l31;
                                                            uint8_t t307 = (!gm_eq9m6mvtmgde(((uint8_t *)&t305), ((uint8_t *)&t306)));
                                                            if (!t307) {
                                                                goto gm_lb41;
                                                            }
                                                            void * t308 = gm_l5;
                                                            gm_t88rcucg1b7uk t309 = gm_l36;
                                                            uint8_t t310 = gm_f_has_infer_3o82a0b(t308, GM_CONV(gm_csguankko4lmhd, t309));
                                                            uint8_t t311 = (uint8_t)!t310;
                                                            if (!t311) {
                                                                goto gm_lb41;
                                                            }
                                                            void * t312 = gm_l0;
                                                            gm_t88rcucg1b7uk t313 = gm_l36;
                                                            gm_t88rcucg1b7uk t314 = gm_l31;
                                                            gm_f_coercion_steps_ibqvhta((void *)&gm_l85, (void *)NULL, cx, NULL, t312, t313, t314);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld199_1;
                                                            }
                                                            {
                                                                {
                                                                    uint8_t t315 = (uint8_t)((((uint8_t *)&gm_l85))[16] != 0);
                                                                    if (t315) {
                                                                        goto gm_lb43;
                                                                    }
                                                                    gm_l84 = ((uint8_t)0);
                                                                    goto gm_lb42;
                                                                }
gm_lb43:;
                                                                {
                                                                    gm_l84 = ((uint8_t)1);
                                                                    goto gm_lb42;
                                                                }
gm_lb44:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 51, 59);
                                                            }
gm_lb42:;
                                                            uint8_t t316 = gm_l84;
                                                            if (!t316) {
                                                                goto gm_lb41;
                                                            }
                                                            void * t317 = gm_l0;
                                                            void * t318 = gm_l35;
                                                            gm_t88rcucg1b7uk t319 = gm_l31;
                                                            void * t320 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t317, t318, t319);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld199_1;
                                                            }
                                                            gm_l35 = t320;
                                                            goto gm_lb40;
                                                        }
gm_lb41:;
                                                    }
gm_lb40:;
                                                    void * t321 = gm_l0;
                                                    void * t322 = gm_l6;
                                                    gm_t88rcucg1b7uk t323 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t322));
                                                    void * t324 = gm_l35;
                                                    gm_t88rcucg1b7uk t325 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t324));
                                                    void * t326 = gm_l35;
                                                    gm_tl874t2atnlh3 t327 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t326) + 72));
                                                    gm_b16_8 t328;
                                                    GM_ST(void *, (uint8_t *)&t328, (void *)(gm_smdscldu1a8hg));
                                                    GM_ST(uintptr_t, (uint8_t *)&t328 + 8, (uintptr_t)(41));
                                                    gm_t88rcucg1b7uk t329 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t321, t323, t325, t327, t328);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld199_1;
                                                    }
                                                    void * t330 = (void *)((uint8_t *)&F.l29);
                                                    void * t331 = gm_l35;
                                                    gm_tftb1odc739t5 t332 = gm_f_push_d943vgp_2(t330, &(*(gm_th7vjdre624ls *)((uint8_t *)t331)));
                                                    gm_l86 = t332;
                                                    uint8_t t333 = (uint8_t)!((((uint8_t *)&gm_l86))[0] != 0);
                                                    if (!t333) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l86) + 1, gm_srclfnv05vuf0b8, 53, 13);
                                                    void * t334 = (void *)((uint8_t *)&F.l30);
                                                    void * t335 = gm_l35;
                                                    gm_t88rcucg1b7uk t336 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t335));
                                                    gm_tftb1odc739t5 t337 = gm_f_push_k3l9nic(t334, GM_CONV(gm_csguankko4lmhd, t336));
                                                    gm_l87 = t337;
                                                    uint8_t t338 = (uint8_t)!((((uint8_t *)&gm_l87))[0] != 0);
                                                    if (!t338) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l87) + 1, gm_srclfnv05vuf0b8, 54, 13);
                                                    goto gm_lb38;
                                                }
gm_lb39:;
                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 48, 9);
                                            }
gm_lb38:;
                                        }
gm_lb37:;
                                        uint64_t t339 = gm_l33;
                                        uint64_t r340; bool o341 = __builtin_add_overflow(t339, ((uint64_t)1ULL), &r340);
                                        uint64_t t342 = r340;
                                        gm_l33 = t342;
                                    }
                                }
gm_lb35:;
                            }
                            {
                                void * t343 = gm_l5;
                                gm_b16_8 t344 = GM_LD(gm_b16_8, ((uint8_t *)&F.l30));
                                gm_b16_8 t345 = GM_LD(gm_b16_8, ((uint8_t *)&t344));
                                gm_t88rcucg1b7uk t346 = gm_f_tuple_l3i6trt((void *)NULL, cx, NULL, t343, t345);
                                if (gm_unw.kind) {
                                    goto gm_ld199_1;
                                }
                                gm_b16_8 t347 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                                void * t348 = gm_l2;
                                gm_tl874t2atnlh3 t349 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t348) + 72));
                                gm_tmun1frmr8p8u t350;
                                memset(&t350, 0, sizeof t350);
                                GM_ST(uint8_t, ((uint8_t *)&t350 + 0), ((uint8_t)34ULL));
                                GM_ST(gm_b16_8, ((uint8_t *)&t350 + 8), t347);
                                void * t351 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t346, &t350, t349);
                                if (gm_unw.kind) {
                                    goto gm_ld199_1;
                                }
                                gm_l74 = t351;
                            }
                        }
                        {
                            void * t352 = (void *)((uint8_t *)&F.l20);
                            gm_f_deinit_pal9hnf(t352);
                        }
                        goto gm_ls353;
gm_ld199_1:;
                        {
                            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
                            void * t354 = (void *)((uint8_t *)&F.l20);
                            gm_f_deinit_pal9hnf(t354);
                            gm_unw = gm_saved;
                        }
                        goto gm_ll193;
gm_ls353:;
gm_lb17:;
                    }
                    {
                        void * t355 = gm_l74;
                        gm_l37 = t355;
                        goto gm_lb15;
                    }
                }
                goto gm_ls356;
gm_ll193:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741839) { gm_unw.kind = GM_NONE; goto gm_lb16; }
                goto gm_ll192;
gm_ls356:;
gm_lb16:;
            }
            {
                void * t357 = gm_l0;
                void * t358 = gm_l2;
                gm_tkn42u7na3t81 t359;
                memset(&t359, 0, sizeof t359);
                void * t360 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t357, t358, t359);
                if (gm_unw.kind) {
                    goto gm_ll192;
                }
                gm_l37 = t360;
            }
        }
        goto gm_ls361;
gm_ll192:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741838) { gm_unw.kind = GM_NONE; goto gm_lb15; }
        goto gm_lad;
gm_ls361:;
gm_lb15:;
    }
    {
        void * t362 = gm_l37;
        gm_l37 = t362;
        {
            {
                void * t363 = gm_l0;
                void * t364 = gm_l37;
                void * t365 = gm_f_using_slice_792h6nm((void *)NULL, cx, NULL, t363, t364);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l88 = t365;
                uint8_t t366 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l88)) != 0);
                if (!t366) {
                    goto gm_lb46;
                }
                void * t367 = GM_LD(void *, ((uint8_t *)&gm_l88));
                gm_l38 = t367;
                void * t368 = gm_l38;
                gm_l37 = t368;
                goto gm_lb45;
            }
gm_lb46:;
            void * t369 = gm_l0;
            void * t370 = gm_l37;
            gm_th2lqbo77pvsc t371;
            memset(&t371, 0, sizeof t371);
            gm_b0_1 t372 = gm_f_note_embedded_read_65rhfav((void *)NULL, cx, NULL, t369, t370, &t371);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
gm_lb45:;
        void * t373 = gm_l0;
        void * t374 = (void *)(((uint8_t *)t373) + 96);
        void * t375 = gm_l0;
        void * t376 = GM_LD(void *, ((uint8_t *)t375));
        void * t377 = gm_l37;
        gm_t88rcucg1b7uk t378 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t377));
        gm_t88rcucg1b7uk t379 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t374, t376, t378);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l39 = t379;
        {
            {
                void * t380 = gm_l0;
                void * t381 = GM_LD(void *, ((uint8_t *)t380));
                gm_t88rcucg1b7uk t382 = gm_l39;
                gm_thetuhtouve7f t383 = gm_f_range_of_dmmo768((void *)NULL, cx, NULL, t381, t382);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l89 = t383;
                uint8_t t384 = (uint8_t)((((uint8_t *)&gm_l89))[8] != 0);
                if (!t384) {
                    goto gm_lb48;
                }
                gm_tbngattl1fo51 t385 = GM_LD(gm_tbngattl1fo51, ((uint8_t *)&gm_l89));
                gm_l40 = t385;
                void * t386 = gm_l0;
                void * t387 = gm_l6;
                gm_t88rcucg1b7uk t388 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t387));
                gm_t88rcucg1b7uk t389 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                gm_tl874t2atnlh3 t390 = gm_l4;
                gm_b16_8 t391;
                GM_ST(void *, (uint8_t *)&t391, (void *)(gm_sg8s3e7n1hsck));
                GM_ST(uintptr_t, (uint8_t *)&t391 + 8, (uintptr_t)(33));
                gm_t88rcucg1b7uk t392 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t386, t388, t389, t390, t391);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t393 = gm_l0;
                gm_t88rcucg1b7uk t394 = gm_l39;
                gm_tl874t2atnlh3 t395 = gm_l4;
                uint32_t t396 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t393, t394, t395);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l41 = t396;
                {
                    gm_trqfvmjtt4sij t397;
                    gm_f_list_ir0h3tc_2((void *)&t397, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l42 = t397;
                }
                {
                    void * t398 = (void *)((uint8_t *)&F.l42);
                    uint32_t t399 = gm_l41;
                    void * t400 = gm_l37;
                    gm_ttggq7ng4kp3p t401;
                    GM_ST(uint32_t, (uint8_t *)&t401 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t401 + 0), t399);
                    GM_ST(void *, ((uint8_t *)&t401 + 8), t400);
                    gm_trcmmd12cefb1 t402;
                    GM_ST(uint8_t, (uint8_t *)&t402 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t402 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t402 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t402 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t402 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t402 + 8), t401);
                    gm_tftb1odc739t5 t403 = gm_f_push_d6c76ud_2(t398, &t402);
                    gm_l90 = t403;
                }
                uint8_t t404 = (uint8_t)!((((uint8_t *)&gm_l90))[0] != 0);
                if (!t404) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l90) + 1, gm_srclfnv05vuf0b8, 67, 9);
                {
                    gm_t88rcucg1b7uk t405 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                    gm_t88rcucg1b7uk t406 = gm_l39;
                    uint32_t t407 = gm_l41;
                    gm_tl874t2atnlh3 t408 = gm_l4;
                    gm_tmun1frmr8p8u t409;
                    memset(&t409, 0, sizeof t409);
                    GM_ST(uint8_t, ((uint8_t *)&t409 + 0), ((uint8_t)14ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t409 + 8), t407);
                    void * t410 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t406, &t409, t408);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tbl8il92l97ut t411;
                    GM_ST(uint32_t, (uint8_t *)&t411 + 12, 0);
                    GM_ST(void *, ((uint8_t *)&t411 + 0), t410);
                    GM_ST(uint32_t, ((uint8_t *)&t411 + 8), ((uint32_t)0ULL));
                    gm_tl874t2atnlh3 t412 = gm_l4;
                    gm_tmun1frmr8p8u t413;
                    memset(&t413, 0, sizeof t413);
                    GM_ST(uint8_t, ((uint8_t *)&t413 + 0), ((uint8_t)18ULL));
                    GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t413 + 8), t411);
                    void * t414 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t405, &t413, t412);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l43 = t414;
                }
                {
                    gm_t88rcucg1b7uk t415 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                    gm_t88rcucg1b7uk t416 = gm_l39;
                    uint32_t t417 = gm_l41;
                    gm_tl874t2atnlh3 t418 = gm_l4;
                    gm_tmun1frmr8p8u t419;
                    memset(&t419, 0, sizeof t419);
                    GM_ST(uint8_t, ((uint8_t *)&t419 + 0), ((uint8_t)14ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t419 + 8), t417);
                    void * t420 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t416, &t419, t418);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tbl8il92l97ut t421;
                    GM_ST(uint32_t, (uint8_t *)&t421 + 12, 0);
                    GM_ST(void *, ((uint8_t *)&t421 + 0), t420);
                    GM_ST(uint32_t, ((uint8_t *)&t421 + 8), ((uint32_t)1ULL));
                    gm_tl874t2atnlh3 t422 = gm_l4;
                    gm_tmun1frmr8p8u t423;
                    memset(&t423, 0, sizeof t423);
                    GM_ST(uint8_t, ((uint8_t *)&t423 + 0), ((uint8_t)18ULL));
                    GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t423 + 8), t421);
                    void * t424 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t415, &t423, t422);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l44 = t424;
                }
                void * t425 = gm_l0;
                void * t426 = gm_l6;
                gm_b16_8 t427 = GM_LD(gm_b16_8, ((uint8_t *)&F.l42));
                gm_b16_8 t428 = GM_LD(gm_b16_8, ((uint8_t *)&t427));
                void * t429 = gm_l43;
                void * t430 = gm_l44;
                gm_t88rcucg1b7uk t431 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l40) + 4));
                uint8_t t432 = GM_LD(uint8_t, ((uint8_t *)&gm_l40));
                uint8_t t433 = gm_l3;
                gm_tl874t2atnlh3 t434 = gm_l4;
                void * t435 = gm_f_range_test_tqcppmu((void *)NULL, cx, NULL, t425, t426, t428, t429, t430, t431, t432, t433, t434);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t435;
                goto gm_fret;
            }
gm_lb48:;
        }
gm_lb47:;
    }
    {
        void * t436 = gm_l6;
        gm_t88rcucg1b7uk t437 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t436));
        gm_l45 = t437;
        void * t438 = gm_l5;
        gm_t88rcucg1b7uk t439 = gm_l39;
        gm_f_kind_jcnt4hm((void *)&gm_l91, t438, GM_CONV(gm_csguankko4lmhd, t439));
        {
            {
                uint8_t t440 = GM_LD(uint8_t, (((uint8_t *)&gm_l91) + 0));
                uint8_t t441 = (uint8_t)(t440 == ((uint8_t)11ULL));
                if (!t441) {
                    goto gm_lb50;
                }
                gm_t88rcucg1b7uk t442 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l91) + 8) + 8));
                gm_l46 = t442;
                gm_t88rcucg1b7uk t443 = gm_l46;
                gm_l45 = t443;
                goto gm_lb49;
            }
gm_lb50:;
            {
                uint8_t t444 = GM_LD(uint8_t, (((uint8_t *)&gm_l91) + 0));
                uint8_t t445 = (uint8_t)(t444 == ((uint8_t)20ULL));
                if (!t445) {
                    goto gm_lb51;
                }
                gm_t88rcucg1b7uk t446 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l91) + 8) + 4));
                gm_l47 = t446;
                gm_t88rcucg1b7uk t447 = gm_l47;
                gm_l45 = t447;
                goto gm_lb49;
            }
gm_lb51:;
            {
                uint8_t t448 = GM_LD(uint8_t, (((uint8_t *)&gm_l91) + 0));
                uint8_t t449 = (uint8_t)(t448 == ((uint8_t)10ULL));
                if (!t449) {
                    goto gm_lb52;
                }
                gm_t88rcucg1b7uk t450 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l91) + 8) + 4));
                gm_l48 = t450;
                gm_t88rcucg1b7uk t451 = gm_l48;
                gm_l45 = t451;
                goto gm_lb49;
            }
gm_lb52:;
            {
                uint8_t t452 = GM_LD(uint8_t, (((uint8_t *)&gm_l91) + 0));
                uint8_t t453 = (uint8_t)(t452 == ((uint8_t)12ULL));
                if (!t453) {
                    goto gm_lb53;
                }
                gm_b16_8 t454 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l91) + 8));
                gm_l49 = t454;
                uint64_t t455 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                uint8_t t456 = (t455 > ((uint64_t)0ULL));
                if (t456) {
                    void * t457 = GM_LD(void *, ((uint8_t *)&gm_l49));
                    uint64_t t458 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                    gm_t88rcucg1b7uk t459 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t457) + (uintptr_t)((uint64_t)0ULL) * 4));
                    gm_l45 = t459;
                }
                goto gm_lb49;
            }
gm_lb53:;
            {
                uint8_t t460 = GM_LD(uint8_t, (((uint8_t *)&gm_l91) + 0));
                uint8_t t461 = (uint8_t)(t460 == ((uint8_t)26ULL));
                if (!t461) {
                    goto gm_lb54;
                }
                void * t462 = gm_l0;
                void * t463 = GM_LD(void *, ((uint8_t *)t462));
                gm_tl874t2atnlh3 t464 = gm_l4;
                void * t465 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t463, t464);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t465;
                goto gm_fret;
            }
gm_lb54:;
            {
                void * t466 = gm_l0;
                void * t467 = gm_l2;
                gm_tl874t2atnlh3 t468 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t467) + 72));
                void * t469 = gm_l0;
                gm_t88rcucg1b7uk t470 = gm_l39;
                gm_b16_8 t471 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t469, t470);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t472;
                GM_ST(gm_b16_8, ((uint8_t *)&t472 + 0), t471);
                gm_f_format_vc9g56o((void *)&gm_l92, (void *)NULL, cx, NULL, t472);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t473 = (uint8_t)!((((uint8_t *)&gm_l92))[0] != 0);
                if (!t473) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l92) + 8, gm_srclfnv05vuf0b8, 80, 38);
                gm_b16_8 t474 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l92) + 8));
                gm_b16_8 t475 = GM_LD(gm_b16_8, ((uint8_t *)&t474));
                gm_b0_1 t476 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t466, t468, t475);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t477 = gm_l0;
                void * t478 = GM_LD(void *, ((uint8_t *)t477));
                gm_tl874t2atnlh3 t479 = gm_l4;
                void * t480 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t478, t479);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t480;
                goto gm_fret;
            }
gm_lb55:;
            gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 73, 5);
        }
gm_lb49:;
    }
    {
        {
            {
                void * t481 = gm_l5;
                gm_t88rcucg1b7uk t482 = gm_l39;
                gm_f_kind_jcnt4hm((void *)&gm_l93, t481, GM_CONV(gm_csguankko4lmhd, t482));
                uint8_t t483 = GM_LD(uint8_t, (((uint8_t *)&gm_l93) + 0));
                uint8_t t484 = (uint8_t)(t483 == ((uint8_t)12ULL));
                if (!t484) {
                    goto gm_lb57;
                }
                gm_b16_8 t485 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l93) + 8));
                gm_l50 = t485;
                uint64_t t486 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                uint8_t t487 = (t486 > ((uint64_t)0ULL));
                if (!t487) {
                    goto gm_lb57;
                }
                uint8_t t488 = gm_l17;
                uint8_t t489 = (uint8_t)!t488;
                if (!t489) {
                    goto gm_lb57;
                }
                void * t490 = gm_l0;
                gm_b16_8 t491 = gm_l50;
                gm_tkn42u7na3t81 t492 = gm_f_tuple_elem_join_om8llaj((void *)NULL, cx, NULL, t490, t491);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l51 = t492;
                gm_l53 = ((uint64_t)1ULL);
                uint64_t t493 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                gm_l52 = t493;
                {
                    for (;;) {
                        uint64_t t494 = gm_l53;
                        uint64_t t495 = gm_l52;
                        uint8_t t496 = (t494 < t495);
                        if (!t496) {
                            goto gm_lb58;
                        }
                        {
                            {
                                {
                                    uint64_t t497 = gm_l53;
                                    gm_l54 = t497;
                                    {
                                        {
                                            {
                                                {
                                                    uint8_t t498 = (uint8_t)((((uint8_t *)&gm_l51))[4] != 0);
                                                    if (t498) {
                                                        goto gm_lb66;
                                                    }
                                                    gm_l94 = ((uint8_t)1);
                                                    goto gm_lb65;
                                                }
gm_lb66:;
                                                {
                                                    gm_l94 = ((uint8_t)0);
                                                    goto gm_lb65;
                                                }
gm_lb67:;
                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 90, 16);
                                            }
gm_lb65:;
                                            uint8_t t499 = gm_l94;
                                            if (!t499) {
                                                goto gm_lb64;
                                            }
                                            void * t500 = gm_l0;
                                            void * t501 = (void *)(((uint8_t *)t500) + 96);
                                            void * t502 = gm_l5;
                                            gm_t88rcucg1b7uk t503 = gm_l45;
                                            void * t504 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                            uint64_t t505 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                            uint64_t t506 = gm_l54;
                                            gm_t88rcucg1b7uk t507 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t504) + (uintptr_t)t506 * 4));
                                            gm_t9qkh0rsooc8d t508 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t501, t502, t503, t507);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l96 = t508;
                                            {
                                                {
                                                    uint8_t t509 = (uint8_t)!((((uint8_t *)&gm_l96))[0] != 0);
                                                    if (t509) {
                                                        goto gm_lb69;
                                                    }
                                                    gm_l95 = ((uint8_t)1);
                                                    goto gm_lb68;
                                                }
gm_lb69:;
                                                {
                                                    gm_l95 = ((uint8_t)0);
                                                    goto gm_lb68;
                                                }
gm_lb70:;
                                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 90, 35);
                                            }
gm_lb68:;
                                            uint8_t t510 = gm_l95;
                                            if (!t510) {
                                                goto gm_lb64;
                                            }
                                            void * t511 = gm_l0;
                                            void * t512 = (void *)(((uint8_t *)t511) + 96);
                                            void * t513 = gm_l0;
                                            void * t514 = GM_LD(void *, ((uint8_t *)t513));
                                            gm_t88rcucg1b7uk t515 = gm_l45;
                                            gm_t88rcucg1b7uk t516 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t512, t514, t515);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l55 = t516;
                                            void * t517 = gm_l0;
                                            void * t518 = (void *)(((uint8_t *)t517) + 96);
                                            void * t519 = gm_l0;
                                            void * t520 = GM_LD(void *, ((uint8_t *)t519));
                                            void * t521 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                            uint64_t t522 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                            uint64_t t523 = gm_l54;
                                            gm_t88rcucg1b7uk t524 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t521) + (uintptr_t)t523 * 4));
                                            gm_t88rcucg1b7uk t525 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t518, t520, t524);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_l56 = t525;
                                            {
                                                void * t526 = gm_l0;
                                                void * t527 = gm_l2;
                                                gm_tl874t2atnlh3 t528 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t527) + 72));
                                                void * t529 = gm_l0;
                                                gm_t88rcucg1b7uk t530 = gm_l55;
                                                gm_b16_8 t531 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t529, t530);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t532 = gm_l0;
                                                gm_t88rcucg1b7uk t533 = gm_l56;
                                                gm_b16_8 t534 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t532, t533);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t6j6smj7qoctu t535;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t535 + 0), t531);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t535 + 16), t534);
                                                gm_f_format_ftgbk9j((void *)&gm_l97, (void *)NULL, cx, NULL, &t535);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint8_t t536 = (uint8_t)!((((uint8_t *)&gm_l97))[0] != 0);
                                                if (!t536) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l97) + 8, gm_srclfnv05vuf0b8, 93, 42);
                                                gm_b16_8 t537 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l97) + 8));
                                                gm_b16_8 t538 = GM_LD(gm_b16_8, ((uint8_t *)&t537));
                                                gm_b0_1 t539 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t526, t528, t538);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            void * t540 = gm_l0;
                                            void * t541 = GM_LD(void *, ((uint8_t *)t540));
                                            gm_tl874t2atnlh3 t542 = gm_l4;
                                            void * t543 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t541, t542);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.ret = t543;
                                            goto gm_fret;
                                        }
gm_lb64:;
                                    }
gm_lb63:;
                                    goto gm_lb61;
                                }
gm_lb62:;
                                gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 89, 9);
                            }
gm_lb61:;
                        }
gm_lb60:;
                        uint64_t t544 = gm_l53;
                        uint64_t r545; bool o546 = __builtin_add_overflow(t544, ((uint64_t)1ULL), &r545);
                        uint64_t t547 = r545;
                        gm_l53 = t547;
                    }
                }
gm_lb58:;
                {
                    {
                        uint8_t t548 = (uint8_t)((((uint8_t *)&gm_l51))[4] != 0);
                        if (!t548) {
                            goto gm_lb72;
                        }
                        gm_t88rcucg1b7uk t549 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l51));
                        gm_l57 = t549;
                        gm_t88rcucg1b7uk t550 = gm_l57;
                        gm_l45 = t550;
                        void * t551 = gm_l0;
                        gm_t88rcucg1b7uk t552 = gm_l39;
                        gm_tl874t2atnlh3 t553 = gm_l4;
                        uint32_t t554 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t551, t552, t553);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l58 = t554;
                        {
                            gm_trqfvmjtt4sij t555;
                            gm_f_list_vp1djv1_2((void *)&t555, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l59 = t555;
                        }
                        {
                            gm_trqfvmjtt4sij t556;
                            gm_f_list_nof7vfj((void *)&t556, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l60 = t556;
                        }
                        gm_l62 = ((uint64_t)0ULL);
                        uint64_t t557 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                        gm_l61 = t557;
                        {
                            for (;;) {
                                uint64_t t558 = gm_l62;
                                uint64_t t559 = gm_l61;
                                uint8_t t560 = (t558 < t559);
                                if (!t560) {
                                    goto gm_lb73;
                                }
                                {
                                    {
                                        {
                                            uint64_t t561 = gm_l62;
                                            gm_l63 = t561;
                                            {
                                                void * t562 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                                uint64_t t563 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                                uint64_t t564 = gm_l63;
                                                gm_t88rcucg1b7uk t565 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t562) + (uintptr_t)t564 * 4));
                                                gm_t88rcucg1b7uk t566 = gm_l39;
                                                uint32_t t567 = gm_l58;
                                                gm_tl874t2atnlh3 t568 = gm_l4;
                                                gm_tmun1frmr8p8u t569;
                                                memset(&t569, 0, sizeof t569);
                                                GM_ST(uint8_t, ((uint8_t *)&t569 + 0), ((uint8_t)14ULL));
                                                GM_ST(uint32_t, ((uint8_t *)&t569 + 8), t567);
                                                void * t570 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t566, &t569, t568);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint64_t t571 = gm_l63;
                                                if (!((uint64_t)(t571) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srclfnv05vuf0b8, 103, 76);
                                                uint32_t t572 = (uint32_t)t571;
                                                gm_tbl8il92l97ut t573;
                                                GM_ST(uint32_t, (uint8_t *)&t573 + 12, 0);
                                                GM_ST(void *, ((uint8_t *)&t573 + 0), t570);
                                                GM_ST(uint32_t, ((uint8_t *)&t573 + 8), t572);
                                                gm_tl874t2atnlh3 t574 = gm_l4;
                                                gm_tmun1frmr8p8u t575;
                                                memset(&t575, 0, sizeof t575);
                                                GM_ST(uint8_t, ((uint8_t *)&t575 + 0), ((uint8_t)18ULL));
                                                GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t575 + 8), t573);
                                                void * t576 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t565, &t575, t574);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l64 = t576;
                                            }
                                            {
                                                void * t577 = (void *)((uint8_t *)&F.l59);
                                                void * t578 = gm_l0;
                                                void * t579 = gm_l64;
                                                gm_t88rcucg1b7uk t580 = gm_l57;
                                                void * t581 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t578, t579, t580);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tftb1odc739t5 t582 = gm_f_push_d943vgp_2(t577, &(*(gm_th7vjdre624ls *)((uint8_t *)t581)));
                                                gm_l98 = t582;
                                            }
                                            uint8_t t583 = (uint8_t)!((((uint8_t *)&gm_l98))[0] != 0);
                                            if (!t583) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l98) + 1, gm_srclfnv05vuf0b8, 104, 17);
                                            void * t584 = (void *)((uint8_t *)&F.l60);
                                            gm_t88rcucg1b7uk t585 = gm_l57;
                                            gm_tftb1odc739t5 t586 = gm_f_push_k3l9nic(t584, GM_CONV(gm_csguankko4lmhd, t585));
                                            gm_l99 = t586;
                                            uint8_t t587 = (uint8_t)!((((uint8_t *)&gm_l99))[0] != 0);
                                            if (!t587) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l99) + 1, gm_srclfnv05vuf0b8, 105, 17);
                                            goto gm_lb76;
                                        }
gm_lb77:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 102, 13);
                                    }
gm_lb76:;
                                }
gm_lb75:;
                                uint64_t t588 = gm_l62;
                                uint64_t r589; bool o590 = __builtin_add_overflow(t588, ((uint64_t)1ULL), &r589);
                                uint64_t t591 = r589;
                                gm_l62 = t591;
                            }
                        }
gm_lb73:;
                        void * t592 = gm_l5;
                        gm_b16_8 t593 = GM_LD(gm_b16_8, ((uint8_t *)&F.l60));
                        gm_b16_8 t594 = GM_LD(gm_b16_8, ((uint8_t *)&t593));
                        gm_t88rcucg1b7uk t595 = gm_f_tuple_l3i6trt((void *)NULL, cx, NULL, t592, t594);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l65 = t595;
                        {
                            gm_trqfvmjtt4sij t596;
                            gm_f_list_ir0h3tc_2((void *)&t596, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l66 = t596;
                        }
                        {
                            void * t597 = (void *)((uint8_t *)&F.l66);
                            uint32_t t598 = gm_l58;
                            void * t599 = gm_l37;
                            gm_ttggq7ng4kp3p t600;
                            GM_ST(uint32_t, (uint8_t *)&t600 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t600 + 0), t598);
                            GM_ST(void *, ((uint8_t *)&t600 + 8), t599);
                            gm_trcmmd12cefb1 t601;
                            GM_ST(uint8_t, (uint8_t *)&t601 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t601 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t601 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t601 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t601 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t601 + 8), t600);
                            gm_tftb1odc739t5 t602 = gm_f_push_d6c76ud_2(t597, &t601);
                            gm_l100 = t602;
                        }
                        uint8_t t603 = (uint8_t)!((((uint8_t *)&gm_l100))[0] != 0);
                        if (!t603) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l100) + 1, gm_srclfnv05vuf0b8, 109, 13);
                        {
                            gm_t88rcucg1b7uk t604 = gm_l65;
                            gm_b16_8 t605 = GM_LD(gm_b16_8, ((uint8_t *)&F.l59));
                            gm_tl874t2atnlh3 t606 = gm_l4;
                            gm_tmun1frmr8p8u t607;
                            memset(&t607, 0, sizeof t607);
                            GM_ST(uint8_t, ((uint8_t *)&t607 + 0), ((uint8_t)34ULL));
                            GM_ST(gm_b16_8, ((uint8_t *)&t607 + 8), t605);
                            void * t608 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t604, &t607, t606);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l67 = t608;
                        }
                        gm_t88rcucg1b7uk t609 = gm_l65;
                        gm_b16_8 t610 = GM_LD(gm_b16_8, ((uint8_t *)&F.l66));
                        void * t611 = gm_l67;
                        gm_tl874t2atnlh3 t612 = gm_l4;
                        void * t613 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t609, t610, t611, t612);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l37 = t613;
                        goto gm_lb71;
                    }
gm_lb72:;
                }
gm_lb71:;
                goto gm_lb56;
            }
gm_lb57:;
        }
gm_lb56:;
    }
    {
        void * t614 = gm_l0;
        void * t615 = (void *)(((uint8_t *)t614) + 96);
        void * t616 = gm_l0;
        void * t617 = GM_LD(void *, ((uint8_t *)t616));
        void * t618 = gm_l6;
        gm_t88rcucg1b7uk t619 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t618));
        gm_t88rcucg1b7uk t620 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t615, t617, t619);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l68 = t620;
        void * t621 = gm_l0;
        void * t622 = (void *)(((uint8_t *)t621) + 96);
        void * t623 = gm_l0;
        void * t624 = GM_LD(void *, ((uint8_t *)t623));
        gm_t88rcucg1b7uk t625 = gm_l45;
        gm_t88rcucg1b7uk t626 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t622, t624, t625);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l69 = t626;
        {
            {
                gm_t88rcucg1b7uk t627 = gm_l68;
                gm_t88rcucg1b7uk t628 = gm_l69;
                uint8_t t629 = (!gm_eq9m6mvtmgde(((uint8_t *)&t627), ((uint8_t *)&t628)));
                if (!t629) {
                    goto gm_lb79;
                }
                void * t630 = gm_l5;
                gm_t88rcucg1b7uk t631 = gm_l68;
                uint8_t t632 = gm_f_has_infer_3o82a0b(t630, GM_CONV(gm_csguankko4lmhd, t631));
                uint8_t t633 = (uint8_t)!t632;
                if (!t633) {
                    goto gm_lb79;
                }
                void * t634 = gm_l5;
                gm_t88rcucg1b7uk t635 = gm_l69;
                uint8_t t636 = gm_f_has_infer_3o82a0b(t634, GM_CONV(gm_csguankko4lmhd, t635));
                uint8_t t637 = (uint8_t)!t636;
                if (!t637) {
                    goto gm_lb79;
                }
                void * t638 = gm_l0;
                gm_t88rcucg1b7uk t639 = gm_l68;
                gm_t88rcucg1b7uk t640 = gm_l69;
                gm_f_coercion_steps_ibqvhta((void *)&gm_l102, (void *)NULL, cx, NULL, t638, t639, t640);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    {
                        uint8_t t641 = (uint8_t)((((uint8_t *)&gm_l102))[16] != 0);
                        if (t641) {
                            goto gm_lb81;
                        }
                        gm_l101 = ((uint8_t)0);
                        goto gm_lb80;
                    }
gm_lb81:;
                    {
                        gm_l101 = ((uint8_t)1);
                        goto gm_lb80;
                    }
gm_lb82:;
                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 118, 77);
                }
gm_lb80:;
                uint8_t t642 = gm_l101;
                if (!t642) {
                    goto gm_lb79;
                }
                void * t643 = gm_l0;
                void * t644 = gm_l6;
                gm_t88rcucg1b7uk t645 = gm_l69;
                void * t646 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t643, t644, t645);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t646;
                goto gm_lb78;
            }
gm_lb79:;
        }
gm_lb78:;
        void * t647 = gm_l0;
        void * t648 = gm_l6;
        gm_t88rcucg1b7uk t649 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t648));
        gm_t88rcucg1b7uk t650 = gm_l45;
        gm_tl874t2atnlh3 t651 = gm_l4;
        gm_b16_8 t652;
        GM_ST(void *, (uint8_t *)&t652, (void *)(gm_sa4nk3mrdf2d0));
        GM_ST(uintptr_t, (uint8_t *)&t652 + 8, (uintptr_t)(35));
        gm_t88rcucg1b7uk t653 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t647, t649, t650, t651, t652);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t654 = gm_l0;
        void * t655 = (void *)(((uint8_t *)t654) + 96);
        void * t656 = gm_l0;
        void * t657 = GM_LD(void *, ((uint8_t *)t656));
        gm_t88rcucg1b7uk t658 = gm_l45;
        gm_t88rcucg1b7uk t659 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t655, t657, t658);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l70 = t659;
    }
    {
        {
            {
                void * t660 = gm_l5;
                gm_t88rcucg1b7uk t661 = gm_l70;
                uint8_t t662 = gm_f_has_infer_3o82a0b(t660, GM_CONV(gm_csguankko4lmhd, t661));
                uint8_t t663 = (uint8_t)!t662;
                if (!t663) {
                    goto gm_lb84;
                }
                void * t664 = gm_l5;
                gm_t88rcucg1b7uk t665 = gm_l70;
                uint8_t t666 = gm_f_is_error_8k27gd1(t664, GM_CONV(gm_csguankko4lmhd, t665));
                uint8_t t667 = (uint8_t)!t666;
                if (!t667) {
                    goto gm_lb84;
                }
                void * t668 = gm_l0;
                gm_t88rcucg1b7uk t669 = gm_l70;
                uint8_t t670 = gm_f_eq_allowed_d841u9b((void *)NULL, cx, NULL, t668, t669);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t671 = (uint8_t)!t670;
                if (!t671) {
                    goto gm_lb84;
                }
                void * t672 = gm_l0;
                gm_tl874t2atnlh3 t673 = gm_l4;
                void * t674 = gm_l0;
                gm_t88rcucg1b7uk t675 = gm_l70;
                gm_b16_8 t676 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t674, t675);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t677;
                GM_ST(gm_b16_8, ((uint8_t *)&t677 + 0), t676);
                gm_f_format_2bpp75h((void *)&gm_l103, (void *)NULL, cx, NULL, t677);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t678 = (uint8_t)!((((uint8_t *)&gm_l103))[0] != 0);
                if (!t678) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l103) + 8, gm_srclfnv05vuf0b8, 125, 24);
                gm_b16_8 t679 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l103) + 8));
                gm_b16_8 t680 = GM_LD(gm_b16_8, ((uint8_t *)&t679));
                gm_b0_1 t681 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t672, t673, t680);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb83;
            }
gm_lb84:;
        }
gm_lb83:;
        void * t682 = gm_l5;
        gm_t88rcucg1b7uk t683 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t682);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t684 = gm_l6;
        void * t685 = gm_l37;
        uint8_t t686 = gm_l3;
        gm_tlcl4u558l6p5 t687;
        GM_ST(uint8_t, (uint8_t *)&t687 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t687 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t687 + 20, 0);
        GM_ST(void *, ((uint8_t *)&t687 + 0), t684);
        GM_ST(void *, ((uint8_t *)&t687 + 8), t685);
        GM_ST(uint8_t, ((uint8_t *)&t687 + 16), t686);
        gm_tl874t2atnlh3 t688 = gm_l4;
        gm_tmun1frmr8p8u t689;
        memset(&t689, 0, sizeof t689);
        GM_ST(uint8_t, ((uint8_t *)&t689 + 0), ((uint8_t)44ULL));
        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t689 + 8), t687);
        void * t690 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t683, &t689, t688);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t690;
        goto gm_fret;
    }
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_increment_12n73t5(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_increment_12n73t5 F;
    uint32_t gm_l0; /* i */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* cur */
    void * gm_l4; /* next */
    GM_STACK_CHECK(&F, 503u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_t88rcucg1b7uk t2 = gm_l1;
        uint32_t t3 = gm_l0;
        gm_tl874t2atnlh3 t4 = gm_l2;
        gm_tmun1frmr8p8u t5;
        memset(&t5, 0, sizeof t5);
        GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)14ULL));
        GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t3);
        void * t6 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t5, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t6;
    }
    {
        gm_t88rcucg1b7uk t7 = gm_l1;
        gm_t9qkh0rsooc8d t8;
        GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)1ULL));
        gm_t88rcucg1b7uk t9 = gm_l1;
        uint32_t t10 = gm_l0;
        gm_tl874t2atnlh3 t11 = gm_l2;
        gm_ts6oqppjh0ba3 t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t12 + 1), t8);
        gm_tmun1frmr8p8u t13;
        memset(&t13, 0, sizeof t13);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)14ULL));
        GM_ST(uint32_t, ((uint8_t *)&t13 + 8), t10);
        void * t14 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t9, &t13, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t15 = gm_l1;
        gm_tbci5ospk5nnn t16;
        gm_f_one_08qg1op((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t17 = gm_l2;
        gm_tmun1frmr8p8u t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t18 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t18 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t18 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t18 + 8), t16);
        void * t19 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t15, &t18, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl9d7m1k5lbd t20;
        GM_ST(uint16_t, (uint8_t *)&t20 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t20 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t20 + 0), t12);
        GM_ST(void *, ((uint8_t *)&t20 + 8), t14);
        GM_ST(void *, ((uint8_t *)&t20 + 16), t19);
        gm_tl874t2atnlh3 t21 = gm_l2;
        gm_tmun1frmr8p8u t22;
        memset(&t22, 0, sizeof t22);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)29ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t22 + 8), t20);
        void * t23 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t7, &t22, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t23;
    }
    {
        void * t24 = gm_l3;
        void * t25 = gm_l4;
        gm_t3mf58gv9kf3n t26;
        GM_ST(void *, ((uint8_t *)&t26 + 0), t24);
        GM_ST(void *, ((uint8_t *)&t26 + 8), t25);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 0), ((uint8_t)2ULL));
        GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trcmmd12cefb1 *)gm_out) + 8), t26);
        goto gm_fdone;
    }
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_join_members_97aedtg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_join_members_97aedtg F;
    void * gm_l0; /* cx */
    void * gm_l1; /* elem */
    gm_b16_8 gm_l2; /* members */
    void * gm_l3; /* tys */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    void * gm_l7; /* m */
    gm_t88rcucg1b7uk gm_l8; /* t */
    gm_t88rcucg1b7uk gm_l9; /* joined */
    gm_t88rcucg1b7uk gm_l10; /* jr */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    gm_t88rcucg1b7uk gm_l13; /* t */
    gm_t88rcucg1b7uk gm_l14; /* r */
    GM_STACK_CHECK(&F, 753u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tftb1odc739t5 gm_l15;
    uint8_t gm_l16;
    gm_tftb1odc739t5 gm_l17;
    uint8_t gm_l18;
    gm_th2lqbo77pvsc gm_l19;
    {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, ((uint8_t *)t19));
        void * t21 = (void *)(((uint8_t *)t20) + 8);
        gm_l3 = t21;
        gm_trqfvmjtt4sij t22;
        gm_f_list_nof7vfj((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t22;
        void * t23 = (void *)((uint8_t *)&F.l4);
        void * t24 = gm_l1;
        gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t24));
        gm_tftb1odc739t5 t26 = gm_f_push_k3l9nic(t23, GM_CONV(gm_csguankko4lmhd, t25));
        gm_l15 = t26;
        uint8_t t27 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
        if (!t27) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l15) + 1, gm_srclfnv05vuf0b8, 137, 5);
        gm_b16_8 t28 = gm_l2;
        gm_l5 = t28;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t29 = gm_l6;
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t31 = (t29 < t30);
                if (!t31) {
                    goto gm_lb2;
                }
                {
                    void * t32 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t34 = gm_l6;
                    {
                        {
                            void * t35 = GM_LD(void *, (((uint8_t *)t32) + (uintptr_t)t34 * 8));
                            gm_l7 = t35;
                            void * t36 = gm_l0;
                            void * t37 = (void *)(((uint8_t *)t36) + 96);
                            void * t38 = gm_l0;
                            void * t39 = GM_LD(void *, ((uint8_t *)t38));
                            void * t40 = gm_l7;
                            gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t40));
                            gm_t88rcucg1b7uk t42 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t37, t39, t41);
                            if (gm_unw.kind) {
                                goto gm_ld18_1;
                            }
                            gm_l8 = t42;
                            void * t43 = gm_l3;
                            gm_t88rcucg1b7uk t44 = gm_l8;
                            uint8_t t45 = gm_f_has_infer_3o82a0b(t43, GM_CONV(gm_csguankko4lmhd, t44));
                            if (t45) {
                                gm_l16 = ((uint8_t)1);
                            } else {
                                void * t46 = gm_l3;
                                gm_t88rcucg1b7uk t47 = gm_l8;
                                uint8_t t48 = gm_f_is_error_8k27gd1(t46, GM_CONV(gm_csguankko4lmhd, t47));
                                gm_l16 = t48;
                            }
                            uint8_t t49 = gm_l16;
                            if (t49) {
                                void * t50 = gm_l1;
                                gm_t88rcucg1b7uk t51 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t50));
                                F.ret = t51;
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                goto gm_ld18_1;
                            }
                            void * t52 = (void *)((uint8_t *)&F.l4);
                            gm_t88rcucg1b7uk t53 = gm_l8;
                            gm_tftb1odc739t5 t54 = gm_f_push_k3l9nic(t52, GM_CONV(gm_csguankko4lmhd, t53));
                            gm_l17 = t54;
                            uint8_t t55 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                            if (!t55) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l17) + 1, gm_srclfnv05vuf0b8, 141, 9);
                            goto gm_lb5;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 138, 5);
                    }
gm_lb5:;
                }
gm_lb4:;
                uint64_t t56 = gm_l6;
                uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)1ULL), &r57);
                uint64_t t59 = r57;
                gm_l6 = t59;
            }
        }
gm_lb2:;
        void * t60 = gm_l3;
        void * t61 = gm_l0;
        void * t62 = (void *)(((uint8_t *)t61) + 96);
        void * t63 = gm_l0;
        void * t64 = GM_LD(void *, ((uint8_t *)t63));
        void * t65 = gm_l1;
        gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t65));
        gm_t88rcucg1b7uk t67 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t62, t64, t66);
        if (gm_unw.kind) {
            goto gm_ld18_1;
        }
        uint8_t t68 = gm_f_has_infer_3o82a0b(t60, GM_CONV(gm_csguankko4lmhd, t67));
        if (t68) {
            void * t69 = gm_l1;
            gm_t88rcucg1b7uk t70 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t69));
            F.ret = t70;
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
            goto gm_ld18_1;
        }
        void * t71 = gm_l0;
        gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
        gm_t88rcucg1b7uk t74 = gm_f_join_type_cck70vp((void *)NULL, cx, NULL, t71, t73);
        if (gm_unw.kind) {
            goto gm_ld18_1;
        }
        gm_l9 = t74;
        void * t75 = gm_l0;
        void * t76 = (void *)(((uint8_t *)t75) + 96);
        void * t77 = gm_l0;
        void * t78 = GM_LD(void *, ((uint8_t *)t77));
        gm_t88rcucg1b7uk t79 = gm_l9;
        gm_t88rcucg1b7uk t80 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t76, t78, t79);
        if (gm_unw.kind) {
            goto gm_ld18_1;
        }
        gm_l10 = t80;
        gm_b16_8 t81 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_l11 = t81;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t82 = gm_l12;
                uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t84 = (t82 < t83);
                if (!t84) {
                    goto gm_lb7;
                }
                {
                    void * t85 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t87 = gm_l12;
                    {
                        {
                            gm_t88rcucg1b7uk t88 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t85) + (uintptr_t)t87 * 4));
                            gm_l13 = t88;
                            void * t89 = gm_l0;
                            void * t90 = (void *)(((uint8_t *)t89) + 96);
                            void * t91 = gm_l0;
                            void * t92 = GM_LD(void *, ((uint8_t *)t91));
                            gm_t88rcucg1b7uk t93 = gm_l13;
                            gm_t88rcucg1b7uk t94 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t90, t92, t93);
                            if (gm_unw.kind) {
                                goto gm_ld18_1;
                            }
                            gm_l14 = t94;
                            {
                                {
                                    gm_t88rcucg1b7uk t95 = gm_l14;
                                    gm_t88rcucg1b7uk t96 = gm_l10;
                                    uint8_t t97 = (!gm_eq9m6mvtmgde(((uint8_t *)&t95), ((uint8_t *)&t96)));
                                    if (!t97) {
                                        goto gm_lb13;
                                    }
                                    void * t98 = gm_l0;
                                    gm_t88rcucg1b7uk t99 = gm_l14;
                                    gm_t88rcucg1b7uk t100 = gm_l10;
                                    gm_f_coercion_steps_ibqvhta((void *)&gm_l19, (void *)NULL, cx, NULL, t98, t99, t100);
                                    if (gm_unw.kind) {
                                        goto gm_ld18_1;
                                    }
                                    {
                                        {
                                            uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                                            if (t101) {
                                                goto gm_lb15;
                                            }
                                            gm_l18 = ((uint8_t)1);
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        {
                                            gm_l18 = ((uint8_t)0);
                                            goto gm_lb14;
                                        }
gm_lb16:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 149, 28);
                                    }
gm_lb14:;
                                    uint8_t t102 = gm_l18;
                                    if (!t102) {
                                        goto gm_lb13;
                                    }
                                    void * t103 = gm_l1;
                                    gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t103));
                                    F.ret = t104;
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                    goto gm_ld18_1;
                                }
gm_lb13:;
                            }
gm_lb12:;
                            goto gm_lb10;
                        }
gm_lb11:;
                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 147, 5);
                    }
gm_lb10:;
                }
gm_lb9:;
                uint64_t t105 = gm_l12;
                uint64_t r106; bool o107 = __builtin_add_overflow(t105, ((uint64_t)1ULL), &r106);
                uint64_t t108 = r106;
                gm_l12 = t108;
            }
        }
gm_lb7:;
        gm_t88rcucg1b7uk t109 = gm_l9;
        F.ret = t109;
        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
        goto gm_ld18_1;
    }
    {
        void * t110 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_q21h982(t110);
    }
    goto gm_ls111;
gm_ld18_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t112 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_q21h982(t112);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls111:;
gm_lb1:;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void * gm_f_local_44kdsq2(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) void * gm_f_local_i91hglv(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_loop_with_pattern_d8vl0mj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_b16_8 a4, void * a5) {
    struct gm_fr_loop_with_pattern_d8vl0mj F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    void * gm_l3; /* item */
    gm_b16_8 gm_l4; /* cond */
    void * gm_l5; /* step */
    gm_tl874t2atnlh3 gm_l6; /* span */
    gm_t08olq97rscn3 gm_l7; /* l */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_tl874t2atnlh3 gm_l13; /* sp */
    void * gm_l15; /* pat */
    gm_th2lqbo77pvsc gm_l16; /* label_name */
    gm_t08olq97rscn3 gm_l17; /* l */
    uint32_t gm_l18; /* id */
    void * gm_l19; /* body */
    void * gm_l21; /* m */
    void * gm_l23; /* lb */
    GM_STACK_CHECK(&F, 2158u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tftb1odc739t5 gm_l24;
    gm_tftb1odc739t5 gm_l25;
    gm_tftb1odc739t5 gm_l26;
    gm_tq7s98ihonkju gm_l27;
    void * t13 = gm_l1;
    gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t13) + 104));
    gm_l6 = t14;
    void * t15 = gm_l0;
    gm_b0_1 t16 = gm_f_push_scope_mu7j3lg((void *)NULL, cx, NULL, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            {
                void * t17 = gm_l1;
                uint8_t t18 = (uint8_t)((((uint8_t *)t17))[32] != 0);
                if (!t18) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&gm_l7), ((uint8_t *)t17), 32);
            }
            {
                void * t19 = gm_l0;
                gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
                gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l7) + 16));
                gm_ta6d02vm4prht t22;
                memset(&t22, 0, sizeof t22);
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)2ULL));
                gm_b0_1 t23 = gm_f_declare_3l5mhoj((void *)NULL, cx, NULL, t19, t20, &t22, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t24 = gm_l1;
        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 40));
        uint64_t t26 = GM_LD(uint64_t, ((((uint8_t *)t24) + 40) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t26, gm_srclfnv05vuf0b8, 279, 16);
        memmove(((uint8_t *)&F.l8), (((uint8_t *)t25) + (uintptr_t)((uint64_t)0ULL) * 64), 64);
    }
    void * t27 = gm_l1;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 40) + 8));
    uint8_t t29 = (!(t28 == ((uint64_t)1ULL)));
    if (t29) {
        {
            gm_trqfvmjtt4sij t30;
            gm_f_list_ttksl9g((void *)&t30, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l9 = t30;
        }
        void * t31 = gm_l1;
        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 40));
        gm_l10 = t32;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t33 = gm_l11;
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t35 = (t33 < t34);
                if (!t35) {
                    goto gm_lb3;
                }
                {
                    void * t36 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t38 = gm_l11;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l12), (((uint8_t *)t36) + (uintptr_t)t38 * 64), 64);
                            }
                            {
                                void * t39 = (void *)((uint8_t *)&F.l9);
                                gm_t1s75i08qtptd t40;
                                memset(&t40, 0, sizeof t40);
                                gm_tl874t2atnlh3 t41 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 48));
                                gm_t0d02142k4tu8 t42 = GM_LD(gm_t0d02142k4tu8, ((uint8_t *)&F.l12));
                                gm_tnrgict8sthcv t43;
                                GM_ST(uint32_t, (uint8_t *)&t43 + 116, 0);
                                GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t43 + 0), t40);
                                GM_ST(gm_t0d02142k4tu8, ((uint8_t *)&t43 + 40), t42);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t43 + 104), t41);
                                gm_tftb1odc739t5 t44 = gm_f_push_l74t9rq(t39, &t43);
                                gm_l24 = t44;
                            }
                            uint8_t t45 = (uint8_t)!((((uint8_t *)&gm_l24))[0] != 0);
                            if (!t45) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l24) + 1, gm_srclfnv05vuf0b8, 282, 27);
                            goto gm_lb6;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 282, 9);
                    }
gm_lb6:;
                }
gm_lb5:;
                uint64_t t46 = gm_l11;
                uint64_t r47; bool o48 = __builtin_add_overflow(t46, ((uint64_t)1ULL), &r47);
                uint64_t t49 = r47;
                gm_l11 = t49;
            }
        }
gm_lb3:;
        void * t50 = gm_l1;
        void * t51 = GM_LD(void *, (((uint8_t *)t50) + 40));
        uint64_t t52 = GM_LD(uint64_t, ((((uint8_t *)t50) + 40) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t52)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t52, gm_srclfnv05vuf0b8, 283, 25);
        gm_tl874t2atnlh3 t53 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t51) + (uintptr_t)((uint64_t)0ULL) * 64) + 48));
        void * t54 = gm_l1;
        void * t55 = GM_LD(void *, (((uint8_t *)t54) + 40));
        uint64_t t56 = GM_LD(uint64_t, ((((uint8_t *)t54) + 40) + 8));
        void * t57 = gm_l1;
        uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t57) + 40) + 8));
        uint64_t r59; bool o60 = __builtin_sub_overflow(t58, ((uint64_t)1ULL), &r59);
        if (o60) gm_trap("integer overflow in `-`", gm_srclfnv05vuf0b8, 283, 48);
        uint64_t t61 = r59;
        if ((uintptr_t)t61 >= (uintptr_t)(t56)) gm_trap_index((uintptr_t)t61, t56, gm_srclfnv05vuf0b8, 283, 41);
        gm_tl874t2atnlh3 t62 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t55) + (uintptr_t)t61 * 64) + 48));
        gm_tl874t2atnlh3 t63 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t53), GM_CONV(gm_cseahvg8v7p0vs, t62)));
        gm_l13 = t63;
        {
            void * t64 = gm_l1;
            void * t65 = GM_LD(void *, (((uint8_t *)t64) + 40));
            uint64_t t66 = GM_LD(uint64_t, ((((uint8_t *)t64) + 40) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t66)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t66, gm_srclfnv05vuf0b8, 284, 35);
            uint32_t t67 = GM_LD(uint32_t, (((uint8_t *)t65) + (uintptr_t)((uint64_t)0ULL) * 64));
            gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
            gm_tl874t2atnlh3 t69 = gm_l13;
            gm_to361lgknsu69 t70;
            GM_ST(uint8_t, (uint8_t *)&t70 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t70 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t70 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t70 + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&t70 + 32, 0);
            GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)8ULL));
            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 8), t68);
            gm_t0d02142k4tu8 t71;
            GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t71 + 60, 0);
            GM_ST(uint32_t, ((uint8_t *)&t71 + 0), t67);
            GM_ST(gm_to361lgknsu69, ((uint8_t *)&t71 + 8), t70);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t71 + 48), t69);
            F.l8 = t71;
        }
    }
    {
        gm_trqfvmjtt4sij t72;
        gm_f_list_6l26q4a((void *)&t72, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t72;
    }
    void * t73 = gm_l0;
    void * t74 = (void *)((uint8_t *)&F.l8);
    gm_t88rcucg1b7uk t75 = gm_l2;
    void * t76 = (void *)((uint8_t *)&F.l14);
    gm_t9qkh0rsooc8d t77;
    GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)1ULL));
    void * t78 = gm_f_pattern_5gn6kid((void *)NULL, cx, NULL, t73, t74, t75, t77, t76);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t78;
    {
        {
            void * t79 = gm_l0;
            void * t80 = GM_LD(void *, ((uint8_t *)t79));
            void * t81 = (void *)(((uint8_t *)t80) + 8);
            gm_t88rcucg1b7uk t82 = gm_l2;
            uint8_t t83 = gm_f_is_error_8k27gd1(t81, GM_CONV(gm_csguankko4lmhd, t82));
            uint8_t t84 = (uint8_t)!t83;
            if (!t84) {
                goto gm_lb9;
            }
            void * t85 = gm_l0;
            void * t86 = GM_LD(void *, ((uint8_t *)t85));
            void * t87 = gm_l15;
            uint8_t t88 = gm_f_irrefutable_lpkmeii((void *)NULL, cx, NULL, t86, t87);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t89 = (uint8_t)!t88;
            if (!t89) {
                goto gm_lb9;
            }
            void * t90 = gm_l0;
            gm_tl874t2atnlh3 t91 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l8) + 48));
            gm_b16_8 t92;
            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_so4k586t2v79t));
            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(63));
            gm_b0_1 t93 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t90, t91, t92);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    void * t94 = gm_l0;
    void * t95 = (void *)((uint8_t *)&F.l14);
    gm_b0_1 t96 = gm_f_declare_binds_rk1ncsj((void *)NULL, cx, NULL, t94, t95);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memset(&gm_l16, 0, sizeof gm_l16);
    }
    {
        {
            {
                void * t97 = gm_l1;
                uint8_t t98 = (uint8_t)((((uint8_t *)t97))[32] != 0);
                if (!t98) {
                    goto gm_lb11;
                }
                memmove(((uint8_t *)&gm_l17), ((uint8_t *)t97), 32);
            }
            {
                gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
                GM_ST(uint8_t, (uint8_t *)&gm_l16 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l16 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l16 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l16), t99);
                ((uint8_t *)&gm_l16)[16] = 1;
            }
            goto gm_lb10;
        }
gm_lb11:;
    }
gm_lb10:;
    {
        void * t100 = gm_l0;
        void * t101 = gm_l0;
        void * t102 = GM_LD(void *, ((uint8_t *)t101));
        void * t103 = (void *)(((uint8_t *)t102) + 8);
        gm_th2lqbo77pvsc t104 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l16));
        gm_t88rcucg1b7uk t105 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t103);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t1qr0p6kln6tf t106;
        GM_ST(uint8_t, (uint8_t *)&t106 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t106 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t106 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t106 + 0), ((uint8_t)1ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t106 + 4), t105);
        uint32_t t107 = gm_f_new_label_3207tcb((void *)NULL, cx, NULL, t100, &t104, ((uint8_t)1), t106);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l18 = t107;
    }
    void * t108 = gm_l0;
    void * t109 = gm_l1;
    void * t110 = (void *)(((uint8_t *)t109) + 64);
    void * t111 = gm_f_block_q09sn1p((void *)NULL, cx, NULL, t108, t110, ((uint8_t)0));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l19 = t111;
    {
        void * t112 = gm_l0;
        void * t113 = (void *)(((uint8_t *)t112) + 216);
        gm_te5gbhu3us3k4 t114;
        gm_f_pop_ruvva9t((void *)&t114, t113);
    }
    void * t115 = gm_l0;
    uint32_t t116 = gm_l18;
    uint8_t t117 = gm_f_forget_label_breaks_vl4mn72(t115, t116);
    void * t118 = gm_l0;
    gm_f_pop_scope_g5j7o4e(t118);
    {
        gm_trqfvmjtt4sij t119;
        gm_f_list_58nr42v_2((void *)&t119, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l20 = t119;
    }
    {
        void * t120 = (void *)((uint8_t *)&F.l20);
        void * t121 = gm_l15;
        void * t122 = gm_l19;
        gm_tbbqefuhv2r8h t123;
        GM_ST(void *, ((uint8_t *)&t123 + 0), t121);
        GM_ST(void *, ((uint8_t *)&t123 + 8), ((void *)0));
        GM_ST(void *, ((uint8_t *)&t123 + 16), t122);
        gm_tftb1odc739t5 t124 = gm_f_push_bpovr2k_2(t120, &t123);
        gm_l25 = t124;
    }
    uint8_t t125 = (uint8_t)!((((uint8_t *)&gm_l25))[0] != 0);
    if (!t125) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l25) + 1, gm_srclfnv05vuf0b8, 300, 5);
    {
        void * t126 = gm_l0;
        void * t127 = GM_LD(void *, ((uint8_t *)t126));
        void * t128 = (void *)(((uint8_t *)t127) + 8);
        gm_t88rcucg1b7uk t129 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t128);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t130 = gm_l3;
        gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
        gm_tkaapcii86udk t132;
        GM_ST(void *, ((uint8_t *)&t132 + 0), t130);
        GM_ST(gm_b16_8, ((uint8_t *)&t132 + 8), t131);
        gm_tl874t2atnlh3 t133 = gm_l6;
        gm_tmun1frmr8p8u t134;
        memset(&t134, 0, sizeof t134);
        GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)43ULL));
        GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t134 + 8), t132);
        void * t135 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t129, &t134, t133);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l21 = t135;
    }
    {
        gm_trqfvmjtt4sij t136;
        gm_f_list_ir0h3tc_2((void *)&t136, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l22 = t136;
    }
    {
        void * t137 = (void *)((uint8_t *)&F.l22);
        void * t138 = gm_l21;
        gm_trcmmd12cefb1 t139;
        GM_ST(uint8_t, (uint8_t *)&t139 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t139 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t139 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t139 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t139 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t139 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t139 + 8), t138);
        gm_tftb1odc739t5 t140 = gm_f_push_d6c76ud_2(t137, &t139);
        gm_l26 = t140;
    }
    uint8_t t141 = (uint8_t)!((((uint8_t *)&gm_l26))[0] != 0);
    if (!t141) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l26) + 1, gm_srclfnv05vuf0b8, 303, 5);
    {
        gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
        gm_tl874t2atnlh3 t143 = gm_l6;
        gm_tgabaikr08mjg t144;
        GM_ST(uint32_t, (uint8_t *)&t144 + 36, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t144 + 0), t142);
        GM_ST(void *, ((uint8_t *)&t144 + 16), ((void *)0));
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t144 + 24), t143);
        gm_tq7s98ihonkju t145 = gm_f_new_dsbahke((void *)NULL, cx, NULL, &t144, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kjm99s387um)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l27 = t145;
    }
    uint8_t t146 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
    if (!t146) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l27) + 8, gm_srclfnv05vuf0b8, 304, 11);
    void * t147 = GM_LD(void *, (((uint8_t *)&gm_l27) + 8));
    gm_l23 = t147;
    {
        void * t148 = gm_l0;
        void * t149 = GM_LD(void *, ((uint8_t *)t148));
        void * t150 = (void *)(((uint8_t *)t149) + 8);
        gm_t88rcucg1b7uk t151 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t150);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t152 = gm_l18;
        gm_b16_8 t153 = gm_l4;
        void * t154 = gm_l23;
        void * t155 = gm_l5;
        gm_t710lsrq1m8gk t156;
        GM_ST(uint32_t, (uint8_t *)&t156 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t156 + 0), t152);
        GM_ST(gm_b16_8, ((uint8_t *)&t156 + 8), t153);
        GM_ST(void *, ((uint8_t *)&t156 + 24), t154);
        GM_ST(void *, ((uint8_t *)&t156 + 32), t155);
        gm_tl874t2atnlh3 t157 = gm_l6;
        gm_tmun1frmr8p8u t158;
        GM_ST(uint8_t, (uint8_t *)&t158 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t158 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t158 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t158 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t158 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t158 + 0), ((uint8_t)47ULL));
        GM_ST(gm_t710lsrq1m8gk, ((uint8_t *)&t158 + 8), t156);
        void * t159 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t151, &t158, t157);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t159;
        goto gm_fret;
    }
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_range_loop_44fv3au(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, gm_t88rcucg1b7uk a4, uint8_t a5) {
    struct gm_fr_range_loop_44fv3au F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    void * gm_l2; /* lo */
    void * gm_l3; /* hi */
    gm_t88rcucg1b7uk gm_l4; /* elem */
    uint8_t gm_l5; /* inclusive */
    gm_t88rcucg1b7uk gm_l7; /* b */
    uint32_t gm_l8; /* hi_t */
    uint32_t gm_l9; /* i */
    gm_closure gm_l10; /* local */
    uint32_t gm_l12; /* going */
    void * gm_l13; /* at_end */
    void * gm_l17; /* step */
    void * gm_l19; /* lp */
    GM_STACK_CHECK(&F, 2410u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tftb1odc739t5 gm_l20;
    gm_tftb1odc739t5 gm_l21;
    gm_tftb1odc739t5 gm_l22;
    gm_tftb1odc739t5 gm_l23;
    gm_tftb1odc739t5 gm_l24;
    gm_tftb1odc739t5 gm_l25;
    gm_tftb1odc739t5 gm_l26;
    gm_tftb1odc739t5 gm_l27;
    gm_tftb1odc739t5 gm_l28;
    void * t2 = gm_l1;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t2) + 104));
    F.l6 = t3;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_t88rcucg1b7uk t7 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t7;
    void * t8 = gm_l0;
    gm_t88rcucg1b7uk t9 = gm_l4;
    gm_tl874t2atnlh3 t10 = F.l6;
    uint32_t t11 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t8, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t11;
    void * t12 = gm_l0;
    gm_t88rcucg1b7uk t13 = gm_l4;
    gm_tl874t2atnlh3 t14 = F.l6;
    uint32_t t15 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t12, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t15;
    gm_closure t16 = ((gm_closure){(void *)gm_f_local_i91hglv, (void *)&F.h, cx});
    gm_l10 = t16;
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_ir0h3tc_2((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t17;
    }
    {
        void * t18 = (void *)((uint8_t *)&F.l11);
        uint32_t t19 = gm_l9;
        void * t20 = gm_l2;
        gm_ttggq7ng4kp3p t21;
        GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t19);
        GM_ST(void *, ((uint8_t *)&t21 + 8), t20);
        gm_trcmmd12cefb1 t22;
        GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t22 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t22 + 8), t21);
        gm_tftb1odc739t5 t23 = gm_f_push_d6c76ud_2(t18, &t22);
        gm_l20 = t23;
    }
    uint8_t t24 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
    if (!t24) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l20) + 1, gm_srclfnv05vuf0b8, 231, 5);
    {
        void * t25 = (void *)((uint8_t *)&F.l11);
        uint32_t t26 = gm_l8;
        void * t27 = gm_l3;
        gm_ttggq7ng4kp3p t28;
        GM_ST(uint32_t, (uint8_t *)&t28 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t28 + 0), t26);
        GM_ST(void *, ((uint8_t *)&t28 + 8), t27);
        gm_trcmmd12cefb1 t29;
        GM_ST(uint8_t, (uint8_t *)&t29 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t29 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t29 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t29 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t29 + 8), t28);
        gm_tftb1odc739t5 t30 = gm_f_push_d6c76ud_2(t25, &t29);
        gm_l21 = t30;
    }
    uint8_t t31 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
    if (!t31) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l21) + 1, gm_srclfnv05vuf0b8, 232, 5);
    uint8_t t32 = gm_l5;
    uint8_t t33 = (uint8_t)!t32;
    if (t33) {
        void * t34 = (void *)((uint8_t *)&F.l11);
        void * t35 = gm_l0;
        void * t36 = gm_l1;
        gm_t88rcucg1b7uk t37 = gm_l4;
        uint32_t t38 = gm_l9;
        gm_t88rcucg1b7uk t39 = gm_l4;
        gm_closure t40 = gm_l10;
        uint32_t t41 = gm_l8;
        gm_t88rcucg1b7uk t42 = gm_l4;
        gm_closure t43 = t40;
        gm_node *ccx44 = t43.cx;
        gm_node cn45; { gm_node *f = gm_find(cx, 587034433); if (f) { cn45 = *f; cn45.next = ccx44; ccx44 = &cn45; } }
        void * t46 = t43.code;
        void * t47;
        if (GM_PTR_TAGGED(t46)) {
            t47 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t46))(t41, GM_CONV(gm_csguankko4lmhd, t42));
        } else {
            t47 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t46)(t43.env, ccx44, NULL, t41, t42);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t48 = gm_l10;
        uint32_t t49 = gm_l9;
        gm_t88rcucg1b7uk t50 = gm_l4;
        gm_closure t51 = t48;
        gm_node *ccx52 = t51.cx;
        gm_node cn53; { gm_node *f = gm_find(cx, 587034433); if (f) { cn53 = *f; cn53.next = ccx52; ccx52 = &cn53; } }
        void * t54 = t51.code;
        void * t55;
        if (GM_PTR_TAGGED(t54)) {
            t55 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t54))(t49, GM_CONV(gm_csguankko4lmhd, t50));
        } else {
            t55 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t54)(t51.env, ccx52, NULL, t49, t50);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t56 = gm_f_counting_loop_s4u2ugd((void *)NULL, cx, NULL, t35, t36, t37, t38, t39, t47, t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trcmmd12cefb1 t57;
        GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t57 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t57 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t57 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t57 + 8), t56);
        gm_tftb1odc739t5 t58 = gm_f_push_d6c76ud_2(t34, &t57);
        gm_l22 = t58;
        uint8_t t59 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
        if (!t59) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l22) + 1, gm_srclfnv05vuf0b8, 234, 9);
        void * t60 = gm_l0;
        void * t61 = GM_LD(void *, ((uint8_t *)t60));
        gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_tl874t2atnlh3 t63 = F.l6;
        void * t64 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t61, t62, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t64;
        goto gm_fret;
    }
    void * t65 = gm_l0;
    gm_t88rcucg1b7uk t66 = gm_l7;
    gm_tl874t2atnlh3 t67 = F.l6;
    uint32_t t68 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t65, t66, t67);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t68;
    {
        void * t69 = (void *)((uint8_t *)&F.l11);
        uint32_t t70 = gm_l12;
        gm_t88rcucg1b7uk t71 = gm_l7;
        gm_closure t72 = gm_l10;
        uint32_t t73 = gm_l9;
        gm_t88rcucg1b7uk t74 = gm_l4;
        gm_ts6oqppjh0ba3 t75;
        GM_ST(uint8_t, (uint8_t *)&t75 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)11ULL));
        gm_closure t76 = t72;
        gm_node *ccx77 = t76.cx;
        gm_node cn78; { gm_node *f = gm_find(cx, 587034433); if (f) { cn78 = *f; cn78.next = ccx77; ccx77 = &cn78; } }
        void * t79 = t76.code;
        void * t80;
        if (GM_PTR_TAGGED(t79)) {
            t80 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t79))(t73, GM_CONV(gm_csguankko4lmhd, t74));
        } else {
            t80 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t79)(t76.env, ccx77, NULL, t73, t74);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t81 = gm_l10;
        uint32_t t82 = gm_l8;
        gm_t88rcucg1b7uk t83 = gm_l4;
        gm_closure t84 = t81;
        gm_node *ccx85 = t84.cx;
        gm_node cn86; { gm_node *f = gm_find(cx, 587034433); if (f) { cn86 = *f; cn86.next = ccx85; ccx85 = &cn86; } }
        void * t87 = t84.code;
        void * t88;
        if (GM_PTR_TAGGED(t87)) {
            t88 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t87))(t82, GM_CONV(gm_csguankko4lmhd, t83));
        } else {
            t88 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t87)(t84.env, ccx85, NULL, t82, t83);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl9d7m1k5lbd t89;
        GM_ST(uint16_t, (uint8_t *)&t89 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t89 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t89 + 0), t75);
        GM_ST(void *, ((uint8_t *)&t89 + 8), t80);
        GM_ST(void *, ((uint8_t *)&t89 + 16), t88);
        gm_tl874t2atnlh3 t90 = F.l6;
        gm_tmun1frmr8p8u t91;
        memset(&t91, 0, sizeof t91);
        GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)29ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t91 + 8), t89);
        void * t92 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t71, &t91, t90);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ttggq7ng4kp3p t93;
        GM_ST(uint32_t, (uint8_t *)&t93 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t93 + 0), t70);
        GM_ST(void *, ((uint8_t *)&t93 + 8), t92);
        gm_trcmmd12cefb1 t94;
        GM_ST(uint8_t, (uint8_t *)&t94 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t94 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t94 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t94 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t94 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t94 + 8), t93);
        gm_tftb1odc739t5 t95 = gm_f_push_d6c76ud_2(t69, &t94);
        gm_l23 = t95;
    }
    uint8_t t96 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
    if (!t96) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l23) + 1, gm_srclfnv05vuf0b8, 238, 5);
    {
        gm_t88rcucg1b7uk t97 = gm_l7;
        gm_closure t98 = gm_l10;
        uint32_t t99 = gm_l9;
        gm_t88rcucg1b7uk t100 = gm_l4;
        gm_closure t101 = t98;
        gm_node *ccx102 = t101.cx;
        gm_node cn103; { gm_node *f = gm_find(cx, 587034433); if (f) { cn103 = *f; cn103.next = ccx102; ccx102 = &cn103; } }
        void * t104 = t101.code;
        void * t105;
        if (GM_PTR_TAGGED(t104)) {
            t105 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t104))(t99, GM_CONV(gm_csguankko4lmhd, t100));
        } else {
            t105 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t104)(t101.env, ccx102, NULL, t99, t100);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_closure t106 = gm_l10;
        uint32_t t107 = gm_l8;
        gm_t88rcucg1b7uk t108 = gm_l4;
        gm_closure t109 = t106;
        gm_node *ccx110 = t109.cx;
        gm_node cn111; { gm_node *f = gm_find(cx, 587034433); if (f) { cn111 = *f; cn111.next = ccx110; ccx110 = &cn111; } }
        void * t112 = t109.code;
        void * t113;
        if (GM_PTR_TAGGED(t112)) {
            t113 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t112))(t107, GM_CONV(gm_csguankko4lmhd, t108));
        } else {
            t113 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t112)(t109.env, ccx110, NULL, t107, t108);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlcl4u558l6p5 t114;
        GM_ST(uint8_t, (uint8_t *)&t114 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t114 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t114 + 20, 0);
        GM_ST(void *, ((uint8_t *)&t114 + 0), t105);
        GM_ST(void *, ((uint8_t *)&t114 + 8), t113);
        GM_ST(uint8_t, ((uint8_t *)&t114 + 16), ((uint8_t)0));
        gm_tl874t2atnlh3 t115 = F.l6;
        gm_tmun1frmr8p8u t116;
        memset(&t116, 0, sizeof t116);
        GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)42ULL));
        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t116 + 8), t114);
        void * t117 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t97, &t116, t115);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t117;
    }
    {
        gm_trqfvmjtt4sij t118;
        gm_f_list_ir0h3tc_2((void *)&t118, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t118;
    }
    {
        void * t119 = (void *)((uint8_t *)&F.l14);
        gm_closure t120 = gm_l10;
        uint32_t t121 = gm_l12;
        gm_t88rcucg1b7uk t122 = gm_l7;
        gm_closure t123 = t120;
        gm_node *ccx124 = t123.cx;
        gm_node cn125; { gm_node *f = gm_find(cx, 587034433); if (f) { cn125 = *f; cn125.next = ccx124; ccx124 = &cn125; } }
        void * t126 = t123.code;
        void * t127;
        if (GM_PTR_TAGGED(t126)) {
            t127 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t126))(t121, GM_CONV(gm_csguankko4lmhd, t122));
        } else {
            t127 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t126)(t123.env, ccx124, NULL, t121, t122);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t128 = gm_l7;
        gm_tl874t2atnlh3 t129 = F.l6;
        gm_tmun1frmr8p8u t130;
        memset(&t130, 0, sizeof t130);
        GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)3ULL));
        GM_ST(uint8_t, ((uint8_t *)&t130 + 8), ((uint8_t)0));
        void * t131 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t128, &t130, t129);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t3mf58gv9kf3n t132;
        GM_ST(void *, ((uint8_t *)&t132 + 0), t127);
        GM_ST(void *, ((uint8_t *)&t132 + 8), t131);
        gm_trcmmd12cefb1 t133;
        GM_ST(uint8_t, (uint8_t *)&t133 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t133 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t133 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t133 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t133 + 8), t132);
        gm_tftb1odc739t5 t134 = gm_f_push_d6c76ud_2(t119, &t133);
        gm_l24 = t134;
    }
    uint8_t t135 = (uint8_t)!((((uint8_t *)&gm_l24))[0] != 0);
    if (!t135) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l24) + 1, gm_srclfnv05vuf0b8, 241, 5);
    {
        gm_trqfvmjtt4sij t136;
        gm_f_list_ir0h3tc_2((void *)&t136, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l15 = t136;
    }
    {
        void * t137 = (void *)((uint8_t *)&F.l15);
        uint32_t t138 = gm_l9;
        gm_t88rcucg1b7uk t139 = gm_l4;
        gm_tl874t2atnlh3 t140 = F.l6;
        gm_trcmmd12cefb1 t141;
        gm_f_increment_12n73t5((void *)&t141, (void *)NULL, cx, NULL, t138, t139, t140);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tftb1odc739t5 t142 = gm_f_push_d6c76ud_2(t137, &t141);
        gm_l25 = t142;
    }
    uint8_t t143 = (uint8_t)!((((uint8_t *)&gm_l25))[0] != 0);
    if (!t143) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l25) + 1, gm_srclfnv05vuf0b8, 243, 5);
    {
        gm_trqfvmjtt4sij t144;
        gm_f_list_v5d1o9b_2((void *)&t144, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t144;
    }
    {
        void * t145 = (void *)((uint8_t *)&F.l16);
        void * t146 = gm_l13;
        gm_tlr9dp305htm7 t147;
        GM_ST(uint8_t, (uint8_t *)&t147 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t147 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t147 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t147 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t147 + 8), t146);
        gm_tftb1odc739t5 t148 = gm_f_push_eb7kbhp_2(t145, &t147);
        gm_l26 = t148;
    }
    uint8_t t149 = (uint8_t)!((((uint8_t *)&gm_l26))[0] != 0);
    if (!t149) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l26) + 1, gm_srclfnv05vuf0b8, 245, 5);
    {
        void * t150 = gm_l0;
        void * t151 = GM_LD(void *, ((uint8_t *)t150));
        void * t152 = (void *)(((uint8_t *)t151) + 8);
        gm_t88rcucg1b7uk t153 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t152);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t154 = GM_LD(gm_b16_8, ((uint8_t *)&F.l16));
        void * t155 = gm_l0;
        void * t156 = GM_LD(void *, ((uint8_t *)t155));
        gm_b16_8 t157 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
        gm_tl874t2atnlh3 t158 = F.l6;
        void * t159 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t156, t157, t158);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t160 = gm_l0;
        void * t161 = GM_LD(void *, ((uint8_t *)t160));
        gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
        gm_tl874t2atnlh3 t163 = F.l6;
        void * t164 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t161, t162, t163);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl2khmuphncd t165;
        GM_ST(gm_b16_8, ((uint8_t *)&t165 + 0), t154);
        GM_ST(void *, ((uint8_t *)&t165 + 16), t159);
        GM_ST(void *, ((uint8_t *)&t165 + 24), t164);
        gm_tl874t2atnlh3 t166 = F.l6;
        gm_tmun1frmr8p8u t167;
        GM_ST(uint8_t, (uint8_t *)&t167 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t167 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t167 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t167 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t167 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t167 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t167 + 0), ((uint8_t)46ULL));
        GM_ST(gm_trl2khmuphncd, ((uint8_t *)&t167 + 8), t165);
        void * t168 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t153, &t167, t166);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t168;
    }
    {
        gm_trqfvmjtt4sij t169;
        gm_f_list_v5d1o9b_2((void *)&t169, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l18 = t169;
    }
    {
        void * t170 = (void *)((uint8_t *)&F.l18);
        gm_closure t171 = gm_l10;
        uint32_t t172 = gm_l12;
        gm_t88rcucg1b7uk t173 = gm_l7;
        gm_closure t174 = t171;
        gm_node *ccx175 = t174.cx;
        gm_node cn176; { gm_node *f = gm_find(cx, 587034433); if (f) { cn176 = *f; cn176.next = ccx175; ccx175 = &cn176; } }
        void * t177 = t174.code;
        void * t178;
        if (GM_PTR_TAGGED(t177)) {
            t178 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t177))(t172, GM_CONV(gm_csguankko4lmhd, t173));
        } else {
            t178 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t177)(t174.env, ccx175, NULL, t172, t173);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tlr9dp305htm7 t179;
        GM_ST(uint8_t, (uint8_t *)&t179 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t179 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t179 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t179 + 16, 0);
        GM_ST(uint8_t, ((uint8_t *)&t179 + 0), ((uint8_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t179 + 8), t178);
        gm_tftb1odc739t5 t180 = gm_f_push_eb7kbhp_2(t170, &t179);
        gm_l27 = t180;
    }
    uint8_t t181 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
    if (!t181) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l27) + 1, gm_srclfnv05vuf0b8, 248, 5);
    void * t182 = gm_l0;
    void * t183 = gm_l1;
    gm_t88rcucg1b7uk t184 = gm_l4;
    gm_closure t185 = gm_l10;
    uint32_t t186 = gm_l9;
    gm_t88rcucg1b7uk t187 = gm_l4;
    gm_closure t188 = t185;
    gm_node *ccx189 = t188.cx;
    gm_node cn190; { gm_node *f = gm_find(cx, 587034433); if (f) { cn190 = *f; cn190.next = ccx189; ccx189 = &cn190; } }
    void * t191 = t188.code;
    void * t192;
    if (GM_PTR_TAGGED(t191)) {
        t192 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t191))(t186, GM_CONV(gm_csguankko4lmhd, t187));
    } else {
        t192 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t191)(t188.env, ccx189, NULL, t186, t187);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t193 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
    void * t194 = gm_l17;
    void * t195 = gm_f_loop_with_pattern_d8vl0mj((void *)NULL, cx, NULL, t182, t183, t184, t192, t193, t194);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l19 = t195;
    {
        void * t196 = (void *)((uint8_t *)&F.l11);
        void * t197 = gm_l19;
        gm_trcmmd12cefb1 t198;
        GM_ST(uint8_t, (uint8_t *)&t198 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t198 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t198 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t198 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t198 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t198 + 0), ((uint8_t)4ULL));
        GM_ST(void *, ((uint8_t *)&t198 + 8), t197);
        gm_tftb1odc739t5 t199 = gm_f_push_d6c76ud_2(t196, &t198);
        gm_l28 = t199;
    }
    uint8_t t200 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
    if (!t200) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l28) + 1, gm_srclfnv05vuf0b8, 250, 5);
    void * t201 = gm_l0;
    void * t202 = GM_LD(void *, ((uint8_t *)t201));
    gm_b16_8 t203 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
    gm_tl874t2atnlh3 t204 = F.l6;
    void * t205 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t202, t203, t204);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t205;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_range_test_tqcppmu(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, void * a3, void * a4, gm_t88rcucg1b7uk a5, uint8_t a6, uint8_t a7, gm_tl874t2atnlh3 a8) {
    struct gm_fr_range_test_tqcppmu F;
    void * gm_l0; /* cx */
    void * gm_l1; /* elem */
    gm_b16_8 gm_l2; /* lets */
    void * gm_l3; /* lo */
    void * gm_l4; /* hi */
    uint8_t gm_l6; /* inclusive */
    uint8_t gm_l7; /* negated */
    gm_t88rcucg1b7uk gm_l9; /* b */
    gm_closure gm_l11; /* x */
    gm_ts6oqppjh0ba3 gm_l12; /* upper */
    void * gm_l13; /* test */
    GM_STACK_CHECK(&F, 977u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    F.l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    F.l8 = a8;
    gm_tftb1odc739t5 gm_l15;
    gm_tftb1odc739t5 gm_l16;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t5;
    void * t6 = gm_l0;
    gm_t88rcucg1b7uk t7 = F.l5;
    gm_tl874t2atnlh3 t8 = F.l8;
    uint32_t t9 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t6, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l10 = t9;
    gm_closure t10 = ((gm_closure){(void *)gm_f_x_dmu97o4, (void *)&F.h, cx});
    gm_l11 = t10;
    uint8_t t11 = gm_l6;
    if (t11) {
        gm_ts6oqppjh0ba3 t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)11ULL));
        gm_l12 = t12;
    } else {
        gm_ts6oqppjh0ba3 t13;
        GM_ST(uint8_t, (uint8_t *)&t13 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)10ULL));
        gm_l12 = t13;
    }
    {
        gm_t88rcucg1b7uk t14 = gm_l9;
        gm_t88rcucg1b7uk t15 = gm_l9;
        void * t16 = gm_l3;
        gm_closure t17 = gm_l11;
        gm_ts6oqppjh0ba3 t18;
        GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)11ULL));
        gm_closure t19 = t17;
        gm_node *ccx20 = t19.cx;
        gm_node cn21; { gm_node *f = gm_find(cx, 587034433); if (f) { cn21 = *f; cn21.next = ccx20; ccx20 = &cn21; } }
        void * t22 = t19.code;
        void * t23;
        if (GM_PTR_TAGGED(t22)) {
            t23 = ((void * (*)(void))GM_PTR_UNTAG(t22))();
        } else {
            t23 = ((void * (*)(void *, gm_node *, gm_node *))t22)(t19.env, ccx20, NULL);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trl9d7m1k5lbd t24;
        GM_ST(uint16_t, (uint8_t *)&t24 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t24 + 0), t18);
        GM_ST(void *, ((uint8_t *)&t24 + 8), t16);
        GM_ST(void *, ((uint8_t *)&t24 + 16), t23);
        gm_tl874t2atnlh3 t25 = F.l8;
        gm_tmun1frmr8p8u t26;
        memset(&t26, 0, sizeof t26);
        GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)29ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t26 + 8), t24);
        void * t27 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t15, &t26, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t28 = gm_l9;
        gm_ts6oqppjh0ba3 t29 = gm_l12;
        gm_closure t30 = gm_l11;
        gm_closure t31 = t30;
        gm_node *ccx32 = t31.cx;
        gm_node cn33; { gm_node *f = gm_find(cx, 587034433); if (f) { cn33 = *f; cn33.next = ccx32; ccx32 = &cn33; } }
        void * t34 = t31.code;
        void * t35;
        if (GM_PTR_TAGGED(t34)) {
            t35 = ((void * (*)(void))GM_PTR_UNTAG(t34))();
        } else {
            t35 = ((void * (*)(void *, gm_node *, gm_node *))t34)(t31.env, ccx32, NULL);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t36 = gm_l4;
        gm_trl9d7m1k5lbd t37;
        GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t37 + 0), t29);
        GM_ST(void *, ((uint8_t *)&t37 + 8), t35);
        GM_ST(void *, ((uint8_t *)&t37 + 16), t36);
        gm_tl874t2atnlh3 t38 = F.l8;
        gm_tmun1frmr8p8u t39;
        memset(&t39, 0, sizeof t39);
        GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)29ULL));
        GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t39 + 8), t37);
        void * t40 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t28, &t39, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ta612fil812pm t41;
        GM_ST(uint8_t, (uint8_t *)&t41 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t41 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)1));
        GM_ST(void *, ((uint8_t *)&t41 + 8), t27);
        GM_ST(void *, ((uint8_t *)&t41 + 16), t40);
        gm_tl874t2atnlh3 t42 = F.l8;
        gm_tmun1frmr8p8u t43;
        memset(&t43, 0, sizeof t43);
        GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)30ULL));
        GM_ST(gm_ta612fil812pm, ((uint8_t *)&t43 + 8), t41);
        void * t44 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t14, &t43, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t44;
    }
    uint8_t t45 = gm_l7;
    if (t45) {
        gm_t88rcucg1b7uk t46 = gm_l9;
        void * t47 = gm_l13;
        gm_t9qkh0rsooc8d t48;
        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)2ULL));
        gm_t8ghgl2jj0qha t49;
        GM_ST(uint8_t, (uint8_t *)&t49 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t49 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t49 + 0), t48);
        GM_ST(void *, ((uint8_t *)&t49 + 8), t47);
        gm_tl874t2atnlh3 t50 = F.l8;
        gm_tmun1frmr8p8u t51;
        memset(&t51, 0, sizeof t51);
        GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)28ULL));
        GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t51 + 8), t49);
        void * t52 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t46, &t51, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t52;
    }
    {
        gm_trqfvmjtt4sij t53;
        gm_f_list_ir0h3tc_2((void *)&t53, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t53;
    }
    {
        void * t54 = (void *)((uint8_t *)&F.l14);
        uint32_t t55 = F.l10;
        void * t56 = gm_l1;
        gm_ttggq7ng4kp3p t57;
        GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t57 + 0), t55);
        GM_ST(void *, ((uint8_t *)&t57 + 8), t56);
        gm_trcmmd12cefb1 t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t58 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t58 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t58 + 8), t57);
        gm_tftb1odc739t5 t59 = gm_f_push_d6c76ud_2(t54, &t58);
        gm_l15 = t59;
    }
    uint8_t t60 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
    if (!t60) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l15) + 1, gm_srclfnv05vuf0b8, 184, 5);
    void * t61 = (void *)((uint8_t *)&F.l14);
    gm_b16_8 t62 = gm_l2;
    gm_tftb1odc739t5 t63 = gm_f_extend_nkql463(t61, t62);
    gm_l16 = t63;
    uint8_t t64 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
    if (!t64) gm_trap_unwrap(&gm_tyo86ks9qkvt, ((uint8_t *)&gm_l16) + 1, gm_srclfnv05vuf0b8, 185, 5);
    gm_t88rcucg1b7uk t65 = gm_l9;
    gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
    void * t67 = gm_l13;
    gm_tl874t2atnlh3 t68 = F.l8;
    void * t69 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t65, t66, t67, t68);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t69;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_tuple_elem_join_om8llaj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_tuple_elem_join_om8llaj F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* elems */
    void * gm_l2; /* tys */
    gm_t88rcucg1b7uk gm_l3; /* first */
    uint8_t gm_l4; /* differ */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t88rcucg1b7uk gm_l7; /* e */
    gm_t88rcucg1b7uk gm_l8; /* r */
    gm_t88rcucg1b7uk gm_l9; /* joined */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t88rcucg1b7uk gm_l12; /* e */
    gm_t88rcucg1b7uk gm_l13; /* r */
    GM_STACK_CHECK(&F, 714u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_th2lqbo77pvsc gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    gm_t53at80pfdus3 gm_l19;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    void * t22 = (void *)(((uint8_t *)t21) + 8);
    gm_l2 = t22;
    void * t23 = gm_l0;
    void * t24 = (void *)(((uint8_t *)t23) + 96);
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, ((uint8_t *)t25));
    void * t27 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t28)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t28, gm_srclfnv05vuf0b8, 159, 37);
    gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t27) + (uintptr_t)((uint64_t)0ULL) * 4));
    gm_t88rcucg1b7uk t30 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t24, t26, t29);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t30;
    gm_l4 = ((uint8_t)0);
    gm_b16_8 t31 = gm_l1;
    gm_l5 = t31;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t32 = gm_l6;
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb1;
            }
            {
                void * t35 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t37 = gm_l6;
                {
                    {
                        gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t35) + (uintptr_t)t37 * 4));
                        gm_l7 = t38;
                        void * t39 = gm_l0;
                        void * t40 = (void *)(((uint8_t *)t39) + 96);
                        void * t41 = gm_l0;
                        void * t42 = GM_LD(void *, ((uint8_t *)t41));
                        gm_t88rcucg1b7uk t43 = gm_l7;
                        gm_t88rcucg1b7uk t44 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t40, t42, t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t44;
                        void * t45 = gm_l2;
                        gm_t88rcucg1b7uk t46 = gm_l8;
                        uint8_t t47 = gm_f_has_infer_3o82a0b(t45, GM_CONV(gm_csguankko4lmhd, t46));
                        if (t47) {
                            gm_l14 = ((uint8_t)1);
                        } else {
                            void * t48 = gm_l2;
                            gm_t88rcucg1b7uk t49 = gm_l8;
                            uint8_t t50 = gm_f_is_error_8k27gd1(t48, GM_CONV(gm_csguankko4lmhd, t49));
                            gm_l14 = t50;
                        }
                        uint8_t t51 = gm_l14;
                        if (t51) {
                            gm_tkn42u7na3t81 t52;
                            memset(&t52, 0, sizeof t52);
                            F.ret = t52;
                            goto gm_fret;
                        }
                        gm_t88rcucg1b7uk t53 = gm_l8;
                        gm_t88rcucg1b7uk t54 = gm_l3;
                        uint8_t t55 = (!gm_eq9m6mvtmgde(((uint8_t *)&t53), ((uint8_t *)&t54)));
                        if (t55) {
                            gm_l4 = ((uint8_t)1);
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 161, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t56 = gm_l6;
            uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)1ULL), &r57);
            uint64_t t59 = r57;
            gm_l6 = t59;
        }
    }
gm_lb1:;
    uint8_t t60 = gm_l4;
    uint8_t t61 = (uint8_t)!t60;
    if (t61) {
        gm_tkn42u7na3t81 t62;
        memset(&t62, 0, sizeof t62);
        F.ret = t62;
        goto gm_fret;
    }
    void * t63 = gm_l0;
    void * t64 = (void *)(((uint8_t *)t63) + 96);
    void * t65 = gm_l0;
    void * t66 = GM_LD(void *, ((uint8_t *)t65));
    void * t67 = gm_l0;
    gm_b16_8 t68 = gm_l1;
    gm_t88rcucg1b7uk t69 = gm_f_join_type_cck70vp((void *)NULL, cx, NULL, t67, t68);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t70 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t64, t66, t69);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t70;
    gm_b16_8 t71 = gm_l1;
    gm_l10 = t71;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t72 = gm_l11;
            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t74 = (t72 < t73);
            if (!t74) {
                goto gm_lb6;
            }
            {
                void * t75 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t77 = gm_l11;
                {
                    {
                        gm_t88rcucg1b7uk t78 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t75) + (uintptr_t)t77 * 4));
                        gm_l12 = t78;
                        void * t79 = gm_l0;
                        void * t80 = (void *)(((uint8_t *)t79) + 96);
                        void * t81 = gm_l0;
                        void * t82 = GM_LD(void *, ((uint8_t *)t81));
                        gm_t88rcucg1b7uk t83 = gm_l12;
                        gm_t88rcucg1b7uk t84 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t80, t82, t83);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l13 = t84;
                        {
                            {
                                gm_t88rcucg1b7uk t85 = gm_l13;
                                gm_t88rcucg1b7uk t86 = gm_l9;
                                uint8_t t87 = (!gm_eq9m6mvtmgde(((uint8_t *)&t85), ((uint8_t *)&t86)));
                                if (!t87) {
                                    goto gm_lb12;
                                }
                                void * t88 = gm_l0;
                                gm_t88rcucg1b7uk t89 = gm_l13;
                                gm_t88rcucg1b7uk t90 = gm_l9;
                                gm_f_coercion_steps_ibqvhta((void *)&gm_l16, (void *)NULL, cx, NULL, t88, t89, t90);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
                                        if (t91) {
                                            goto gm_lb14;
                                        }
                                        gm_l15 = ((uint8_t)1);
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                    {
                                        gm_l15 = ((uint8_t)0);
                                        goto gm_lb13;
                                    }
gm_lb15:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 170, 32);
                                }
gm_lb13:;
                                uint8_t t92 = gm_l15;
                                if (!t92) {
                                    goto gm_lb12;
                                }
                                void * t93 = gm_l2;
                                gm_t88rcucg1b7uk t94 = gm_l13;
                                uint8_t t95 = gm_f_is_positional_array_6sufsk8(t93, GM_CONV(gm_csguankko4lmhd, t94));
                                if (t95) {
                                    void * t96 = gm_l2;
                                    gm_t88rcucg1b7uk t97 = gm_l9;
                                    gm_f_kind_jcnt4hm((void *)&gm_l19, t96, GM_CONV(gm_csguankko4lmhd, t97));
                                    {
                                        {
                                            uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                                            uint8_t t99 = (uint8_t)(t98 == ((uint8_t)10ULL));
                                            if (!t99) {
                                                goto gm_lb17;
                                            }
                                            gm_l18 = ((uint8_t)1);
                                            goto gm_lb16;
                                        }
gm_lb17:;
                                        {
                                            gm_l18 = ((uint8_t)0);
                                            goto gm_lb16;
                                        }
gm_lb18:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 170, 109);
                                    }
gm_lb16:;
                                    uint8_t t100 = gm_l18;
                                    gm_l17 = t100;
                                } else {
                                    gm_l17 = ((uint8_t)0);
                                }
                                uint8_t t101 = gm_l17;
                                uint8_t t102 = (uint8_t)!t101;
                                if (!t102) {
                                    goto gm_lb12;
                                }
                                gm_tkn42u7na3t81 t103;
                                memset(&t103, 0, sizeof t103);
                                F.ret = t103;
                                goto gm_fret;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srclfnv05vuf0b8, 168, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t104 = gm_l11;
            uint64_t r105; bool o106 = __builtin_add_overflow(t104, ((uint64_t)1ULL), &r105);
            uint64_t t107 = r105;
            gm_l11 = t107;
        }
    }
gm_lb6:;
    gm_t88rcucg1b7uk t108 = gm_l9;
    gm_tkn42u7na3t81 t109;
    GM_ST(uint8_t, (uint8_t *)&t109 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t109 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t109), t108);
    ((uint8_t *)&t109)[4] = 1;
    F.ret = t109;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void * gm_f_x_dmu97o4(void *env, gm_node *cx, gm_node *inst);
