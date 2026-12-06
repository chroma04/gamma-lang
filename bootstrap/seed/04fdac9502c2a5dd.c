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

/* ---- heap (behind the core library's @heap_alloc / @heap_free / @heap_remap) ----- */

/* Returns NULL when out of memory. In debug builds (gm_debug != 0) the block is filled with
 * 0xAA, and gm_heap_free traps on double and invalid frees (it keeps track of live blocks). */
GM_API void *gm_heap_alloc(size_t size, size_t align);
GM_API void gm_heap_free(void *p, size_t size, size_t align, const char *file, uint32_t line, uint32_t col);
/* Moves the block p of `old` bytes to one of `new` bytes with the same contents, without
 * copying where the C library can (realloc); NULL, with p unchanged, where it cannot, and
 * always in debug builds. */
GM_API void *gm_heap_remap(void *p, size_t old, size_t new, size_t align);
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
typedef struct gm_csc7lc6jlkqkuq { uint64_t f0; uint64_t f1; } gm_csc7lc6jlkqkuq;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
_Static_assert(sizeof(gm_csc7lc6jlkqkuq) == 16 && _Alignof(gm_csc7lc6jlkqkuq) == 8 && offsetof(gm_csc7lc6jlkqkuq, f0) == 0 && offsetof(gm_csc7lc6jlkqkuq, f1) == 8, "layout of `Mark`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; gm_tn68el8d14vku v1; gm_tf5srh4mp4b3i v2; uint8_t v3; void * v4; uint32_t v5; } f1; } gm_t76123gfet73g;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; } f1; } gm_t8588ma2cr9d7;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(i: usize, x: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 a[1]; } gm_tpmdr2hmdhsqr;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; uint8_t v1; } f1; } gm_t1ec8br9ddkav;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t76123gfet73g) == 24 && _Alignof(gm_t76123gfet73g) == 8 && offsetof(gm_t76123gfet73g, f0) == 0 && offsetof(gm_t76123gfet73g, f1) == 8, "layout of `Flow`");
_Static_assert(sizeof(gm_t8588ma2cr9d7) == 12 && _Alignof(gm_t8588ma2cr9d7) == 4 && offsetof(gm_t8588ma2cr9d7, f0) == 0 && offsetof(gm_t8588ma2cr9d7, f1) == 4, "layout of `Builtin`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; } f1; } gm_tcfa6l7reoosn;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpmdr2hmdhsqr) == 16 && _Alignof(gm_tpmdr2hmdhsqr) == 8 && offsetof(gm_tpmdr2hmdhsqr, a) == 0, "layout of `[1]string`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_t1ec8br9ddkav) == 32 && _Alignof(gm_t1ec8br9ddkav) == 8 && offsetof(gm_t1ec8br9ddkav, f0) == 0 && offsetof(gm_t1ec8br9ddkav, f1) == 8, "layout of `Flow!bool`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tcfa6l7reoosn) == 32 && _Alignof(gm_tcfa6l7reoosn) == 8 && offsetof(gm_tcfa6l7reoosn, f0) == 0 && offsetof(gm_tcfa6l7reoosn, f1) == 8, "layout of `Flow!()`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
struct gm_fr_copy_from_f7j6p05 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_tq06jtm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_2p7d2kv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fill_abmf5g5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_46el73v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_u64_tgpb2vh {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_htv6093 {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_list_fufbgf7 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mark_kpppm1j {
    gm_frame h;
    gm_t2lqu8jsj511d ret;
};
struct gm_fr_push_rluch9r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rd_word_8flcq6o {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_regrow_bslikk9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_release_jn5kqdi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tmp_8k6u9c9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_truncate_j7f0pmi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unsupported_70vvk1e {
    gm_frame h;
    gm_t76123gfet73g ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_vector_builtin_3fn933h {
    gm_frame h;
    gm_trqfvmjtt4sij l23; /* args */
    gm_trqfvmjtt4sij l51; /* args */
    gm_tcfa6l7reoosn ret;
};
__attribute__((aligned(4))) void gm_f_apply_builtin_41dffti(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t8588ma2cr9d7 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7);
__attribute__((aligned(4))) void gm_f_binop_nrsq3mp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_ts6oqppjh0ba3 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7, gm_b16_8 a8);
__attribute__((aligned(4))) void gm_f_cmp_op_mflafbf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_ts6oqppjh0ba3 a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_convert_is6an2k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t8588ma2cr9d7 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_deinit_tq06jtm(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2p7d2kv(void);
__attribute__((aligned(4))) void gm_f_equal_e5vf82h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_46el73v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_get_uint_bq8c4b7(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_t8588ma2cr9d7 gm_f_lane_scalar_hgnqjfe(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) void gm_f_list_fufbgf7(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_csc7lc6jlkqkuq gm_f_mark_kpppm1j(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rluch9r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_put_uint_cddin99(void * a0, gm_b16_8 a1, unsigned __int128 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bslikk9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_release_jn5kqdi(void * a0, gm_csc7lc6jlkqkuq a1);
__attribute__((aligned(4))) uint64_t gm_f_size_hr4b76n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((noinline)) gm_b16_8 gm_f_tmp_next_dalgo1f(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_trap_qh84l9d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_truncate_j7f0pmi(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_unsupported_70vvk1e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) void gm_f_vector_builtin_3fn933h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t8588ma2cr9d7 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7);
extern const uint8_t gm_s1tv0n9hk7497[58];
extern const uint8_t gm_s4lpfn3di4rp9[66];
extern const uint8_t gm_s5e5797b1jurs[20];
extern const uint8_t gm_scqqkvgm1j3cs[65];
extern const uint8_t gm_slnkfiltk5b43[57];
extern const uint8_t gm_sm94b3smoinpd[60];
extern const uint8_t gm_smsrao7h22muv[61];
extern const uint8_t gm_so6lu2e8ofi9v[69];
extern const uint8_t gm_spnr4ftjbm9m9[61];
extern const uint8_t gm_spqlqjii789ln[57];
extern const uint8_t gm_sqofr58g480ri[39];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src2ah81i3aa8hm[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srcnqtpfma6qe4a[];
extern const char gm_srcns60k96jj1mt[];
extern const char gm_srcpit8mdn0781q[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ssvci9220kuoj[45];
extern const gm_tmpl gm_tplav8bdvvt8rem;
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_copy_from_f7j6p05 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* src */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t4 = ((t2 == t3));
        if (t4) {
        } else {
            gm_b16_8 t5;
            GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sqofr58g480ri));
            GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(38));
            { gm_buf mb = {0}; size_t ml = GM_LD(uintptr_t, ((uint8_t *)&t5) + 8); const uint8_t *mp = GM_LD(void *, ((uint8_t *)&t5)); if (ml == 16 && memcmp(mp, "assertion failed", 16) == 0) gm_buf_push(&mb, mp, ml); else { gm_buf_push(&mb, "assertion failed: ", 18); gm_buf_push(&mb, mp, ml); } gm_trap_bytes(mb.data, mb.len, gm_srcc24pnihhgkug, 24, 5); }
        }
    }
    gm_b16_8 t6 = gm_l0;
    gm_b16_8 t7 = gm_l1;
    if (GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t6)), GM_LD(void *, ((uint8_t *)&t7)), GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) * 1);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_deinit_tq06jtm(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_tq06jtm F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)16ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 166, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))GM_PTR_UNTAG(t18))(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_2p7d2kv();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2p7d2kv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_2p7d2kv F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_src2ah81i3aa8hm, 697, 10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fill_abmf5g5 F;
    gm_b16_8 gm_l0; /* s */
    uint8_t gm_l1; /* x */
    void * gm_l2; /* p */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = GM_LD(void *, ((uint8_t *)&gm_l0));
    gm_l2 = t7;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l3 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l4;
            uint64_t t10 = gm_l3;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t12 = gm_l4;
                        gm_l5 = t12;
                        void * t13 = gm_l2;
                        uint64_t t14 = gm_l5;
                        uint8_t t15 = gm_l1;
                        GM_ST(uint8_t, (((uint8_t *)t13) + (uintptr_t)t14 * 1), t15);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcc24pnihhgkug, 18, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t16 = gm_l4;
            uint64_t r17; bool o18 = __builtin_add_overflow(t16, ((uint64_t)1ULL), &r17);
            uint64_t t19 = r17;
            gm_l4 = t19;
        }
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_46el73v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_46el73v F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slnkfiltk5b43));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(56));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplav8bdvvt8rem), t3);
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
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_u64_tgpb2vh F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = (t2 <= ((uint64_t)8ULL));
    if (t3) {
        void * t4 = gm_l0;
        gm_b16_8 t5 = gm_l1;
        uint64_t t6 = gm_f_rd_word_8flcq6o(t4, t5);
        gm_l2 = t6;
    } else {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l1;
        unsigned __int128 t9 = gm_f_get_uint_bq8c4b7(t7, t8);
        uint64_t t10 = (uint64_t)t9;
        gm_l2 = t10;
    }
    uint64_t t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_htv6093 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&(*(gm_t53at80pfdus3 *)gm_out), t4, GM_CONV(gm_csguankko4lmhd, t5));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_jcnt4hm F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 151, 54);
    memmove(gm_out, (((uint8_t *)t3) + (uintptr_t)t5 * 56), 56);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_fufbgf7(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fufbgf7 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_2p7d2kv();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_csc7lc6jlkqkuq gm_f_mark_kpppm1j(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mark_kpppm1j F;
    void * gm_l0; /* m */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 360) + 40));
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 360) + 48));
    gm_t2lqu8jsj511d t6;
    GM_ST(uint64_t, ((uint8_t *)&t6 + 0), t3);
    GM_ST(uint64_t, ((uint8_t *)&t6 + 8), t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csc7lc6jlkqkuq, F.ret);
gm_fprop:
    return GM_CONV(gm_csc7lc6jlkqkuq, F.ret);
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rluch9r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_rluch9r F;
    void * gm_l0; /* l */
    gm_b16_8 gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_2p7d2kv();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_bslikk9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_b16_8 t15 = gm_l1;
    GM_ST(gm_b16_8, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
    uint64_t t22 = r20;
    uint64_t t23 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t24;
    GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
    GM_ST(gm_b16_8, ((uint8_t *)t16), t24);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_rd_word_8flcq6o F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 89));
    if (t3) {
        uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t5 = ((t4 == ((uint64_t)8ULL)));
        if (t5) {
            void * t6 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t7, gm_srcnqtpfma6qe4a, 329, 36);
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t6) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t9 = (uint64_t)t8;
            void * t10 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t11, gm_srcnqtpfma6qe4a, 329, 49);
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t10) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t13 = (uint64_t)t12;
            unsigned __int128 n14 = (unsigned __int128)((uint64_t)8ULL);
            if (n14 >= 64) gm_trap_shift((uint64_t)n14, "u64", gm_srcnqtpfma6qe4a, 329, 45);
            uint64_t r15 = (uint64_t)((uint64_t)t13 << (int)n14);
            bool o16 = (uint64_t)(r15 >> (int)n14) != t13;
            if (o16) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 329, 45);
            uint64_t t17 = r15;
            uint64_t t18 = (uint64_t)(t9 | t17);
            void * t19 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t20, gm_srcnqtpfma6qe4a, 329, 68);
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t19) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint64_t t22 = (uint64_t)t21;
            unsigned __int128 n23 = (unsigned __int128)((uint64_t)16ULL);
            if (n23 >= 64) gm_trap_shift((uint64_t)n23, "u64", gm_srcnqtpfma6qe4a, 329, 64);
            uint64_t r24 = (uint64_t)((uint64_t)t22 << (int)n23);
            bool o25 = (uint64_t)(r24 >> (int)n23) != t22;
            if (o25) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 329, 64);
            uint64_t t26 = r24;
            uint64_t t27 = (uint64_t)(t18 | t26);
            void * t28 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t29, gm_srcnqtpfma6qe4a, 329, 88);
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t28) + (uintptr_t)((uint64_t)3ULL) * 1));
            uint64_t t31 = (uint64_t)t30;
            unsigned __int128 n32 = (unsigned __int128)((uint64_t)24ULL);
            if (n32 >= 64) gm_trap_shift((uint64_t)n32, "u64", gm_srcnqtpfma6qe4a, 329, 84);
            uint64_t r33 = (uint64_t)((uint64_t)t31 << (int)n32);
            bool o34 = (uint64_t)(r33 >> (int)n32) != t31;
            if (o34) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 329, 84);
            uint64_t t35 = r33;
            uint64_t t36 = (uint64_t)(t27 | t35);
            void * t37 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t38, gm_srcnqtpfma6qe4a, 329, 108);
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t37) + (uintptr_t)((uint64_t)4ULL) * 1));
            uint64_t t40 = (uint64_t)t39;
            unsigned __int128 n41 = (unsigned __int128)((uint64_t)32ULL);
            if (n41 >= 64) gm_trap_shift((uint64_t)n41, "u64", gm_srcnqtpfma6qe4a, 329, 104);
            uint64_t r42 = (uint64_t)((uint64_t)t40 << (int)n41);
            bool o43 = (uint64_t)(r42 >> (int)n41) != t40;
            if (o43) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 329, 104);
            uint64_t t44 = r42;
            uint64_t t45 = (uint64_t)(t36 | t44);
            void * t46 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t47, gm_srcnqtpfma6qe4a, 329, 128);
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)t46) + (uintptr_t)((uint64_t)5ULL) * 1));
            uint64_t t49 = (uint64_t)t48;
            unsigned __int128 n50 = (unsigned __int128)((uint64_t)40ULL);
            if (n50 >= 64) gm_trap_shift((uint64_t)n50, "u64", gm_srcnqtpfma6qe4a, 329, 124);
            uint64_t r51 = (uint64_t)((uint64_t)t49 << (int)n50);
            bool o52 = (uint64_t)(r51 >> (int)n50) != t49;
            if (o52) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 329, 124);
            uint64_t t53 = r51;
            uint64_t t54 = (uint64_t)(t45 | t53);
            void * t55 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)6ULL) >= (uintptr_t)(t56)) gm_trap_index((uintptr_t)((uint64_t)6ULL), t56, gm_srcnqtpfma6qe4a, 329, 148);
            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)t55) + (uintptr_t)((uint64_t)6ULL) * 1));
            uint64_t t58 = (uint64_t)t57;
            unsigned __int128 n59 = (unsigned __int128)((uint64_t)48ULL);
            if (n59 >= 64) gm_trap_shift((uint64_t)n59, "u64", gm_srcnqtpfma6qe4a, 329, 144);
            uint64_t r60 = (uint64_t)((uint64_t)t58 << (int)n59);
            bool o61 = (uint64_t)(r60 >> (int)n59) != t58;
            if (o61) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 329, 144);
            uint64_t t62 = r60;
            uint64_t t63 = (uint64_t)(t54 | t62);
            void * t64 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)7ULL) >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)((uint64_t)7ULL), t65, gm_srcnqtpfma6qe4a, 329, 168);
            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)t64) + (uintptr_t)((uint64_t)7ULL) * 1));
            uint64_t t67 = (uint64_t)t66;
            unsigned __int128 n68 = (unsigned __int128)((uint64_t)56ULL);
            if (n68 >= 64) gm_trap_shift((uint64_t)n68, "u64", gm_srcnqtpfma6qe4a, 329, 164);
            uint64_t r69 = (uint64_t)((uint64_t)t67 << (int)n68);
            bool o70 = (uint64_t)(r69 >> (int)n68) != t67;
            if (o70) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 329, 164);
            uint64_t t71 = r69;
            uint64_t t72 = (uint64_t)(t63 | t71);
            F.ret = t72;
            goto gm_fret;
        }
        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t74 = ((t73 == ((uint64_t)4ULL)));
        if (t74) {
            void * t75 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t76, gm_srcnqtpfma6qe4a, 330, 36);
            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t75) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t78 = (uint64_t)t77;
            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t80, gm_srcnqtpfma6qe4a, 330, 49);
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t79) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t82 = (uint64_t)t81;
            unsigned __int128 n83 = (unsigned __int128)((uint64_t)8ULL);
            if (n83 >= 64) gm_trap_shift((uint64_t)n83, "u64", gm_srcnqtpfma6qe4a, 330, 45);
            uint64_t r84 = (uint64_t)((uint64_t)t82 << (int)n83);
            bool o85 = (uint64_t)(r84 >> (int)n83) != t82;
            if (o85) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 330, 45);
            uint64_t t86 = r84;
            uint64_t t87 = (uint64_t)(t78 | t86);
            void * t88 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t89)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t89, gm_srcnqtpfma6qe4a, 330, 68);
            uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t88) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint64_t t91 = (uint64_t)t90;
            unsigned __int128 n92 = (unsigned __int128)((uint64_t)16ULL);
            if (n92 >= 64) gm_trap_shift((uint64_t)n92, "u64", gm_srcnqtpfma6qe4a, 330, 64);
            uint64_t r93 = (uint64_t)((uint64_t)t91 << (int)n92);
            bool o94 = (uint64_t)(r93 >> (int)n92) != t91;
            if (o94) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 330, 64);
            uint64_t t95 = r93;
            uint64_t t96 = (uint64_t)(t87 | t95);
            void * t97 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t98)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t98, gm_srcnqtpfma6qe4a, 330, 88);
            uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)t97) + (uintptr_t)((uint64_t)3ULL) * 1));
            uint64_t t100 = (uint64_t)t99;
            unsigned __int128 n101 = (unsigned __int128)((uint64_t)24ULL);
            if (n101 >= 64) gm_trap_shift((uint64_t)n101, "u64", gm_srcnqtpfma6qe4a, 330, 84);
            uint64_t r102 = (uint64_t)((uint64_t)t100 << (int)n101);
            bool o103 = (uint64_t)(r102 >> (int)n101) != t100;
            if (o103) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 330, 84);
            uint64_t t104 = r102;
            uint64_t t105 = (uint64_t)(t96 | t104);
            F.ret = t105;
            goto gm_fret;
        }
        uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t107 = ((t106 == ((uint64_t)1ULL)));
        if (t107) {
            void * t108 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t109, gm_srcnqtpfma6qe4a, 331, 36);
            uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)t108) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t111 = (uint64_t)t110;
            F.ret = t111;
            goto gm_fret;
        }
        uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t113 = ((t112 == ((uint64_t)2ULL)));
        if (t113) {
            void * t114 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t115, gm_srcnqtpfma6qe4a, 332, 36);
            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)t114) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t117 = (uint64_t)t116;
            void * t118 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t119)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t119, gm_srcnqtpfma6qe4a, 332, 49);
            uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)t118) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t121 = (uint64_t)t120;
            unsigned __int128 n122 = (unsigned __int128)((uint64_t)8ULL);
            if (n122 >= 64) gm_trap_shift((uint64_t)n122, "u64", gm_srcnqtpfma6qe4a, 332, 45);
            uint64_t r123 = (uint64_t)((uint64_t)t121 << (int)n122);
            bool o124 = (uint64_t)(r123 >> (int)n122) != t121;
            if (o124) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 332, 45);
            uint64_t t125 = r123;
            uint64_t t126 = (uint64_t)(t117 | t125);
            F.ret = t126;
            goto gm_fret;
        }
    }
    void * t127 = gm_l0;
    gm_b16_8 t128 = gm_l1;
    unsigned __int128 t129 = gm_f_get_uint_bq8c4b7(t127, t128);
    uint64_t t130 = (uint64_t)t129;
    F.ret = t130;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bslikk9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_bslikk9 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    gm_b16_8 gm_l2; /* tail */
    GM_STACK_CHECK(&F, 80u);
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)8ULL));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_release_jn5kqdi(void * a0, gm_csc7lc6jlkqkuq a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_release_jn5kqdi F;
    void * gm_l0; /* m */
    gm_t2lqu8jsj511d gm_l1; /* mk */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t2lqu8jsj511d, a1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    GM_ST(uint64_t, ((((uint8_t *)t2) + 360) + 40), t3);
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    GM_ST(uint64_t, ((((uint8_t *)t4) + 360) + 48), t5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_tmp_8k6u9c9 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* n */
    void * gm_l2; /* sc */
    gm_b16_8 gm_l3; /* chunk */
    uint64_t gm_l4; /* base */
    uint64_t gm_l5; /* top */
    uint64_t gm_l6; /* size */
    gm_b16_8 gm_l7; /* b */
    GM_STACK_CHECK(&F, 524u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 360);
    gm_l2 = t3;
    void * t4 = gm_l2;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t4) + 8));
    void * t7 = gm_l2;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 40));
    if ((uintptr_t)t8 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t8, t6, gm_srcpit8mdn0781q, 394, 14);
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t5) + (uintptr_t)t8 * 16));
    gm_l3 = t9;
    void * t10 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t11 = (uintptr_t)t10;
    gm_l4 = t11;
    uint64_t t12 = gm_l4;
    void * t13 = gm_l2;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 48));
    uint64_t r15; bool o16 = __builtin_add_overflow(t12, t14, &r15);
    if (o16) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 398, 14);
    uint64_t t17 = r15;
    uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)7ULL), &r18);
    if (o19) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 398, 14);
    uint64_t t20 = r18;
    uint64_t t21 = gm_f_us_cuv01fp(((uint64_t)7ULL));
    uint64_t t22 = (uint64_t)~t21;
    uint64_t t23 = (uint64_t)(t20 & t22);
    uint64_t t24 = gm_l4;
    uint64_t r25; bool o26 = __builtin_sub_overflow(t23, t24, &r25);
    if (o26) gm_trap("integer overflow in `-`", gm_srcpit8mdn0781q, 398, 12);
    uint64_t t27 = r25;
    gm_l5 = t27;
    uint64_t t28 = gm_l1;
    uint64_t t29 = gm_f_us_cuv01fp(t28);
    gm_l6 = t29;
    uint64_t t30 = gm_l1;
    uint8_t t31 = ((t30 == ((uint64_t)0ULL)));
    if (t31) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint64_t t32 = gm_l5;
        uint64_t t33 = gm_l6;
        uint64_t r34; bool o35 = __builtin_add_overflow(t32, t33, &r34);
        if (o35) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 400, 18);
        uint64_t t36 = r34;
        uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t38 = (t36 > t37);
        gm_l8 = t38;
    }
    uint8_t t39 = gm_l8;
    if (t39) {
        void * t40 = gm_l0;
        uint64_t t41 = gm_l1;
        gm_b16_8 t42 = gm_f_tmp_next_dalgo1f((void *)NULL, cx, NULL, t40, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t42;
        goto gm_fret;
    }
    void * t43 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t45 = gm_l5;
    uint64_t t46 = gm_l5;
    uint64_t t47 = gm_l6;
    uint64_t r48; bool o49 = __builtin_add_overflow(t46, t47, &r48);
    if (o49) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 401, 21);
    uint64_t t50 = r48;
    uint64_t t51 = (uintptr_t)t45;
    uint64_t t52 = (uintptr_t)t50;
    if (t51 > t52 || t52 > (uintptr_t)t44) gm_trap_slice(t51, t52, t44, gm_srcpit8mdn0781q, 401, 10);
    uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)t45;
    gm_b16_8 t54;
    GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t43 + (uintptr_t)t45 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
    gm_l7 = t54;
    void * t55 = gm_l2;
    uint64_t t56 = gm_l5;
    uint64_t t57 = gm_l6;
    uint64_t r58; bool o59 = __builtin_add_overflow(t56, t57, &r58);
    if (o59) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 402, 14);
    uint64_t t60 = r58;
    GM_ST(uint64_t, (((uint8_t *)t55) + 48), t60);
    gm_b16_8 t61 = gm_l7;
    gm_f_fill_abmf5g5(t61, ((uint8_t)0ULL));
    gm_b16_8 t62 = gm_l7;
    F.ret = t62;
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
inline __attribute__((aligned(4))) void gm_f_truncate_j7f0pmi(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_j7f0pmi F;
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
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 144, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 16)));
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
inline __attribute__((aligned(4))) void gm_f_unsupported_70vvk1e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_unsupported_70vvk1e F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_tnpifv20irnph t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
    gm_b16_8 t6 = gm_f_format_46el73v((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_f_trap_qh84l9d((void *)&(*(gm_t76123gfet73g *)gm_out), (void *)NULL, cx, NULL, t2, t3, t7);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_us_cuv01fp F;
    uint64_t gm_l0; /* x */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_vector_builtin_3fn933h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t8588ma2cr9d7 a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7) {
    struct gm_fr_vector_builtin_3fn933h F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t8588ma2cr9d7 gm_l2; /* op */
    gm_t88rcucg1b7uk gm_l3; /* res_ty */
    gm_t88rcucg1b7uk gm_l4; /* t0 */
    gm_t88rcucg1b7uk gm_l5; /* t1 */
    gm_b16_8 gm_l6; /* v */
    gm_b16_8 gm_l7; /* dst */
    uint64_t gm_l8; /* n */
    gm_t88rcucg1b7uk gm_l9; /* lane */
    uint64_t gm_l10; /* sz */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* i */
    gm_b16_8 gm_l14; /* x */
    gm_b16_8 gm_l15; /* y */
    uint8_t gm_l16; /* r */
    uint64_t gm_l17; /* n */
    gm_t88rcucg1b7uk gm_l18; /* lane */
    uint64_t gm_l19; /* sz */
    gm_t2lqu8jsj511d gm_l20; /* mk */
    gm_b16_8 gm_l21; /* acc */
    gm_b16_8 gm_l22; /* next */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* i */
    gm_b16_8 gm_l27; /* x */
    gm_t8588ma2cr9d7 gm_l28; /* scalar */
    uint8_t gm_l29; /* r */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint8_t gm_l32; /* x */
    uint8_t gm_l33; /* r */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint8_t gm_l36; /* x */
    uint64_t gm_l37; /* c */
    gm_b16_8 gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    uint8_t gm_l40; /* x */
    uint64_t gm_l41; /* n */
    gm_t88rcucg1b7uk gm_l42; /* lane */
    uint64_t gm_l43; /* sz */
    uint64_t gm_l44; /* <tmp> */
    uint64_t gm_l45; /* <tmp> */
    uint64_t gm_l46; /* i */
    uint64_t gm_l47; /* n */
    gm_t88rcucg1b7uk gm_l48; /* lane */
    uint64_t gm_l49; /* sz */
    gm_t8588ma2cr9d7 gm_l50; /* scalar */
    uint64_t gm_l52; /* <tmp> */
    uint64_t gm_l53; /* <tmp> */
    uint64_t gm_l54; /* i */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    gm_b16_8 gm_l57; /* x */
    uint64_t gm_l58; /* n */
    gm_t88rcucg1b7uk gm_l59; /* from */
    gm_t88rcucg1b7uk gm_l60; /* to */
    uint64_t gm_l61; /* fsz */
    uint64_t gm_l62; /* tsz */
    gm_t8588ma2cr9d7 gm_l63; /* how */
    uint64_t gm_l64; /* <tmp> */
    uint64_t gm_l65; /* <tmp> */
    uint64_t gm_l66; /* i */
    gm_t9qkh0rsooc8d gm_l67; /* lop */
    uint64_t gm_l68; /* n */
    gm_t88rcucg1b7uk gm_l69; /* from */
    gm_t88rcucg1b7uk gm_l70; /* to */
    uint64_t gm_l71; /* fsz */
    uint64_t gm_l72; /* tsz */
    gm_t8588ma2cr9d7 gm_l73; /* scalar */
    uint64_t gm_l74; /* <tmp> */
    uint64_t gm_l75; /* <tmp> */
    uint64_t gm_l76; /* i */
    gm_b16_8 gm_l77; /* x */
    gm_b16_8 gm_l78; /* d */
    gm_tpmdr2hmdhsqr gm_l79; /* args */
    uint8_t gm_l80; /* nv */
    uint64_t gm_l81; /* n */
    gm_t88rcucg1b7uk gm_l82; /* lane */
    uint64_t gm_l83; /* sz */
    uint64_t gm_l84; /* ops */
    uint64_t gm_l85; /* <tmp> */
    uint64_t gm_l86; /* <tmp> */
    uint64_t gm_l87; /* j */
    uint64_t gm_l88; /* k */
    gm_b16_8 gm_l89; /* src */
    uint64_t gm_l90; /* r */
    uint64_t gm_l91; /* <tmp> */
    uint64_t gm_l92; /* <tmp> */
    uint64_t gm_l93; /* i */
    uint64_t gm_l94; /* k */
    GM_STACK_CHECK(&F, 7796u);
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
    gm_l7 = a7;
    gm_t53at80pfdus3 gm_l95;
    gm_t1ec8br9ddkav gm_l96;
    gm_t1ec8br9ddkav gm_l97;
    gm_t1ec8br9ddkav gm_l98;
    gm_t1ec8br9ddkav gm_l99;
    gm_t1ec8br9ddkav gm_l100;
    gm_t1ec8br9ddkav gm_l101;
    uint8_t gm_l102;
    gm_t53at80pfdus3 gm_l103;
    gm_tcfa6l7reoosn gm_l104;
    gm_tcfa6l7reoosn gm_l105;
    uint8_t gm_l106;
    uint8_t gm_l107;
    gm_t53at80pfdus3 gm_l108;
    gm_t53at80pfdus3 gm_l109;
    gm_tcfa6l7reoosn gm_l110;
    gm_t53at80pfdus3 gm_l111;
    gm_t53at80pfdus3 gm_l112;
    uint8_t gm_l113;
    gm_t53at80pfdus3 gm_l114;
    gm_tcfa6l7reoosn gm_l115;
    gm_t53at80pfdus3 gm_l116;
    gm_t53at80pfdus3 gm_l117;
    gm_tcfa6l7reoosn gm_l118;
    gm_tcfa6l7reoosn gm_l119;
    gm_t53at80pfdus3 gm_l120;
    uint8_t gm_l121;
    {
        {
            {
                {
                    {
                        {
                            uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t126 = (uint8_t)(t125 == ((uint8_t)41ULL));
                            if (!t126) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t127 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t128 = (uint8_t)(t127 == ((uint8_t)42ULL));
                            if (!t128) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t130 = (uint8_t)(t129 == ((uint8_t)43ULL));
                            if (!t130) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        {
                            uint8_t t131 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t132 = (uint8_t)(t131 == ((uint8_t)44ULL));
                            if (!t132) {
                                goto gm_lb7;
                            }
                            goto gm_lb3;
                        }
gm_lb7:;
                        {
                            uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t134 = (uint8_t)(t133 == ((uint8_t)45ULL));
                            if (!t134) {
                                goto gm_lb8;
                            }
                            goto gm_lb3;
                        }
gm_lb8:;
                        {
                            uint8_t t135 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t136 = (uint8_t)(t135 == ((uint8_t)46ULL));
                            if (!t136) {
                                goto gm_lb9;
                            }
                            goto gm_lb3;
                        }
gm_lb9:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    {
                        {
                            void * t137 = gm_l0;
                            gm_t88rcucg1b7uk t138 = gm_l4;
                            gm_f_kind_htv6093((void *)&gm_l95, t137, GM_CONV(gm_csguankko4lmhd, t138));
                            uint8_t t139 = GM_LD(uint8_t, (((uint8_t *)&gm_l95) + 0));
                            uint8_t t140 = (uint8_t)(t139 == ((uint8_t)11ULL));
                            if (!t140) {
                                goto gm_lb11;
                            }
                            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l95) + 8));
                            gm_l8 = t141;
                            gm_t88rcucg1b7uk t142 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l95) + 8) + 8));
                            gm_l9 = t142;
                            void * t143 = gm_l0;
                            gm_t88rcucg1b7uk t144 = gm_l9;
                            uint64_t t145 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t143, t144);
                            if (gm_unw.kind) {
                                goto gm_ll124;
                            }
                            uint64_t t146 = gm_f_us_cuv01fp(t145);
                            gm_l10 = t146;
                            gm_l12 = ((uint64_t)0ULL);
                            uint64_t t147 = gm_l8;
                            uint64_t t148 = gm_f_us_cuv01fp(t147);
                            gm_l11 = t148;
                            {
                                for (;;) {
                                    uint64_t t149 = gm_l12;
                                    uint64_t t150 = gm_l11;
                                    uint8_t t151 = (t149 < t150);
                                    if (!t151) {
                                        goto gm_lb12;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t152 = gm_l12;
                                                gm_l13 = t152;
                                                void * t153 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                uint64_t t154 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t154)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t154, gm_srcns60k96jj1mt, 12, 22);
                                                void * t155 = GM_LD(void *, (((uint8_t *)t153) + (uintptr_t)((uint64_t)0ULL) * 16));
                                                uint64_t t156 = GM_LD(uint64_t, ((((uint8_t *)t153) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                                uint64_t t157 = gm_l13;
                                                uint64_t t158 = gm_l10;
                                                uint64_t r159; bool o160 = __builtin_mul_overflow(t157, t158, &r159);
                                                if (o160) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 12, 27);
                                                uint64_t t161 = r159;
                                                uint64_t t162 = gm_l13;
                                                uint64_t r163; bool o164 = __builtin_add_overflow(t162, ((uint64_t)1ULL), &r163);
                                                if (o164) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 12, 36);
                                                uint64_t t165 = r163;
                                                uint64_t t166 = gm_l10;
                                                uint64_t r167; bool o168 = __builtin_mul_overflow(t165, t166, &r167);
                                                if (o168) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 12, 35);
                                                uint64_t t169 = r167;
                                                uint64_t t170 = (uintptr_t)t161;
                                                uint64_t t171 = (uintptr_t)t169;
                                                if (t170 > t171 || t171 > (uintptr_t)t156) gm_trap_slice(t170, t171, t156, gm_srcns60k96jj1mt, 12, 22);
                                                uint64_t t172 = ((uintptr_t)t169) - (uintptr_t)t161;
                                                gm_b16_8 t173;
                                                GM_ST(void *, (uint8_t *)&t173, (void *)(((uint8_t *)t155 + (uintptr_t)t161 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t173 + 8, (uintptr_t)(t172));
                                                gm_l14 = t173;
                                                void * t174 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                uint64_t t175 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t175, gm_srcns60k96jj1mt, 13, 22);
                                                void * t176 = GM_LD(void *, (((uint8_t *)t174) + (uintptr_t)((uint64_t)1ULL) * 16));
                                                uint64_t t177 = GM_LD(uint64_t, ((((uint8_t *)t174) + (uintptr_t)((uint64_t)1ULL) * 16) + 8));
                                                uint64_t t178 = gm_l13;
                                                uint64_t t179 = gm_l10;
                                                uint64_t r180; bool o181 = __builtin_mul_overflow(t178, t179, &r180);
                                                if (o181) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 13, 27);
                                                uint64_t t182 = r180;
                                                uint64_t t183 = gm_l13;
                                                uint64_t r184; bool o185 = __builtin_add_overflow(t183, ((uint64_t)1ULL), &r184);
                                                if (o185) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 13, 36);
                                                uint64_t t186 = r184;
                                                uint64_t t187 = gm_l10;
                                                uint64_t r188; bool o189 = __builtin_mul_overflow(t186, t187, &r188);
                                                if (o189) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 13, 35);
                                                uint64_t t190 = r188;
                                                uint64_t t191 = (uintptr_t)t182;
                                                uint64_t t192 = (uintptr_t)t190;
                                                if (t191 > t192 || t192 > (uintptr_t)t177) gm_trap_slice(t191, t192, t177, gm_srcns60k96jj1mt, 13, 22);
                                                uint64_t t193 = ((uintptr_t)t190) - (uintptr_t)t182;
                                                gm_b16_8 t194;
                                                GM_ST(void *, (uint8_t *)&t194, (void *)(((uint8_t *)t176 + (uintptr_t)t182 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t194 + 8, (uintptr_t)(t193));
                                                gm_l15 = t194;
                                                {
                                                    {
                                                        uint8_t t195 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                        uint8_t t196 = (uint8_t)(t195 == ((uint8_t)41ULL));
                                                        if (!t196) {
                                                            goto gm_lb18;
                                                        }
                                                        void * t197 = gm_l0;
                                                        gm_tl874t2atnlh3 t198 = gm_l1;
                                                        gm_t88rcucg1b7uk t199 = gm_l9;
                                                        gm_b16_8 t200 = gm_l14;
                                                        gm_b16_8 t201 = gm_l15;
                                                        gm_f_equal_e5vf82h((void *)&gm_l96, (void *)NULL, cx, NULL, t197, t198, t199, t200, t201);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll124;
                                                        }
                                                        uint8_t t202 = (uint8_t)!((((uint8_t *)&gm_l96))[0] != 0);
                                                        if (t202) {
                                                        } else {
                                                            gm_t76123gfet73g t203 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l96) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t203);
                                                            goto gm_fdone;
                                                        }
                                                        uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)&gm_l96) + 8));
                                                        gm_l16 = t204;
                                                        goto gm_lb17;
                                                    }
gm_lb18:;
                                                    {
                                                        uint8_t t205 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                        uint8_t t206 = (uint8_t)(t205 == ((uint8_t)42ULL));
                                                        if (!t206) {
                                                            goto gm_lb19;
                                                        }
                                                        void * t207 = gm_l0;
                                                        gm_tl874t2atnlh3 t208 = gm_l1;
                                                        gm_t88rcucg1b7uk t209 = gm_l9;
                                                        gm_b16_8 t210 = gm_l14;
                                                        gm_b16_8 t211 = gm_l15;
                                                        gm_f_equal_e5vf82h((void *)&gm_l97, (void *)NULL, cx, NULL, t207, t208, t209, t210, t211);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll124;
                                                        }
                                                        uint8_t t212 = (uint8_t)!((((uint8_t *)&gm_l97))[0] != 0);
                                                        if (t212) {
                                                        } else {
                                                            gm_t76123gfet73g t213 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l97) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t213);
                                                            goto gm_fdone;
                                                        }
                                                        uint8_t t214 = GM_LD(uint8_t, (((uint8_t *)&gm_l97) + 8));
                                                        uint8_t t215 = (uint8_t)!t214;
                                                        gm_l16 = t215;
                                                        goto gm_lb17;
                                                    }
gm_lb19:;
                                                    {
                                                        uint8_t t216 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                        uint8_t t217 = (uint8_t)(t216 == ((uint8_t)43ULL));
                                                        if (!t217) {
                                                            goto gm_lb20;
                                                        }
                                                        void * t218 = gm_l0;
                                                        gm_tl874t2atnlh3 t219 = gm_l1;
                                                        gm_t88rcucg1b7uk t220 = gm_l9;
                                                        gm_b16_8 t221 = gm_l14;
                                                        gm_b16_8 t222 = gm_l15;
                                                        gm_ts6oqppjh0ba3 t223;
                                                        GM_ST(uint8_t, (uint8_t *)&t223 + 1, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t223 + 0), ((uint8_t)10ULL));
                                                        gm_f_cmp_op_mflafbf((void *)&gm_l98, (void *)NULL, cx, NULL, t218, t219, t223, t220, t221, t222);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll124;
                                                        }
                                                        uint8_t t224 = (uint8_t)!((((uint8_t *)&gm_l98))[0] != 0);
                                                        if (t224) {
                                                        } else {
                                                            gm_t76123gfet73g t225 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l98) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t225);
                                                            goto gm_fdone;
                                                        }
                                                        uint8_t t226 = GM_LD(uint8_t, (((uint8_t *)&gm_l98) + 8));
                                                        gm_l16 = t226;
                                                        goto gm_lb17;
                                                    }
gm_lb20:;
                                                    {
                                                        uint8_t t227 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                        uint8_t t228 = (uint8_t)(t227 == ((uint8_t)44ULL));
                                                        if (!t228) {
                                                            goto gm_lb21;
                                                        }
                                                        void * t229 = gm_l0;
                                                        gm_tl874t2atnlh3 t230 = gm_l1;
                                                        gm_t88rcucg1b7uk t231 = gm_l9;
                                                        gm_b16_8 t232 = gm_l14;
                                                        gm_b16_8 t233 = gm_l15;
                                                        gm_ts6oqppjh0ba3 t234;
                                                        GM_ST(uint8_t, (uint8_t *)&t234 + 1, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t234 + 0), ((uint8_t)11ULL));
                                                        gm_f_cmp_op_mflafbf((void *)&gm_l99, (void *)NULL, cx, NULL, t229, t230, t234, t231, t232, t233);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll124;
                                                        }
                                                        uint8_t t235 = (uint8_t)!((((uint8_t *)&gm_l99))[0] != 0);
                                                        if (t235) {
                                                        } else {
                                                            gm_t76123gfet73g t236 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l99) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t236);
                                                            goto gm_fdone;
                                                        }
                                                        uint8_t t237 = GM_LD(uint8_t, (((uint8_t *)&gm_l99) + 8));
                                                        gm_l16 = t237;
                                                        goto gm_lb17;
                                                    }
gm_lb21:;
                                                    {
                                                        uint8_t t238 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                        uint8_t t239 = (uint8_t)(t238 == ((uint8_t)45ULL));
                                                        if (!t239) {
                                                            goto gm_lb22;
                                                        }
                                                        void * t240 = gm_l0;
                                                        gm_tl874t2atnlh3 t241 = gm_l1;
                                                        gm_t88rcucg1b7uk t242 = gm_l9;
                                                        gm_b16_8 t243 = gm_l14;
                                                        gm_b16_8 t244 = gm_l15;
                                                        gm_ts6oqppjh0ba3 t245;
                                                        GM_ST(uint8_t, (uint8_t *)&t245 + 1, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t245 + 0), ((uint8_t)12ULL));
                                                        gm_f_cmp_op_mflafbf((void *)&gm_l100, (void *)NULL, cx, NULL, t240, t241, t245, t242, t243, t244);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll124;
                                                        }
                                                        uint8_t t246 = (uint8_t)!((((uint8_t *)&gm_l100))[0] != 0);
                                                        if (t246) {
                                                        } else {
                                                            gm_t76123gfet73g t247 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l100) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t247);
                                                            goto gm_fdone;
                                                        }
                                                        uint8_t t248 = GM_LD(uint8_t, (((uint8_t *)&gm_l100) + 8));
                                                        gm_l16 = t248;
                                                        goto gm_lb17;
                                                    }
gm_lb22:;
                                                    {
                                                        void * t249 = gm_l0;
                                                        gm_tl874t2atnlh3 t250 = gm_l1;
                                                        gm_t88rcucg1b7uk t251 = gm_l9;
                                                        gm_b16_8 t252 = gm_l14;
                                                        gm_b16_8 t253 = gm_l15;
                                                        gm_ts6oqppjh0ba3 t254;
                                                        GM_ST(uint8_t, (uint8_t *)&t254 + 1, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t254 + 0), ((uint8_t)13ULL));
                                                        gm_f_cmp_op_mflafbf((void *)&gm_l101, (void *)NULL, cx, NULL, t249, t250, t254, t251, t252, t253);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll124;
                                                        }
                                                        uint8_t t255 = (uint8_t)!((((uint8_t *)&gm_l101))[0] != 0);
                                                        if (t255) {
                                                        } else {
                                                            gm_t76123gfet73g t256 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l101) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t256);
                                                            goto gm_fdone;
                                                        }
                                                        uint8_t t257 = GM_LD(uint8_t, (((uint8_t *)&gm_l101) + 8));
                                                        gm_l16 = t257;
                                                        goto gm_lb17;
                                                    }
gm_lb23:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 14, 22);
                                                }
gm_lb17:;
                                                void * t258 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                uint64_t t260 = gm_l13;
                                                if ((uintptr_t)t260 >= (uintptr_t)(t259)) gm_trap_index((uintptr_t)t260, t259, gm_srcns60k96jj1mt, 22, 17);
                                                uint8_t t261 = gm_l16;
                                                if (t261) {
                                                    gm_l102 = ((uint8_t)1ULL);
                                                } else {
                                                    gm_l102 = ((uint8_t)0ULL);
                                                }
                                                uint8_t t262 = gm_l102;
                                                GM_ST(uint8_t, (((uint8_t *)t258) + (uintptr_t)t260 * 1), t262);
                                                goto gm_lb15;
                                            }
gm_lb16:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 11, 13);
                                        }
gm_lb15:;
                                    }
gm_lb14:;
                                    uint64_t t263 = gm_l12;
                                    uint64_t r264; bool o265 = __builtin_add_overflow(t263, ((uint64_t)1ULL), &r264);
                                    uint64_t t266 = r264;
                                    gm_l12 = t266;
                                }
                            }
gm_lb12:;
                            goto gm_lb10;
                        }
gm_lb11:;
                        {
                            void * t267 = gm_l0;
                            gm_tl874t2atnlh3 t268 = gm_l1;
                            gm_b16_8 t269;
                            GM_ST(void *, (uint8_t *)&t269, (void *)(gm_s4lpfn3di4rp9));
                            GM_ST(uintptr_t, (uint8_t *)&t269 + 8, (uintptr_t)(65));
                            gm_t76123gfet73g t270;
                            gm_f_trap_qh84l9d((void *)&t270, (void *)NULL, cx, NULL, t267, t268, t269);
                            if (gm_unw.kind) {
                                goto gm_ll124;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t270);
                            goto gm_fdone;
                        }
                    }
gm_lb10:;
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    {
                        {
                            uint8_t t272 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t273 = (uint8_t)(t272 == ((uint8_t)47ULL));
                            if (!t273) {
                                goto gm_lb26;
                            }
                            goto gm_lb25;
                        }
gm_lb26:;
                        {
                            uint8_t t274 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t275 = (uint8_t)(t274 == ((uint8_t)48ULL));
                            if (!t275) {
                                goto gm_lb27;
                            }
                            goto gm_lb25;
                        }
gm_lb27:;
                        {
                            uint8_t t276 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t277 = (uint8_t)(t276 == ((uint8_t)49ULL));
                            if (!t277) {
                                goto gm_lb28;
                            }
                            goto gm_lb25;
                        }
gm_lb28:;
                        goto gm_lb24;
                    }
gm_lb25:;
                    {
                        {
                            void * t280 = gm_l0;
                            gm_t88rcucg1b7uk t281 = gm_l4;
                            gm_f_kind_htv6093((void *)&gm_l103, t280, GM_CONV(gm_csguankko4lmhd, t281));
                            uint8_t t282 = GM_LD(uint8_t, (((uint8_t *)&gm_l103) + 0));
                            uint8_t t283 = (uint8_t)(t282 == ((uint8_t)11ULL));
                            if (!t283) {
                                goto gm_lb30;
                            }
                            uint64_t t284 = GM_LD(uint64_t, (((uint8_t *)&gm_l103) + 8));
                            gm_l17 = t284;
                            gm_t88rcucg1b7uk t285 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l103) + 8) + 8));
                            gm_l18 = t285;
                            {
                                void * t287 = gm_l0;
                                gm_t88rcucg1b7uk t288 = gm_l18;
                                uint64_t t289 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t287, t288);
                                if (gm_unw.kind) {
                                    goto gm_ll279;
                                }
                                uint64_t t290 = gm_f_us_cuv01fp(t289);
                                gm_l19 = t290;
                                void * t291 = gm_l0;
                                gm_t2lqu8jsj511d t292 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_kpppm1j(t291));
                                gm_l20 = t292;
                                void * t293 = gm_l0;
                                uint64_t t294 = gm_l19;
                                uint64_t t295 = (uint64_t)t294;
                                gm_b16_8 t296 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t293, t295);
                                if (gm_unw.kind) {
                                    goto gm_ll279;
                                }
                                gm_l21 = t296;
                                gm_b16_8 t297 = gm_l21;
                                void * t298 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                uint64_t t299 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t299)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t299, gm_srcns60k96jj1mt, 30, 27);
                                void * t300 = GM_LD(void *, (((uint8_t *)t298) + (uintptr_t)((uint64_t)0ULL) * 16));
                                uint64_t t301 = GM_LD(uint64_t, ((((uint8_t *)t298) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                uint64_t t302 = gm_l19;
                                uint64_t t303 = (uintptr_t)((uint64_t)0ULL);
                                uint64_t t304 = (uintptr_t)t302;
                                if (t303 > t304 || t304 > (uintptr_t)t301) gm_trap_slice(t303, t304, t301, gm_srcns60k96jj1mt, 30, 27);
                                uint64_t t305 = ((uintptr_t)t302) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t306;
                                GM_ST(void *, (uint8_t *)&t306, (void *)(((uint8_t *)t300 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t306 + 8, (uintptr_t)(t305));
                                gm_b16_8 t307 = GM_LD(gm_b16_8, ((uint8_t *)&t306));
                                gm_f_copy_from_f7j6p05(t297, t307);
                                void * t308 = gm_l0;
                                uint64_t t309 = gm_l19;
                                uint64_t t310 = (uint64_t)t309;
                                gm_b16_8 t311 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t308, t310);
                                if (gm_unw.kind) {
                                    goto gm_ll279;
                                }
                                gm_l22 = t311;
                                gm_trqfvmjtt4sij t312;
                                gm_f_list_fufbgf7((void *)&t312, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll279;
                                }
                                F.l23 = t312;
                                gm_l25 = ((uint64_t)1ULL);
                                uint64_t t313 = gm_l17;
                                uint64_t t314 = gm_f_us_cuv01fp(t313);
                                gm_l24 = t314;
                                {
                                    for (;;) {
                                        uint64_t t315 = gm_l25;
                                        uint64_t t316 = gm_l24;
                                        uint8_t t317 = (t315 < t316);
                                        if (!t317) {
                                            goto gm_lb32;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t318 = gm_l25;
                                                    gm_l26 = t318;
                                                    void * t319 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                    uint64_t t320 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t320)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t320, gm_srcns60k96jj1mt, 35, 22);
                                                    void * t321 = GM_LD(void *, (((uint8_t *)t319) + (uintptr_t)((uint64_t)0ULL) * 16));
                                                    uint64_t t322 = GM_LD(uint64_t, ((((uint8_t *)t319) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                                    uint64_t t323 = gm_l26;
                                                    uint64_t t324 = gm_l19;
                                                    uint64_t r325; bool o326 = __builtin_mul_overflow(t323, t324, &r325);
                                                    if (o326) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 35, 27);
                                                    uint64_t t327 = r325;
                                                    uint64_t t328 = gm_l26;
                                                    uint64_t r329; bool o330 = __builtin_add_overflow(t328, ((uint64_t)1ULL), &r329);
                                                    if (o330) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 35, 36);
                                                    uint64_t t331 = r329;
                                                    uint64_t t332 = gm_l19;
                                                    uint64_t r333; bool o334 = __builtin_mul_overflow(t331, t332, &r333);
                                                    if (o334) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 35, 35);
                                                    uint64_t t335 = r333;
                                                    uint64_t t336 = (uintptr_t)t327;
                                                    uint64_t t337 = (uintptr_t)t335;
                                                    if (t336 > t337 || t337 > (uintptr_t)t322) gm_trap_slice(t336, t337, t322, gm_srcns60k96jj1mt, 35, 22);
                                                    uint64_t t338 = ((uintptr_t)t335) - (uintptr_t)t327;
                                                    gm_b16_8 t339;
                                                    GM_ST(void *, (uint8_t *)&t339, (void *)(((uint8_t *)t321 + (uintptr_t)t327 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t339 + 8, (uintptr_t)(t338));
                                                    gm_l27 = t339;
                                                    gm_t8588ma2cr9d7 t340 = gm_l2;
                                                    uint8_t t341 = GM_LD(uint8_t, (((uint8_t *)&t340) + 0));
                                                    uint8_t t342 = (uint8_t)((t341 == ((uint8_t)47ULL)));
                                                    gm_t8588ma2cr9d7 t343;
                                                    GM_ST(uint8_t, (uint8_t *)&t343 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t343 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t343 + 4, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t343 + 8, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t343 + 0), ((uint8_t)47ULL));
                                                    if (t342) {
                                                        void * t344 = gm_l0;
                                                        gm_tl874t2atnlh3 t345 = gm_l1;
                                                        gm_t9qkh0rsooc8d t346;
                                                        GM_ST(uint8_t, ((uint8_t *)&t346 + 0), ((uint8_t)0ULL));
                                                        gm_t88rcucg1b7uk t347 = gm_l18;
                                                        gm_t88rcucg1b7uk t348 = gm_l18;
                                                        gm_t88rcucg1b7uk t349 = gm_l18;
                                                        gm_b16_8 t350 = gm_l21;
                                                        gm_b16_8 t351 = gm_l27;
                                                        gm_b16_8 t352 = gm_l22;
                                                        gm_ts6oqppjh0ba3 t353;
                                                        GM_ST(uint8_t, ((uint8_t *)&t353 + 0), ((uint8_t)0ULL));
                                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t353 + 1), t346);
                                                        gm_f_binop_nrsq3mp((void *)&gm_l104, (void *)NULL, cx, NULL, t344, t345, t353, t347, t348, t349, t350, t351, t352);
                                                        if (gm_unw.kind) {
                                                            goto gm_ld286_1;
                                                        }
                                                        uint8_t t354 = (uint8_t)!((((uint8_t *)&gm_l104))[0] != 0);
                                                        if (t354) {
                                                        } else {
                                                            gm_t76123gfet73g t355 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l104) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                                            ((uint8_t *)&F.ret)[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t355);
                                                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                                            goto gm_ld286_1;
                                                        }
                                                    } else {
                                                        void * t356 = (void *)((uint8_t *)&F.l23);
                                                        gm_f_truncate_j7f0pmi(t356, ((uint64_t)0ULL));
                                                        void * t357 = (void *)((uint8_t *)&F.l23);
                                                        gm_b16_8 t358 = gm_l21;
                                                        gm_b0_1 t359 = gm_f_push_rluch9r((void *)NULL, cx, NULL, t357, t358);
                                                        if (gm_unw.kind) {
                                                            goto gm_ld286_1;
                                                        }
                                                        void * t360 = (void *)((uint8_t *)&F.l23);
                                                        gm_b16_8 t361 = gm_l27;
                                                        gm_b0_1 t362 = gm_f_push_rluch9r((void *)NULL, cx, NULL, t360, t361);
                                                        if (gm_unw.kind) {
                                                            goto gm_ld286_1;
                                                        }
                                                        gm_t8588ma2cr9d7 t363 = gm_l2;
                                                        uint8_t t364 = GM_LD(uint8_t, (((uint8_t *)&t363) + 0));
                                                        uint8_t t365 = (uint8_t)((t364 == ((uint8_t)48ULL)));
                                                        gm_t8588ma2cr9d7 t366;
                                                        GM_ST(uint8_t, (uint8_t *)&t366 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t366 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t366 + 4, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t366 + 8, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t366 + 0), ((uint8_t)48ULL));
                                                        if (t365) {
                                                            gm_t8588ma2cr9d7 t367;
                                                            GM_ST(uint8_t, (uint8_t *)&t367 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t367 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t367 + 4, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t367 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t367 + 0), ((uint8_t)17ULL));
                                                            gm_l28 = t367;
                                                        } else {
                                                            gm_t8588ma2cr9d7 t368;
                                                            GM_ST(uint8_t, (uint8_t *)&t368 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t368 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t368 + 4, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t368 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t368 + 0), ((uint8_t)18ULL));
                                                            gm_l28 = t368;
                                                        }
                                                        void * t369 = gm_l0;
                                                        gm_tl874t2atnlh3 t370 = gm_l1;
                                                        gm_t8588ma2cr9d7 t371 = gm_l28;
                                                        gm_t88rcucg1b7uk t372 = gm_l18;
                                                        gm_t88rcucg1b7uk t373 = gm_l18;
                                                        gm_t88rcucg1b7uk t374 = gm_l18;
                                                        gm_b16_8 t375 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
                                                        gm_b16_8 t376 = gm_l22;
                                                        gm_f_apply_builtin_41dffti((void *)&gm_l105, (void *)NULL, cx, NULL, t369, t370, t371, t372, t373, t374, t375, t376);
                                                        if (gm_unw.kind) {
                                                            goto gm_ld286_1;
                                                        }
                                                        uint8_t t377 = (uint8_t)!((((uint8_t *)&gm_l105))[0] != 0);
                                                        if (t377) {
                                                        } else {
                                                            gm_t76123gfet73g t378 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l105) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                                            ((uint8_t *)&F.ret)[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t378);
                                                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                                            goto gm_ld286_1;
                                                        }
                                                    }
                                                    gm_b16_8 t379 = gm_l21;
                                                    gm_b16_8 t380 = gm_l22;
                                                    gm_b16_8 t381 = GM_LD(gm_b16_8, ((uint8_t *)&t380));
                                                    gm_f_copy_from_f7j6p05(t379, t381);
                                                    goto gm_lb35;
                                                }
gm_lb36:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 34, 13);
                                            }
gm_lb35:;
                                        }
gm_lb34:;
                                        uint64_t t382 = gm_l25;
                                        uint64_t r383; bool o384 = __builtin_add_overflow(t382, ((uint64_t)1ULL), &r383);
                                        uint64_t t385 = r383;
                                        gm_l25 = t385;
                                    }
                                }
gm_lb32:;
                                gm_b16_8 t386 = gm_l7;
                                gm_b16_8 t387 = gm_l21;
                                gm_b16_8 t388 = GM_LD(gm_b16_8, ((uint8_t *)&t387));
                                gm_f_copy_from_f7j6p05(t386, t388);
                                void * t389 = gm_l0;
                                gm_t2lqu8jsj511d t390 = gm_l20;
                                gm_f_release_jn5kqdi(t389, GM_CONV(gm_csc7lc6jlkqkuq, t390));
                            }
                            {
                                void * t391 = (void *)((uint8_t *)&F.l23);
                                gm_f_deinit_tq06jtm(t391);
                            }
                            goto gm_ls392;
gm_ld286_1:;
                            {
                                gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
                                void * t393 = (void *)((uint8_t *)&F.l23);
                                gm_f_deinit_tq06jtm(t393);
                                gm_unw = gm_saved;
                            }
                            goto gm_ll279;
gm_ls392:;
gm_lb31:;
                            goto gm_lb29;
                        }
                        goto gm_ls394;
gm_ll279:;
                        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741853) { gm_unw.kind = GM_NONE; goto gm_lb30; }
                        goto gm_ll278;
gm_ls394:;
gm_lb30:;
                        {
                            void * t395 = gm_l0;
                            gm_tl874t2atnlh3 t396 = gm_l1;
                            gm_b16_8 t397;
                            GM_ST(void *, (uint8_t *)&t397, (void *)(gm_sm94b3smoinpd));
                            GM_ST(uintptr_t, (uint8_t *)&t397 + 8, (uintptr_t)(59));
                            gm_t76123gfet73g t398;
                            gm_f_trap_qh84l9d((void *)&t398, (void *)NULL, cx, NULL, t395, t396, t397);
                            if (gm_unw.kind) {
                                goto gm_ll278;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t398);
                            goto gm_fdone;
                        }
                    }
                    goto gm_ls399;
gm_ll278:;
                    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741852) { gm_unw.kind = GM_NONE; goto gm_lb29; }
                    goto gm_ll271;
gm_ls399:;
gm_lb29:;
                    goto gm_lb1;
                }
                goto gm_ls400;
gm_ll271:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741847) { gm_unw.kind = GM_NONE; goto gm_lb24; }
                goto gm_ll124;
gm_ls400:;
gm_lb24:;
            }
            {
                {
                    uint8_t t401 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t402 = (uint8_t)(t401 == ((uint8_t)50ULL));
                    if (!t402) {
                        goto gm_lb37;
                    }
                    gm_l29 = ((uint8_t)1);
                    void * t403 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t404 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t404)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t404, gm_srcns60k96jj1mt, 52, 22);
                    gm_b16_8 t405 = GM_LD(gm_b16_8, (((uint8_t *)t403) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_l30 = t405;
                    gm_l31 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t406 = gm_l31;
                            uint64_t t407 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            uint8_t t408 = (t406 < t407);
                            if (!t408) {
                                goto gm_lb38;
                            }
                            {
                                void * t409 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                uint64_t t410 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                uint64_t t411 = gm_l31;
                                {
                                    {
                                        uint8_t t412 = GM_LD(uint8_t, (((uint8_t *)t409) + (uintptr_t)t411 * 1));
                                        gm_l32 = t412;
                                        uint8_t t413 = gm_l32;
                                        uint8_t t414 = ((t413 == ((uint8_t)0ULL)));
                                        if (t414) {
                                            gm_l29 = ((uint8_t)0);
                                        }
                                        goto gm_lb41;
                                    }
gm_lb42:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 52, 13);
                                }
gm_lb41:;
                            }
gm_lb40:;
                            uint64_t t415 = gm_l31;
                            uint64_t r416; bool o417 = __builtin_add_overflow(t415, ((uint64_t)1ULL), &r416);
                            uint64_t t418 = r416;
                            gm_l31 = t418;
                        }
                    }
gm_lb38:;
                    void * t419 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t420 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t420)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t420, gm_srcns60k96jj1mt, 55, 13);
                    uint8_t t421 = gm_l29;
                    if (t421) {
                        gm_l106 = ((uint8_t)1ULL);
                    } else {
                        gm_l106 = ((uint8_t)0ULL);
                    }
                    uint8_t t422 = gm_l106;
                    GM_ST(uint8_t, (((uint8_t *)t419) + (uintptr_t)((uint64_t)0ULL) * 1), t422);
                    goto gm_lb1;
                }
gm_lb37:;
                {
                    uint8_t t423 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t424 = (uint8_t)(t423 == ((uint8_t)51ULL));
                    if (!t424) {
                        goto gm_lb43;
                    }
                    gm_l33 = ((uint8_t)0);
                    void * t425 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t426 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t426)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t426, gm_srcns60k96jj1mt, 59, 22);
                    gm_b16_8 t427 = GM_LD(gm_b16_8, (((uint8_t *)t425) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_l34 = t427;
                    gm_l35 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t428 = gm_l35;
                            uint64_t t429 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                            uint8_t t430 = (t428 < t429);
                            if (!t430) {
                                goto gm_lb44;
                            }
                            {
                                void * t431 = GM_LD(void *, ((uint8_t *)&gm_l34));
                                uint64_t t432 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                uint64_t t433 = gm_l35;
                                {
                                    {
                                        uint8_t t434 = GM_LD(uint8_t, (((uint8_t *)t431) + (uintptr_t)t433 * 1));
                                        gm_l36 = t434;
                                        uint8_t t435 = gm_l36;
                                        uint8_t t436 = (!(t435 == ((uint8_t)0ULL)));
                                        if (t436) {
                                            gm_l33 = ((uint8_t)1);
                                        }
                                        goto gm_lb47;
                                    }
gm_lb48:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 59, 13);
                                }
gm_lb47:;
                            }
gm_lb46:;
                            uint64_t t437 = gm_l35;
                            uint64_t r438; bool o439 = __builtin_add_overflow(t437, ((uint64_t)1ULL), &r438);
                            uint64_t t440 = r438;
                            gm_l35 = t440;
                        }
                    }
gm_lb44:;
                    void * t441 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t442 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t442)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t442, gm_srcns60k96jj1mt, 62, 13);
                    uint8_t t443 = gm_l33;
                    if (t443) {
                        gm_l107 = ((uint8_t)1ULL);
                    } else {
                        gm_l107 = ((uint8_t)0ULL);
                    }
                    uint8_t t444 = gm_l107;
                    GM_ST(uint8_t, (((uint8_t *)t441) + (uintptr_t)((uint64_t)0ULL) * 1), t444);
                    goto gm_lb1;
                }
gm_lb43:;
            }
            {
                {
                    uint8_t t445 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t446 = (uint8_t)(t445 == ((uint8_t)52ULL));
                    if (!t446) {
                        goto gm_lb49;
                    }
                    gm_l37 = ((uint64_t)0ULL);
                    void * t447 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t448 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t448)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t448, gm_srcns60k96jj1mt, 66, 22);
                    gm_b16_8 t449 = GM_LD(gm_b16_8, (((uint8_t *)t447) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_l38 = t449;
                    gm_l39 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t450 = gm_l39;
                            uint64_t t451 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                            uint8_t t452 = (t450 < t451);
                            if (!t452) {
                                goto gm_lb50;
                            }
                            {
                                void * t453 = GM_LD(void *, ((uint8_t *)&gm_l38));
                                uint64_t t454 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                uint64_t t455 = gm_l39;
                                {
                                    {
                                        uint8_t t456 = GM_LD(uint8_t, (((uint8_t *)t453) + (uintptr_t)t455 * 1));
                                        gm_l40 = t456;
                                        uint8_t t457 = gm_l40;
                                        uint8_t t458 = (!(t457 == ((uint8_t)0ULL)));
                                        if (t458) {
                                            uint64_t t459 = gm_l37;
                                            uint64_t r460; bool o461 = __builtin_add_overflow(t459, ((uint64_t)1ULL), &r460);
                                            if (o461) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 67, 33);
                                            uint64_t t462 = r460;
                                            gm_l37 = t462;
                                        }
                                        goto gm_lb53;
                                    }
gm_lb54:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 66, 13);
                                }
gm_lb53:;
                            }
gm_lb52:;
                            uint64_t t463 = gm_l39;
                            uint64_t r464; bool o465 = __builtin_add_overflow(t463, ((uint64_t)1ULL), &r464);
                            uint64_t t466 = r464;
                            gm_l39 = t466;
                        }
                    }
gm_lb50:;
                    void * t467 = gm_l0;
                    gm_b16_8 t468 = gm_l7;
                    uint64_t t469 = gm_l37;
                    unsigned __int128 t470 = (unsigned __int128)t469;
                    gm_f_put_uint_cddin99(t467, t468, t470);
                    goto gm_lb1;
                }
gm_lb49:;
                {
                    uint8_t t471 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t472 = (uint8_t)(t471 == ((uint8_t)53ULL));
                    if (!t472) {
                        goto gm_lb55;
                    }
                    {
                        {
                            void * t473 = gm_l0;
                            gm_t88rcucg1b7uk t474 = gm_l5;
                            gm_f_kind_htv6093((void *)&gm_l108, t473, GM_CONV(gm_csguankko4lmhd, t474));
                            uint8_t t475 = GM_LD(uint8_t, (((uint8_t *)&gm_l108) + 0));
                            uint8_t t476 = (uint8_t)(t475 == ((uint8_t)11ULL));
                            if (!t476) {
                                goto gm_lb57;
                            }
                            uint64_t t477 = GM_LD(uint64_t, (((uint8_t *)&gm_l108) + 8));
                            gm_l41 = t477;
                            gm_t88rcucg1b7uk t478 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l108) + 8) + 8));
                            gm_l42 = t478;
                            void * t479 = gm_l0;
                            gm_t88rcucg1b7uk t480 = gm_l42;
                            uint64_t t481 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t479, t480);
                            if (gm_unw.kind) {
                                goto gm_ll124;
                            }
                            uint64_t t482 = gm_f_us_cuv01fp(t481);
                            gm_l43 = t482;
                            gm_b16_8 t483 = gm_l7;
                            void * t484 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t485 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t485)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t485, gm_srcns60k96jj1mt, 74, 27);
                            gm_b16_8 t486 = GM_LD(gm_b16_8, (((uint8_t *)t484) + (uintptr_t)((uint64_t)2ULL) * 16));
                            gm_b16_8 t487 = GM_LD(gm_b16_8, ((uint8_t *)&t486));
                            gm_f_copy_from_f7j6p05(t483, t487);
                            gm_l45 = ((uint64_t)0ULL);
                            uint64_t t488 = gm_l41;
                            uint64_t t489 = gm_f_us_cuv01fp(t488);
                            gm_l44 = t489;
                            {
                                for (;;) {
                                    uint64_t t490 = gm_l45;
                                    uint64_t t491 = gm_l44;
                                    uint8_t t492 = (t490 < t491);
                                    if (!t492) {
                                        goto gm_lb58;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t493 = gm_l45;
                                                gm_l46 = t493;
                                                void * t494 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                uint64_t t495 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t495)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t495, gm_srcns60k96jj1mt, 76, 20);
                                                void * t496 = GM_LD(void *, (((uint8_t *)t494) + (uintptr_t)((uint64_t)0ULL) * 16));
                                                uint64_t t497 = GM_LD(uint64_t, ((((uint8_t *)t494) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                                uint64_t t498 = gm_l46;
                                                if ((uintptr_t)t498 >= (uintptr_t)(t497)) gm_trap_index((uintptr_t)t498, t497, gm_srcns60k96jj1mt, 76, 20);
                                                uint8_t t499 = GM_LD(uint8_t, (((uint8_t *)t496) + (uintptr_t)t498 * 1));
                                                uint8_t t500 = (!(t499 == ((uint8_t)0ULL)));
                                                if (t500) {
                                                    void * t501 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t502 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t503 = gm_l46;
                                                    uint64_t t504 = gm_l43;
                                                    uint64_t r505; bool o506 = __builtin_mul_overflow(t503, t504, &r505);
                                                    if (o506) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 76, 43);
                                                    uint64_t t507 = r505;
                                                    uint64_t t508 = gm_l46;
                                                    uint64_t r509; bool o510 = __builtin_add_overflow(t508, ((uint64_t)1ULL), &r509);
                                                    if (o510) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 76, 52);
                                                    uint64_t t511 = r509;
                                                    uint64_t t512 = gm_l43;
                                                    uint64_t r513; bool o514 = __builtin_mul_overflow(t511, t512, &r513);
                                                    if (o514) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 76, 51);
                                                    uint64_t t515 = r513;
                                                    uint64_t t516 = (uintptr_t)t507;
                                                    uint64_t t517 = (uintptr_t)t515;
                                                    if (t516 > t517 || t517 > (uintptr_t)t502) gm_trap_slice(t516, t517, t502, gm_srcns60k96jj1mt, 76, 39);
                                                    uint64_t t518 = ((uintptr_t)t515) - (uintptr_t)t507;
                                                    gm_b16_8 t519;
                                                    GM_ST(void *, (uint8_t *)&t519, (void *)(((uint8_t *)t501 + (uintptr_t)t507 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t519 + 8, (uintptr_t)(t518));
                                                    void * t520 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                    uint64_t t521 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t521)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t521, gm_srcns60k96jj1mt, 76, 75);
                                                    void * t522 = GM_LD(void *, (((uint8_t *)t520) + (uintptr_t)((uint64_t)1ULL) * 16));
                                                    uint64_t t523 = GM_LD(uint64_t, ((((uint8_t *)t520) + (uintptr_t)((uint64_t)1ULL) * 16) + 8));
                                                    uint64_t t524 = gm_l46;
                                                    uint64_t t525 = gm_l43;
                                                    uint64_t r526; bool o527 = __builtin_mul_overflow(t524, t525, &r526);
                                                    if (o527) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 76, 80);
                                                    uint64_t t528 = r526;
                                                    uint64_t t529 = gm_l46;
                                                    uint64_t r530; bool o531 = __builtin_add_overflow(t529, ((uint64_t)1ULL), &r530);
                                                    if (o531) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 76, 89);
                                                    uint64_t t532 = r530;
                                                    uint64_t t533 = gm_l43;
                                                    uint64_t r534; bool o535 = __builtin_mul_overflow(t532, t533, &r534);
                                                    if (o535) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 76, 88);
                                                    uint64_t t536 = r534;
                                                    uint64_t t537 = (uintptr_t)t528;
                                                    uint64_t t538 = (uintptr_t)t536;
                                                    if (t537 > t538 || t538 > (uintptr_t)t523) gm_trap_slice(t537, t538, t523, gm_srcns60k96jj1mt, 76, 75);
                                                    uint64_t t539 = ((uintptr_t)t536) - (uintptr_t)t528;
                                                    gm_b16_8 t540;
                                                    GM_ST(void *, (uint8_t *)&t540, (void *)(((uint8_t *)t522 + (uintptr_t)t528 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t540 + 8, (uintptr_t)(t539));
                                                    gm_b16_8 t541 = GM_LD(gm_b16_8, ((uint8_t *)&t540));
                                                    gm_f_copy_from_f7j6p05(t519, t541);
                                                }
                                                goto gm_lb61;
                                            }
gm_lb62:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 75, 13);
                                        }
gm_lb61:;
                                    }
gm_lb60:;
                                    uint64_t t542 = gm_l45;
                                    uint64_t r543; bool o544 = __builtin_add_overflow(t542, ((uint64_t)1ULL), &r543);
                                    uint64_t t545 = r543;
                                    gm_l45 = t545;
                                }
                            }
gm_lb58:;
                            goto gm_lb56;
                        }
gm_lb57:;
                        {
                            void * t546 = gm_l0;
                            gm_tl874t2atnlh3 t547 = gm_l1;
                            gm_b16_8 t548;
                            GM_ST(void *, (uint8_t *)&t548, (void *)(gm_spqlqjii789ln));
                            GM_ST(uintptr_t, (uint8_t *)&t548 + 8, (uintptr_t)(56));
                            gm_t76123gfet73g t549;
                            gm_f_trap_qh84l9d((void *)&t549, (void *)NULL, cx, NULL, t546, t547, t548);
                            if (gm_unw.kind) {
                                goto gm_ll124;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t549);
                            goto gm_fdone;
                        }
                    }
gm_lb56:;
                    goto gm_lb1;
                }
gm_lb55:;
            }
            {
                {
                    {
                        {
                            uint8_t t551 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t552 = (uint8_t)(t551 == ((uint8_t)54ULL));
                            if (!t552) {
                                goto gm_lb65;
                            }
                            goto gm_lb64;
                        }
gm_lb65:;
                        {
                            uint8_t t553 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t554 = (uint8_t)(t553 == ((uint8_t)55ULL));
                            if (!t554) {
                                goto gm_lb66;
                            }
                            goto gm_lb64;
                        }
gm_lb66:;
                        {
                            uint8_t t555 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t556 = (uint8_t)(t555 == ((uint8_t)56ULL));
                            if (!t556) {
                                goto gm_lb67;
                            }
                            goto gm_lb64;
                        }
gm_lb67:;
                        goto gm_lb63;
                    }
gm_lb64:;
                    {
                        {
                            void * t559 = gm_l0;
                            gm_t88rcucg1b7uk t560 = gm_l4;
                            gm_f_kind_htv6093((void *)&gm_l109, t559, GM_CONV(gm_csguankko4lmhd, t560));
                            uint8_t t561 = GM_LD(uint8_t, (((uint8_t *)&gm_l109) + 0));
                            uint8_t t562 = (uint8_t)(t561 == ((uint8_t)11ULL));
                            if (!t562) {
                                goto gm_lb69;
                            }
                            uint64_t t563 = GM_LD(uint64_t, (((uint8_t *)&gm_l109) + 8));
                            gm_l47 = t563;
                            gm_t88rcucg1b7uk t564 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l109) + 8) + 8));
                            gm_l48 = t564;
                            {
                                void * t566 = gm_l0;
                                gm_t88rcucg1b7uk t567 = gm_l48;
                                uint64_t t568 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t566, t567);
                                if (gm_unw.kind) {
                                    goto gm_ll558;
                                }
                                uint64_t t569 = gm_f_us_cuv01fp(t568);
                                gm_l49 = t569;
                                {
                                    {
                                        uint8_t t570 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                        uint8_t t571 = (uint8_t)(t570 == ((uint8_t)54ULL));
                                        if (!t571) {
                                            goto gm_lb72;
                                        }
                                        gm_t8588ma2cr9d7 t572;
                                        GM_ST(uint8_t, (uint8_t *)&t572 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t572 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t572 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t572 + 8, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t572 + 0), ((uint8_t)17ULL));
                                        gm_l50 = t572;
                                        goto gm_lb71;
                                    }
gm_lb72:;
                                    {
                                        uint8_t t573 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                        uint8_t t574 = (uint8_t)(t573 == ((uint8_t)55ULL));
                                        if (!t574) {
                                            goto gm_lb73;
                                        }
                                        gm_t8588ma2cr9d7 t575;
                                        GM_ST(uint8_t, (uint8_t *)&t575 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t575 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t575 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t575 + 8, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t575 + 0), ((uint8_t)18ULL));
                                        gm_l50 = t575;
                                        goto gm_lb71;
                                    }
gm_lb73:;
                                    {
                                        gm_t8588ma2cr9d7 t576;
                                        GM_ST(uint8_t, (uint8_t *)&t576 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t576 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t576 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t576 + 8, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t576 + 0), ((uint8_t)20ULL));
                                        gm_l50 = t576;
                                        goto gm_lb71;
                                    }
gm_lb74:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 82, 35);
                                }
gm_lb71:;
                                gm_trqfvmjtt4sij t577;
                                gm_f_list_fufbgf7((void *)&t577, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_ll558;
                                }
                                F.l51 = t577;
                                gm_l53 = ((uint64_t)0ULL);
                                uint64_t t578 = gm_l47;
                                uint64_t t579 = gm_f_us_cuv01fp(t578);
                                gm_l52 = t579;
                                {
                                    for (;;) {
                                        uint64_t t580 = gm_l53;
                                        uint64_t t581 = gm_l52;
                                        uint8_t t582 = (t580 < t581);
                                        if (!t582) {
                                            goto gm_lb75;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t583 = gm_l53;
                                                    gm_l54 = t583;
                                                    void * t584 = (void *)((uint8_t *)&F.l51);
                                                    gm_f_truncate_j7f0pmi(t584, ((uint64_t)0ULL));
                                                    gm_b16_8 t585 = gm_l6;
                                                    gm_l55 = t585;
                                                    gm_l56 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t586 = gm_l56;
                                                            uint64_t t587 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                            uint8_t t588 = (t586 < t587);
                                                            if (!t588) {
                                                                goto gm_lb80;
                                                            }
                                                            {
                                                                void * t589 = GM_LD(void *, ((uint8_t *)&gm_l55));
                                                                uint64_t t590 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                                uint64_t t591 = gm_l56;
                                                                {
                                                                    {
                                                                        gm_b16_8 t592 = GM_LD(gm_b16_8, (((uint8_t *)t589) + (uintptr_t)t591 * 16));
                                                                        gm_l57 = t592;
                                                                        void * t593 = (void *)((uint8_t *)&F.l51);
                                                                        void * t594 = GM_LD(void *, ((uint8_t *)&gm_l57));
                                                                        uint64_t t595 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                                                                        uint64_t t596 = gm_l54;
                                                                        uint64_t t597 = gm_l49;
                                                                        uint64_t r598; bool o599 = __builtin_mul_overflow(t596, t597, &r598);
                                                                        if (o599) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 91, 42);
                                                                        uint64_t t600 = r598;
                                                                        uint64_t t601 = gm_l54;
                                                                        uint64_t r602; bool o603 = __builtin_add_overflow(t601, ((uint64_t)1ULL), &r602);
                                                                        if (o603) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 91, 51);
                                                                        uint64_t t604 = r602;
                                                                        uint64_t t605 = gm_l49;
                                                                        uint64_t r606; bool o607 = __builtin_mul_overflow(t604, t605, &r606);
                                                                        if (o607) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 91, 50);
                                                                        uint64_t t608 = r606;
                                                                        uint64_t t609 = (uintptr_t)t600;
                                                                        uint64_t t610 = (uintptr_t)t608;
                                                                        if (t609 > t610 || t610 > (uintptr_t)t595) gm_trap_slice(t609, t610, t595, gm_srcns60k96jj1mt, 91, 40);
                                                                        uint64_t t611 = ((uintptr_t)t608) - (uintptr_t)t600;
                                                                        gm_b16_8 t612;
                                                                        GM_ST(void *, (uint8_t *)&t612, (void *)(((uint8_t *)t594 + (uintptr_t)t600 * 1)));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t612 + 8, (uintptr_t)(t611));
                                                                        gm_b0_1 t613 = gm_f_push_rluch9r((void *)NULL, cx, NULL, t593, t612);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ld565_1;
                                                                        }
                                                                        goto gm_lb83;
                                                                    }
gm_lb84:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 91, 17);
                                                                }
gm_lb83:;
                                                            }
gm_lb82:;
                                                            uint64_t t614 = gm_l56;
                                                            uint64_t r615; bool o616 = __builtin_add_overflow(t614, ((uint64_t)1ULL), &r615);
                                                            uint64_t t617 = r615;
                                                            gm_l56 = t617;
                                                        }
                                                    }
gm_lb80:;
                                                    void * t618 = gm_l0;
                                                    gm_tl874t2atnlh3 t619 = gm_l1;
                                                    gm_t8588ma2cr9d7 t620 = gm_l50;
                                                    gm_t88rcucg1b7uk t621 = gm_l48;
                                                    gm_t88rcucg1b7uk t622 = gm_l48;
                                                    gm_t88rcucg1b7uk t623 = gm_l48;
                                                    gm_b16_8 t624 = GM_LD(gm_b16_8, ((uint8_t *)&F.l51));
                                                    void * t625 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t626 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t627 = gm_l54;
                                                    uint64_t t628 = gm_l49;
                                                    uint64_t r629; bool o630 = __builtin_mul_overflow(t627, t628, &r629);
                                                    if (o630) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 92, 85);
                                                    uint64_t t631 = r629;
                                                    uint64_t t632 = gm_l54;
                                                    uint64_t r633; bool o634 = __builtin_add_overflow(t632, ((uint64_t)1ULL), &r633);
                                                    if (o634) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 92, 94);
                                                    uint64_t t635 = r633;
                                                    uint64_t t636 = gm_l49;
                                                    uint64_t r637; bool o638 = __builtin_mul_overflow(t635, t636, &r637);
                                                    if (o638) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 92, 93);
                                                    uint64_t t639 = r637;
                                                    uint64_t t640 = (uintptr_t)t631;
                                                    uint64_t t641 = (uintptr_t)t639;
                                                    if (t640 > t641 || t641 > (uintptr_t)t626) gm_trap_slice(t640, t641, t626, gm_srcns60k96jj1mt, 92, 81);
                                                    uint64_t t642 = ((uintptr_t)t639) - (uintptr_t)t631;
                                                    gm_b16_8 t643;
                                                    GM_ST(void *, (uint8_t *)&t643, (void *)(((uint8_t *)t625 + (uintptr_t)t631 * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t643 + 8, (uintptr_t)(t642));
                                                    gm_f_apply_builtin_41dffti((void *)&gm_l110, (void *)NULL, cx, NULL, t618, t619, t620, t621, t622, t623, t624, t643);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld565_1;
                                                    }
                                                    uint8_t t644 = (uint8_t)!((((uint8_t *)&gm_l110))[0] != 0);
                                                    if (t644) {
                                                    } else {
                                                        gm_t76123gfet73g t645 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l110) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                                        ((uint8_t *)&F.ret)[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t645);
                                                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                                        goto gm_ld565_1;
                                                    }
                                                    goto gm_lb78;
                                                }
gm_lb79:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 89, 13);
                                            }
gm_lb78:;
                                        }
gm_lb77:;
                                        uint64_t t646 = gm_l53;
                                        uint64_t r647; bool o648 = __builtin_add_overflow(t646, ((uint64_t)1ULL), &r647);
                                        uint64_t t649 = r647;
                                        gm_l53 = t649;
                                    }
                                }
gm_lb75:;
                            }
                            {
                                void * t650 = (void *)((uint8_t *)&F.l51);
                                gm_f_deinit_tq06jtm(t650);
                            }
                            goto gm_ls651;
gm_ld565_1:;
                            {
                                gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
                                void * t652 = (void *)((uint8_t *)&F.l51);
                                gm_f_deinit_tq06jtm(t652);
                                gm_unw = gm_saved;
                            }
                            goto gm_ll558;
gm_ls651:;
gm_lb70:;
                            goto gm_lb68;
                        }
                        goto gm_ls653;
gm_ll558:;
                        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741892) { gm_unw.kind = GM_NONE; goto gm_lb69; }
                        goto gm_ll557;
gm_ls653:;
gm_lb69:;
                        {
                            void * t654 = gm_l0;
                            gm_tl874t2atnlh3 t655 = gm_l1;
                            gm_b16_8 t656;
                            GM_ST(void *, (uint8_t *)&t656, (void *)(gm_scqqkvgm1j3cs));
                            GM_ST(uintptr_t, (uint8_t *)&t656 + 8, (uintptr_t)(64));
                            gm_t76123gfet73g t657;
                            gm_f_trap_qh84l9d((void *)&t657, (void *)NULL, cx, NULL, t654, t655, t656);
                            if (gm_unw.kind) {
                                goto gm_ll557;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t657);
                            goto gm_fdone;
                        }
                    }
                    goto gm_ls658;
gm_ll557:;
                    if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741891) { gm_unw.kind = GM_NONE; goto gm_lb68; }
                    goto gm_ll550;
gm_ls658:;
gm_lb68:;
                    goto gm_lb1;
                }
                goto gm_ls659;
gm_ll550:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741886) { gm_unw.kind = GM_NONE; goto gm_lb63; }
                goto gm_ll124;
gm_ls659:;
gm_lb63:;
            }
            {
                {
                    uint8_t t660 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t661 = (uint8_t)(t660 == ((uint8_t)57ULL));
                    if (!t661) {
                        goto gm_lb85;
                    }
                    {
                        {
                            void * t662 = gm_l0;
                            gm_t88rcucg1b7uk t663 = gm_l4;
                            gm_f_kind_htv6093((void *)&gm_l111, t662, GM_CONV(gm_csguankko4lmhd, t663));
                            uint8_t t664 = GM_LD(uint8_t, (((uint8_t *)&gm_l111) + 0));
                            uint8_t t665 = (uint8_t)(t664 == ((uint8_t)11ULL));
                            if (!t665) {
                                goto gm_lb87;
                            }
                            uint64_t t666 = GM_LD(uint64_t, (((uint8_t *)&gm_l111) + 8));
                            gm_l58 = t666;
                            gm_t88rcucg1b7uk t667 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l111) + 8) + 8));
                            gm_l59 = t667;
                            {
                                {
                                    {
                                        void * t668 = gm_l0;
                                        gm_t88rcucg1b7uk t669 = gm_l3;
                                        gm_f_kind_htv6093((void *)&gm_l112, t668, GM_CONV(gm_csguankko4lmhd, t669));
                                    }
                                    uint8_t t670 = GM_LD(uint8_t, (((uint8_t *)&gm_l112) + 0));
                                    uint8_t t671 = (uint8_t)(t670 == ((uint8_t)11ULL));
                                    if (!t671) {
                                        goto gm_lb89;
                                    }
                                    gm_t88rcucg1b7uk t672 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l112) + 8) + 8));
                                    gm_l60 = t672;
                                    void * t673 = gm_l0;
                                    gm_t88rcucg1b7uk t674 = gm_l59;
                                    uint64_t t675 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t673, t674);
                                    if (gm_unw.kind) {
                                        goto gm_ll124;
                                    }
                                    uint64_t t676 = gm_f_us_cuv01fp(t675);
                                    gm_l61 = t676;
                                    void * t677 = gm_l0;
                                    gm_t88rcucg1b7uk t678 = gm_l60;
                                    uint64_t t679 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t677, t678);
                                    if (gm_unw.kind) {
                                        goto gm_ll124;
                                    }
                                    uint64_t t680 = gm_f_us_cuv01fp(t679);
                                    gm_l62 = t680;
                                    {
                                        void * t681 = gm_l0;
                                        gm_t88rcucg1b7uk t682 = gm_l60;
                                        gm_f_kind_htv6093((void *)&gm_l114, t681, GM_CONV(gm_csguankko4lmhd, t682));
                                    }
                                    {
                                        {
                                            uint8_t t683 = GM_LD(uint8_t, (((uint8_t *)&gm_l114) + 0));
                                            uint8_t t684 = (uint8_t)(t683 == ((uint8_t)3ULL));
                                            if (!t684) {
                                                goto gm_lb91;
                                            }
                                            gm_l113 = ((uint8_t)1);
                                            goto gm_lb90;
                                        }
gm_lb91:;
                                        {
                                            gm_l113 = ((uint8_t)0);
                                            goto gm_lb90;
                                        }
gm_lb92:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 100, 35);
                                    }
gm_lb90:;
                                    uint8_t t685 = gm_l113;
                                    if (t685) {
                                        gm_t8588ma2cr9d7 t686;
                                        GM_ST(uint8_t, (uint8_t *)&t686 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t686 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t686 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t686 + 8, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t686 + 0), ((uint8_t)3ULL));
                                        gm_l63 = t686;
                                    } else {
                                        gm_t8588ma2cr9d7 t687;
                                        GM_ST(uint8_t, (uint8_t *)&t687 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t687 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t687 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t687 + 8, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t687 + 0), ((uint8_t)0ULL));
                                        gm_l63 = t687;
                                    }
                                    gm_l65 = ((uint64_t)0ULL);
                                    uint64_t t688 = gm_l58;
                                    uint64_t t689 = gm_f_us_cuv01fp(t688);
                                    gm_l64 = t689;
                                    {
                                        for (;;) {
                                            uint64_t t690 = gm_l65;
                                            uint64_t t691 = gm_l64;
                                            uint8_t t692 = (t690 < t691);
                                            if (!t692) {
                                                goto gm_lb93;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t693 = gm_l65;
                                                        gm_l66 = t693;
                                                        void * t694 = gm_l0;
                                                        gm_tl874t2atnlh3 t695 = gm_l1;
                                                        gm_t8588ma2cr9d7 t696 = gm_l63;
                                                        gm_t88rcucg1b7uk t697 = gm_l59;
                                                        gm_t88rcucg1b7uk t698 = gm_l60;
                                                        void * t699 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                        uint64_t t700 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t700)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t700, gm_srcns60k96jj1mt, 101, 68);
                                                        void * t701 = GM_LD(void *, (((uint8_t *)t699) + (uintptr_t)((uint64_t)0ULL) * 16));
                                                        uint64_t t702 = GM_LD(uint64_t, ((((uint8_t *)t699) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                                        uint64_t t703 = gm_l66;
                                                        uint64_t t704 = gm_l61;
                                                        uint64_t r705; bool o706 = __builtin_mul_overflow(t703, t704, &r705);
                                                        if (o706) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 101, 73);
                                                        uint64_t t707 = r705;
                                                        uint64_t t708 = gm_l66;
                                                        uint64_t r709; bool o710 = __builtin_add_overflow(t708, ((uint64_t)1ULL), &r709);
                                                        if (o710) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 101, 83);
                                                        uint64_t t711 = r709;
                                                        uint64_t t712 = gm_l61;
                                                        uint64_t r713; bool o714 = __builtin_mul_overflow(t711, t712, &r713);
                                                        if (o714) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 101, 82);
                                                        uint64_t t715 = r713;
                                                        uint64_t t716 = (uintptr_t)t707;
                                                        uint64_t t717 = (uintptr_t)t715;
                                                        if (t716 > t717 || t717 > (uintptr_t)t702) gm_trap_slice(t716, t717, t702, gm_srcns60k96jj1mt, 101, 68);
                                                        uint64_t t718 = ((uintptr_t)t715) - (uintptr_t)t707;
                                                        gm_b16_8 t719;
                                                        GM_ST(void *, (uint8_t *)&t719, (void *)(((uint8_t *)t701 + (uintptr_t)t707 * 1)));
                                                        GM_ST(uintptr_t, (uint8_t *)&t719 + 8, (uintptr_t)(t718));
                                                        gm_b16_8 t720 = GM_LD(gm_b16_8, ((uint8_t *)&t719));
                                                        void * t721 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                        uint64_t t722 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                        uint64_t t723 = gm_l66;
                                                        uint64_t t724 = gm_l62;
                                                        uint64_t r725; bool o726 = __builtin_mul_overflow(t723, t724, &r725);
                                                        if (o726) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 101, 102);
                                                        uint64_t t727 = r725;
                                                        uint64_t t728 = gm_l66;
                                                        uint64_t r729; bool o730 = __builtin_add_overflow(t728, ((uint64_t)1ULL), &r729);
                                                        if (o730) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 101, 112);
                                                        uint64_t t731 = r729;
                                                        uint64_t t732 = gm_l62;
                                                        uint64_t r733; bool o734 = __builtin_mul_overflow(t731, t732, &r733);
                                                        if (o734) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 101, 111);
                                                        uint64_t t735 = r733;
                                                        uint64_t t736 = (uintptr_t)t727;
                                                        uint64_t t737 = (uintptr_t)t735;
                                                        if (t736 > t737 || t737 > (uintptr_t)t722) gm_trap_slice(t736, t737, t722, gm_srcns60k96jj1mt, 101, 98);
                                                        uint64_t t738 = ((uintptr_t)t735) - (uintptr_t)t727;
                                                        gm_b16_8 t739;
                                                        GM_ST(void *, (uint8_t *)&t739, (void *)(((uint8_t *)t721 + (uintptr_t)t727 * 1)));
                                                        GM_ST(uintptr_t, (uint8_t *)&t739 + 8, (uintptr_t)(t738));
                                                        gm_f_convert_is6an2k((void *)&gm_l115, (void *)NULL, cx, NULL, t694, t695, t696, t697, t698, t720, t739);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll124;
                                                        }
                                                        uint8_t t740 = (uint8_t)!((((uint8_t *)&gm_l115))[0] != 0);
                                                        if (t740) {
                                                        } else {
                                                            gm_t76123gfet73g t741 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l115) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t741);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb96;
                                                    }
gm_lb97:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 101, 13);
                                                }
gm_lb96:;
                                            }
gm_lb95:;
                                            uint64_t t742 = gm_l65;
                                            uint64_t r743; bool o744 = __builtin_add_overflow(t742, ((uint64_t)1ULL), &r743);
                                            uint64_t t745 = r743;
                                            gm_l65 = t745;
                                        }
                                    }
gm_lb93:;
                                    goto gm_lb88;
                                }
gm_lb89:;
                                {
                                    void * t746 = gm_l0;
                                    gm_tl874t2atnlh3 t747 = gm_l1;
                                    gm_b16_8 t748;
                                    GM_ST(void *, (uint8_t *)&t748, (void *)(gm_smsrao7h22muv));
                                    GM_ST(uintptr_t, (uint8_t *)&t748 + 8, (uintptr_t)(60));
                                    gm_t76123gfet73g t749;
                                    gm_f_trap_qh84l9d((void *)&t749, (void *)NULL, cx, NULL, t746, t747, t748);
                                    if (gm_unw.kind) {
                                        goto gm_ll124;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t749);
                                    goto gm_fdone;
                                }
                            }
gm_lb88:;
                            goto gm_lb86;
                        }
gm_lb87:;
                        {
                            void * t750 = gm_l0;
                            gm_tl874t2atnlh3 t751 = gm_l1;
                            gm_b16_8 t752;
                            GM_ST(void *, (uint8_t *)&t752, (void *)(gm_spnr4ftjbm9m9));
                            GM_ST(uintptr_t, (uint8_t *)&t752 + 8, (uintptr_t)(60));
                            gm_t76123gfet73g t753;
                            gm_f_trap_qh84l9d((void *)&t753, (void *)NULL, cx, NULL, t750, t751, t752);
                            if (gm_unw.kind) {
                                goto gm_ll124;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t753);
                            goto gm_fdone;
                        }
                    }
gm_lb86:;
                    goto gm_lb1;
                }
gm_lb85:;
            }
            {
                {
                    uint8_t t754 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t755 = (uint8_t)(t754 == ((uint8_t)58ULL));
                    if (!t755) {
                        goto gm_lb98;
                    }
                    gm_t9qkh0rsooc8d t756 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 4));
                    gm_l67 = t756;
                    {
                        {
                            void * t757 = gm_l0;
                            gm_t88rcucg1b7uk t758 = gm_l4;
                            gm_f_kind_htv6093((void *)&gm_l116, t757, GM_CONV(gm_csguankko4lmhd, t758));
                            uint8_t t759 = GM_LD(uint8_t, (((uint8_t *)&gm_l116) + 0));
                            uint8_t t760 = (uint8_t)(t759 == ((uint8_t)11ULL));
                            if (!t760) {
                                goto gm_lb100;
                            }
                            uint64_t t761 = GM_LD(uint64_t, (((uint8_t *)&gm_l116) + 8));
                            gm_l68 = t761;
                            gm_t88rcucg1b7uk t762 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l116) + 8) + 8));
                            gm_l69 = t762;
                            {
                                {
                                    void * t763 = gm_l0;
                                    gm_t88rcucg1b7uk t764 = gm_l3;
                                    gm_f_kind_htv6093((void *)&gm_l117, t763, GM_CONV(gm_csguankko4lmhd, t764));
                                    uint8_t t765 = GM_LD(uint8_t, (((uint8_t *)&gm_l117) + 0));
                                    uint8_t t766 = (uint8_t)(t765 == ((uint8_t)11ULL));
                                    if (!t766) {
                                        goto gm_lb102;
                                    }
                                    gm_t88rcucg1b7uk t767 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l117) + 8) + 8));
                                    gm_l70 = t767;
                                    void * t768 = gm_l0;
                                    gm_t88rcucg1b7uk t769 = gm_l69;
                                    uint64_t t770 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t768, t769);
                                    if (gm_unw.kind) {
                                        goto gm_ll124;
                                    }
                                    uint64_t t771 = gm_f_us_cuv01fp(t770);
                                    gm_l71 = t771;
                                    void * t772 = gm_l0;
                                    gm_t88rcucg1b7uk t773 = gm_l70;
                                    uint64_t t774 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t772, t773);
                                    if (gm_unw.kind) {
                                        goto gm_ll124;
                                    }
                                    uint64_t t775 = gm_f_us_cuv01fp(t774);
                                    gm_l72 = t775;
                                    gm_t9qkh0rsooc8d t776 = gm_l67;
                                    gm_t8588ma2cr9d7 t777 = gm_f_lane_scalar_hgnqjfe(t776);
                                    gm_l73 = t777;
                                    gm_l75 = ((uint64_t)0ULL);
                                    uint64_t t778 = gm_l68;
                                    uint64_t t779 = gm_f_us_cuv01fp(t778);
                                    gm_l74 = t779;
                                    {
                                        for (;;) {
                                            uint64_t t780 = gm_l75;
                                            uint64_t t781 = gm_l74;
                                            uint8_t t782 = (t780 < t781);
                                            if (!t782) {
                                                goto gm_lb103;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t783 = gm_l75;
                                                        gm_l76 = t783;
                                                        void * t784 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                        uint64_t t785 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t785)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t785, gm_srcns60k96jj1mt, 110, 22);
                                                        void * t786 = GM_LD(void *, (((uint8_t *)t784) + (uintptr_t)((uint64_t)0ULL) * 16));
                                                        uint64_t t787 = GM_LD(uint64_t, ((((uint8_t *)t784) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                                        uint64_t t788 = gm_l76;
                                                        uint64_t t789 = gm_l71;
                                                        uint64_t r790; bool o791 = __builtin_mul_overflow(t788, t789, &r790);
                                                        if (o791) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 110, 27);
                                                        uint64_t t792 = r790;
                                                        uint64_t t793 = gm_l76;
                                                        uint64_t r794; bool o795 = __builtin_add_overflow(t793, ((uint64_t)1ULL), &r794);
                                                        if (o795) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 110, 37);
                                                        uint64_t t796 = r794;
                                                        uint64_t t797 = gm_l71;
                                                        uint64_t r798; bool o799 = __builtin_mul_overflow(t796, t797, &r798);
                                                        if (o799) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 110, 36);
                                                        uint64_t t800 = r798;
                                                        uint64_t t801 = (uintptr_t)t792;
                                                        uint64_t t802 = (uintptr_t)t800;
                                                        if (t801 > t802 || t802 > (uintptr_t)t787) gm_trap_slice(t801, t802, t787, gm_srcns60k96jj1mt, 110, 22);
                                                        uint64_t t803 = ((uintptr_t)t800) - (uintptr_t)t792;
                                                        gm_b16_8 t804;
                                                        GM_ST(void *, (uint8_t *)&t804, (void *)(((uint8_t *)t786 + (uintptr_t)t792 * 1)));
                                                        GM_ST(uintptr_t, (uint8_t *)&t804 + 8, (uintptr_t)(t803));
                                                        gm_l77 = t804;
                                                        void * t805 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                        uint64_t t806 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                        uint64_t t807 = gm_l76;
                                                        uint64_t t808 = gm_l72;
                                                        uint64_t r809; bool o810 = __builtin_mul_overflow(t807, t808, &r809);
                                                        if (o810) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 111, 26);
                                                        uint64_t t811 = r809;
                                                        uint64_t t812 = gm_l76;
                                                        uint64_t r813; bool o814 = __builtin_add_overflow(t812, ((uint64_t)1ULL), &r813);
                                                        if (o814) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 111, 36);
                                                        uint64_t t815 = r813;
                                                        uint64_t t816 = gm_l72;
                                                        uint64_t r817; bool o818 = __builtin_mul_overflow(t815, t816, &r817);
                                                        if (o818) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 111, 35);
                                                        uint64_t t819 = r817;
                                                        uint64_t t820 = (uintptr_t)t811;
                                                        uint64_t t821 = (uintptr_t)t819;
                                                        if (t820 > t821 || t821 > (uintptr_t)t806) gm_trap_slice(t820, t821, t806, gm_srcns60k96jj1mt, 111, 22);
                                                        uint64_t t822 = ((uintptr_t)t819) - (uintptr_t)t811;
                                                        gm_b16_8 t823;
                                                        GM_ST(void *, (uint8_t *)&t823, (void *)(((uint8_t *)t805 + (uintptr_t)t811 * 1)));
                                                        GM_ST(uintptr_t, (uint8_t *)&t823 + 8, (uintptr_t)(t822));
                                                        gm_l78 = t823;
                                                        gm_t9qkh0rsooc8d t824 = gm_l67;
                                                        uint8_t t825 = GM_LD(uint8_t, (((uint8_t *)&t824) + 0));
                                                        uint8_t t826 = (uint8_t)((t825 == ((uint8_t)0ULL)));
                                                        gm_t9qkh0rsooc8d t827;
                                                        GM_ST(uint8_t, ((uint8_t *)&t827 + 0), ((uint8_t)0ULL));
                                                        if (t826) {
                                                            gm_b16_8 t828 = gm_l77;
                                                            gm_tpmdr2hmdhsqr t829;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t829 + 0), t828);
                                                            gm_l79 = t829;
                                                            void * t830 = gm_l0;
                                                            gm_tl874t2atnlh3 t831 = gm_l1;
                                                            gm_t8588ma2cr9d7 t832 = gm_l73;
                                                            gm_t88rcucg1b7uk t833 = gm_l70;
                                                            gm_t88rcucg1b7uk t834 = gm_l69;
                                                            gm_t88rcucg1b7uk t835 = gm_l69;
                                                            void * t836 = (void *)((uint8_t *)&gm_l79);
                                                            uint64_t t837 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t838;
                                                            GM_ST(void *, (uint8_t *)&t838, (void *)(((uint8_t *)t836 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t838 + 8, (uintptr_t)(t837));
                                                            gm_b16_8 t839 = gm_l78;
                                                            gm_f_apply_builtin_41dffti((void *)&gm_l118, (void *)NULL, cx, NULL, t830, t831, t832, t833, t834, t835, t838, t839);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll124;
                                                            }
                                                            uint8_t t840 = (uint8_t)!((((uint8_t *)&gm_l118))[0] != 0);
                                                            if (t840) {
                                                            } else {
                                                                gm_t76123gfet73g t841 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l118) + 8));
                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t841);
                                                                goto gm_fdone;
                                                            }
                                                        } else {
                                                            void * t842 = gm_l0;
                                                            gm_tl874t2atnlh3 t843 = gm_l1;
                                                            gm_t8588ma2cr9d7 t844 = gm_l73;
                                                            gm_t88rcucg1b7uk t845 = gm_l69;
                                                            gm_t88rcucg1b7uk t846 = gm_l70;
                                                            gm_b16_8 t847 = gm_l77;
                                                            gm_b16_8 t848 = GM_LD(gm_b16_8, ((uint8_t *)&t847));
                                                            gm_b16_8 t849 = gm_l78;
                                                            gm_f_convert_is6an2k((void *)&gm_l119, (void *)NULL, cx, NULL, t842, t843, t844, t845, t846, t848, t849);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll124;
                                                            }
                                                            uint8_t t850 = (uint8_t)!((((uint8_t *)&gm_l119))[0] != 0);
                                                            if (t850) {
                                                            } else {
                                                                gm_t76123gfet73g t851 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l119) + 8));
                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t851);
                                                                goto gm_fdone;
                                                            }
                                                        }
                                                        goto gm_lb106;
                                                    }
gm_lb107:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 109, 13);
                                                }
gm_lb106:;
                                            }
gm_lb105:;
                                            uint64_t t852 = gm_l75;
                                            uint64_t r853; bool o854 = __builtin_add_overflow(t852, ((uint64_t)1ULL), &r853);
                                            uint64_t t855 = r853;
                                            gm_l75 = t855;
                                        }
                                    }
gm_lb103:;
                                    goto gm_lb101;
                                }
gm_lb102:;
                                {
                                    void * t856 = gm_l0;
                                    gm_tl874t2atnlh3 t857 = gm_l1;
                                    gm_b16_8 t858;
                                    GM_ST(void *, (uint8_t *)&t858, (void *)(gm_so6lu2e8ofi9v));
                                    GM_ST(uintptr_t, (uint8_t *)&t858 + 8, (uintptr_t)(68));
                                    gm_t76123gfet73g t859;
                                    gm_f_trap_qh84l9d((void *)&t859, (void *)NULL, cx, NULL, t856, t857, t858);
                                    if (gm_unw.kind) {
                                        goto gm_ll124;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t859);
                                    goto gm_fdone;
                                }
                            }
gm_lb101:;
                            goto gm_lb99;
                        }
gm_lb100:;
                        {
                            void * t860 = gm_l0;
                            gm_tl874t2atnlh3 t861 = gm_l1;
                            gm_b16_8 t862;
                            GM_ST(void *, (uint8_t *)&t862, (void *)(gm_scqqkvgm1j3cs));
                            GM_ST(uintptr_t, (uint8_t *)&t862 + 8, (uintptr_t)(64));
                            gm_t76123gfet73g t863;
                            gm_f_trap_qh84l9d((void *)&t863, (void *)NULL, cx, NULL, t860, t861, t862);
                            if (gm_unw.kind) {
                                goto gm_ll124;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t863);
                            goto gm_fdone;
                        }
                    }
gm_lb99:;
                    goto gm_lb1;
                }
gm_lb98:;
            }
            {
                {
                    uint8_t t864 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t865 = (uint8_t)(t864 == ((uint8_t)59ULL));
                    if (!t865) {
                        goto gm_lb108;
                    }
                    uint8_t t866 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 4));
                    gm_l80 = t866;
                    {
                        {
                            void * t867 = gm_l0;
                            gm_t88rcucg1b7uk t868 = gm_l4;
                            gm_f_kind_htv6093((void *)&gm_l120, t867, GM_CONV(gm_csguankko4lmhd, t868));
                            uint8_t t869 = GM_LD(uint8_t, (((uint8_t *)&gm_l120) + 0));
                            uint8_t t870 = (uint8_t)(t869 == ((uint8_t)11ULL));
                            if (!t870) {
                                goto gm_lb110;
                            }
                            uint64_t t871 = GM_LD(uint64_t, (((uint8_t *)&gm_l120) + 8));
                            gm_l81 = t871;
                            gm_t88rcucg1b7uk t872 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l120) + 8) + 8));
                            gm_l82 = t872;
                            void * t873 = gm_l0;
                            gm_t88rcucg1b7uk t874 = gm_l82;
                            uint64_t t875 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t873, t874);
                            if (gm_unw.kind) {
                                goto gm_ll124;
                            }
                            uint64_t t876 = gm_f_us_cuv01fp(t875);
                            gm_l83 = t876;
                            uint8_t t877 = gm_l80;
                            uint64_t t878 = (uint64_t)t877;
                            uint64_t t879 = gm_f_us_cuv01fp(t878);
                            gm_l84 = t879;
                            uint64_t t880 = gm_l84;
                            gm_l86 = t880;
                            uint64_t t881 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            gm_l85 = t881;
                            {
                                for (;;) {
                                    uint64_t t882 = gm_l86;
                                    uint64_t t883 = gm_l85;
                                    uint8_t t884 = (t882 < t883);
                                    if (!t884) {
                                        goto gm_lb111;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t885 = gm_l86;
                                                gm_l87 = t885;
                                                void * t886 = gm_l0;
                                                void * t887 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                uint64_t t888 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                uint64_t t889 = gm_l87;
                                                gm_b16_8 t890 = GM_LD(gm_b16_8, (((uint8_t *)t887) + (uintptr_t)t889 * 16));
                                                gm_b16_8 t891 = GM_LD(gm_b16_8, ((uint8_t *)&t890));
                                                uint64_t t892 = gm_f_get_u64_tgpb2vh(t886, t891);
                                                uint64_t t893 = gm_f_us_cuv01fp(t892);
                                                gm_l88 = t893;
                                                uint64_t t894 = gm_l88;
                                                uint64_t t895 = gm_l84;
                                                uint64_t t896 = gm_l81;
                                                uint64_t t897 = gm_f_us_cuv01fp(t896);
                                                uint64_t r898; bool o899 = __builtin_mul_overflow(t895, t897, &r898);
                                                if (o899) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 126, 25);
                                                uint64_t t900 = r898;
                                                uint8_t t901 = (t894 >= t900);
                                                if (t901) {
                                                    void * t902 = gm_l0;
                                                    gm_tl874t2atnlh3 t903 = gm_l1;
                                                    gm_b16_8 t904;
                                                    GM_ST(void *, (uint8_t *)&t904, (void *)(gm_ssvci9220kuoj));
                                                    GM_ST(uintptr_t, (uint8_t *)&t904 + 8, (uintptr_t)(44));
                                                    gm_t76123gfet73g t905;
                                                    gm_f_trap_qh84l9d((void *)&t905, (void *)NULL, cx, NULL, t902, t903, t904);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll124;
                                                    }
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t905);
                                                    goto gm_fdone;
                                                }
                                                void * t906 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                                uint64_t t907 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                                uint64_t t908 = gm_l88;
                                                uint64_t t909 = gm_l81;
                                                uint64_t t910 = gm_f_us_cuv01fp(t909);
                                                if (t910 == 0) gm_trap("division by zero", gm_srcns60k96jj1mt, 127, 26);
                                                uint64_t t911 = (uint64_t)(t908 / t910);
                                                if ((uintptr_t)t911 >= (uintptr_t)(t907)) gm_trap_index((uintptr_t)t911, t907, gm_srcns60k96jj1mt, 127, 24);
                                                gm_b16_8 t912 = GM_LD(gm_b16_8, (((uint8_t *)t906) + (uintptr_t)t911 * 16));
                                                gm_l89 = t912;
                                                uint64_t t913 = gm_l88;
                                                uint64_t t914 = gm_l81;
                                                uint64_t t915 = gm_f_us_cuv01fp(t914);
                                                if (t915 == 0) gm_trap("division by zero", gm_srcns60k96jj1mt, 128, 22);
                                                uint64_t t916 = (uint64_t)(t913 % t915);
                                                gm_l90 = t916;
                                                void * t917 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                uint64_t t918 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                uint64_t t919 = gm_l87;
                                                uint64_t t920 = gm_l84;
                                                uint64_t r921; bool o922 = __builtin_sub_overflow(t919, t920, &r921);
                                                if (o922) gm_trap("integer overflow in `-`", gm_srcns60k96jj1mt, 129, 22);
                                                uint64_t t923 = r921;
                                                uint64_t t924 = gm_l83;
                                                uint64_t r925; bool o926 = __builtin_mul_overflow(t923, t924, &r925);
                                                if (o926) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 129, 21);
                                                uint64_t t927 = r925;
                                                uint64_t t928 = gm_l87;
                                                uint64_t t929 = gm_l84;
                                                uint64_t r930; bool o931 = __builtin_sub_overflow(t928, t929, &r930);
                                                if (o931) gm_trap("integer overflow in `-`", gm_srcns60k96jj1mt, 129, 38);
                                                uint64_t t932 = r930;
                                                uint64_t r933; bool o934 = __builtin_add_overflow(t932, ((uint64_t)1ULL), &r933);
                                                if (o934) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 129, 38);
                                                uint64_t t935 = r933;
                                                uint64_t t936 = gm_l83;
                                                uint64_t r937; bool o938 = __builtin_mul_overflow(t935, t936, &r937);
                                                if (o938) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 129, 37);
                                                uint64_t t939 = r937;
                                                uint64_t t940 = (uintptr_t)t927;
                                                uint64_t t941 = (uintptr_t)t939;
                                                if (t940 > t941 || t941 > (uintptr_t)t918) gm_trap_slice(t940, t941, t918, gm_srcns60k96jj1mt, 129, 17);
                                                uint64_t t942 = ((uintptr_t)t939) - (uintptr_t)t927;
                                                gm_b16_8 t943;
                                                GM_ST(void *, (uint8_t *)&t943, (void *)(((uint8_t *)t917 + (uintptr_t)t927 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t943 + 8, (uintptr_t)(t942));
                                                void * t944 = GM_LD(void *, ((uint8_t *)&gm_l89));
                                                uint64_t t945 = GM_LD(uint64_t, (((uint8_t *)&gm_l89) + 8));
                                                uint64_t t946 = gm_l90;
                                                uint64_t t947 = gm_l83;
                                                uint64_t r948; bool o949 = __builtin_mul_overflow(t946, t947, &r948);
                                                if (o949) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 129, 71);
                                                uint64_t t950 = r948;
                                                uint64_t t951 = gm_l90;
                                                uint64_t r952; bool o953 = __builtin_add_overflow(t951, ((uint64_t)1ULL), &r952);
                                                if (o953) gm_trap("integer overflow in `+`", gm_srcns60k96jj1mt, 129, 80);
                                                uint64_t t954 = r952;
                                                uint64_t t955 = gm_l83;
                                                uint64_t r956; bool o957 = __builtin_mul_overflow(t954, t955, &r956);
                                                if (o957) gm_trap("integer overflow in `*`", gm_srcns60k96jj1mt, 129, 79);
                                                uint64_t t958 = r956;
                                                uint64_t t959 = (uintptr_t)t950;
                                                uint64_t t960 = (uintptr_t)t958;
                                                if (t959 > t960 || t960 > (uintptr_t)t945) gm_trap_slice(t959, t960, t945, gm_srcns60k96jj1mt, 129, 67);
                                                uint64_t t961 = ((uintptr_t)t958) - (uintptr_t)t950;
                                                gm_b16_8 t962;
                                                GM_ST(void *, (uint8_t *)&t962, (void *)(((uint8_t *)t944 + (uintptr_t)t950 * 1)));
                                                GM_ST(uintptr_t, (uint8_t *)&t962 + 8, (uintptr_t)(t961));
                                                gm_b16_8 t963 = GM_LD(gm_b16_8, ((uint8_t *)&t962));
                                                gm_f_copy_from_f7j6p05(t943, t963);
                                                goto gm_lb114;
                                            }
gm_lb115:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 124, 13);
                                        }
gm_lb114:;
                                    }
gm_lb113:;
                                    uint64_t t964 = gm_l86;
                                    uint64_t r965; bool o966 = __builtin_add_overflow(t964, ((uint64_t)1ULL), &r965);
                                    uint64_t t967 = r965;
                                    gm_l86 = t967;
                                }
                            }
gm_lb111:;
                            goto gm_lb109;
                        }
gm_lb110:;
                        {
                            void * t968 = gm_l0;
                            gm_tl874t2atnlh3 t969 = gm_l1;
                            gm_b16_8 t970;
                            GM_ST(void *, (uint8_t *)&t970, (void *)(gm_s1tv0n9hk7497));
                            GM_ST(uintptr_t, (uint8_t *)&t970 + 8, (uintptr_t)(57));
                            gm_t76123gfet73g t971;
                            gm_f_trap_qh84l9d((void *)&t971, (void *)NULL, cx, NULL, t968, t969, t970);
                            if (gm_unw.kind) {
                                goto gm_ll124;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t971);
                            goto gm_fdone;
                        }
                    }
gm_lb109:;
                    goto gm_lb1;
                }
gm_lb108:;
            }
            {
                {
                    uint8_t t972 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t973 = (uint8_t)(t972 == ((uint8_t)60ULL));
                    if (!t973) {
                        goto gm_lb116;
                    }
                    gm_l92 = ((uint64_t)0ULL);
                    uint64_t t974 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    gm_l91 = t974;
                    {
                        for (;;) {
                            uint64_t t975 = gm_l92;
                            uint64_t t976 = gm_l91;
                            uint8_t t977 = (t975 < t976);
                            if (!t977) {
                                goto gm_lb117;
                            }
                            {
                                {
                                    {
                                        uint64_t t978 = gm_l92;
                                        gm_l93 = t978;
                                        void * t979 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t980 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t980)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t980, gm_srcns60k96jj1mt, 134, 25);
                                        void * t981 = GM_LD(void *, (((uint8_t *)t979) + (uintptr_t)((uint64_t)1ULL) * 16));
                                        uint64_t t982 = GM_LD(uint64_t, ((((uint8_t *)t979) + (uintptr_t)((uint64_t)1ULL) * 16) + 8));
                                        uint64_t t983 = gm_l93;
                                        if ((uintptr_t)t983 >= (uintptr_t)(t982)) gm_trap_index((uintptr_t)t983, t982, gm_srcns60k96jj1mt, 134, 25);
                                        uint8_t t984 = GM_LD(uint8_t, (((uint8_t *)t981) + (uintptr_t)t983 * 1));
                                        uint64_t t985 = (uint64_t)t984;
                                        uint64_t t986 = gm_f_us_cuv01fp(t985);
                                        gm_l94 = t986;
                                        void * t987 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                        uint64_t t988 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint64_t t989 = gm_l93;
                                        uint64_t t990 = gm_l94;
                                        uint64_t t991 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint8_t t992 = (t990 < t991);
                                        if (t992) {
                                            void * t993 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                            uint64_t t994 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t994)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t994, gm_srcns60k96jj1mt, 135, 43);
                                            void * t995 = GM_LD(void *, (((uint8_t *)t993) + (uintptr_t)((uint64_t)0ULL) * 16));
                                            uint64_t t996 = GM_LD(uint64_t, ((((uint8_t *)t993) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                                            uint64_t t997 = gm_l94;
                                            if ((uintptr_t)t997 >= (uintptr_t)(t996)) gm_trap_index((uintptr_t)t997, t996, gm_srcns60k96jj1mt, 135, 43);
                                            uint8_t t998 = GM_LD(uint8_t, (((uint8_t *)t995) + (uintptr_t)t997 * 1));
                                            gm_l121 = t998;
                                        } else {
                                            gm_l121 = ((uint8_t)0ULL);
                                        }
                                        uint8_t t999 = gm_l121;
                                        GM_ST(uint8_t, (((uint8_t *)t987) + (uintptr_t)t989 * 1), t999);
                                        goto gm_lb120;
                                    }
gm_lb121:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 133, 13);
                                }
gm_lb120:;
                            }
gm_lb119:;
                            uint64_t t1000 = gm_l92;
                            uint64_t r1001; bool o1002 = __builtin_add_overflow(t1000, ((uint64_t)1ULL), &r1001);
                            uint64_t t1003 = r1001;
                            gm_l92 = t1003;
                        }
                    }
gm_lb117:;
                    goto gm_lb1;
                }
gm_lb116:;
                {
                    void * t1004 = gm_l0;
                    gm_tl874t2atnlh3 t1005 = gm_l1;
                    gm_b16_8 t1006;
                    GM_ST(void *, (uint8_t *)&t1006, (void *)(gm_s5e5797b1jurs));
                    GM_ST(uintptr_t, (uint8_t *)&t1006 + 8, (uintptr_t)(19));
                    gm_t76123gfet73g t1007;
                    gm_f_unsupported_70vvk1e((void *)&t1007, (void *)NULL, cx, NULL, t1004, t1005, t1006);
                    if (gm_unw.kind) {
                        goto gm_ll124;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t1007);
                    goto gm_fdone;
                }
gm_lb122:;
                gm_trap("no match arm matched the scrutinee", gm_srcns60k96jj1mt, 7, 5);
            }
        }
        goto gm_ls1008;
gm_ll124:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741824) { gm_unw.kind = GM_NONE; goto gm_lb1; }
        goto gm_lad;
gm_ls1008:;
gm_lb1:;
    }
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
