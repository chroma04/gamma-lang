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
/* A mask (`#simd [N]bool`, a byte 0 or 1 per lane) of 16 lanes or more is read as bits,
 * 16 lanes at a time, with a byte movemask where the target has one (cgen/vector.gm). */
#if defined(__SSE2__) && !defined(__FILC__)
#define GM_MASK_BITS 1
typedef char gm_c16 __attribute__((vector_size(16)));
#endif
/* The value v as C type T of the same size: a blob as its mirror or back. */
#define GM_CONV(T, v) ({ union { __typeof__(v) s; T d; } gm_cv_u_; gm_cv_u_.s = (v); gm_cv_u_.d; })
/* Round half to even. The MinGW C library lacks roundeven; rint does it in the default
 * rounding mode, which programs never change. */
/* The rounding of a float to a whole number (for a conversion to an integer) without the C
 * library, which a freestanding program lacks and whose functions a target without
 * instructions for it would call. Below 2^52 in magnitude a double converts to a 64-bit
 * integer exactly once its fraction is dropped; above, and for infinities and NaN, it is
 * whole. (The sign of a zero result may differ from the C library's, which no conversion to
 * an integer sees.) */
static inline double gm_trunc_f64(double x) { return x > -0x1p52 && x < 0x1p52 ? (double)(int64_t)x : x; }
static inline double gm_floor_f64(double x) {
    double t = gm_trunc_f64(x);
    return t > x ? t - 1 : t;
}
static inline double gm_ceil_f64(double x) {
    double t = gm_trunc_f64(x);
    return t < x ? t + 1 : t;
}
static inline double gm_roundeven_f64(double x) {
    double t = gm_trunc_f64(x), d = x - t; /* exact */
    double s = x < 0 ? -1 : 1;
    if (d * s > 0.5 || (d * s == 0.5 && (int64_t)t % 2 != 0)) t += s;
    return t;
}
#if defined(GM_FREESTANDING)
#define GM_TRUNC(x) gm_trunc_f64(x)
#define GM_FLOOR(x) gm_floor_f64(x)
#define GM_CEIL(x) gm_ceil_f64(x)
#define GM_ROUNDEVEN(x) gm_roundeven_f64(x)
#else
#define GM_TRUNC(x) __builtin_trunc(x)
#define GM_FLOOR(x) __builtin_floor(x)
#define GM_CEIL(x) __builtin_ceil(x)
#ifdef _WIN32
#define GM_ROUNDEVEN(x) __builtin_rint(x)
#else
#define GM_ROUNDEVEN(x) __builtin_roundeven(x)
#endif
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
/* Whether the program is built with AddressSanitizer (gcc defines the first, Clang has the
   feature test). */
#if defined(__SANITIZE_ADDRESS__)
#define GM_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define GM_ASAN 1
#endif
#endif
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
#ifdef GM_ASAN
    /* For AddressSanitizer: the fiber's stack, and the stack of the code that ran it last,
       to which it switches back. */
    const void *stack_lo, *from_lo;
    size_t stack_len, from_len;
#endif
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
/* The position of the caller on the running stack: its frame address. Not the address of a
   local, which AddressSanitizer's use-after-return checks move to a fake stack. */
GM_API uintptr_t gm_stack_position(void);
/* How many times their usual size the program's stack frames are: AddressSanitizer puts
   guard zones around locals. */
GM_API uint32_t gm_frame_scale(void);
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
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { int64_t f0; uint8_t f1; uint8_t pe[7]; } gm_t913bb735pvt5;
typedef struct { unsigned __int128 f0; uint8_t f1; uint8_t pe[15]; } gm_t9p38b040grms;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { __int128 f0; uint8_t f1; uint8_t pe[15]; } gm_ta24rd13gupia;
typedef struct { uint32_t a[1]; } gm_tdvq40fmif5j0;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t913bb735pvt5) == 16 && _Alignof(gm_t913bb735pvt5) == 8 && offsetof(gm_t913bb735pvt5, f0) == 0 && offsetof(gm_t913bb735pvt5, f1) == 8, "layout of `?i64`");
_Static_assert(sizeof(gm_t9p38b040grms) == 32 && _Alignof(gm_t9p38b040grms) == 16 && offsetof(gm_t9p38b040grms, f0) == 0 && offsetof(gm_t9p38b040grms, f1) == 16, "layout of `?u128`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta24rd13gupia) == 32 && _Alignof(gm_ta24rd13gupia) == 16 && offsetof(gm_ta24rd13gupia, f0) == 0 && offsetof(gm_ta24rd13gupia, f1) == 16, "layout of `?i128`");
_Static_assert(sizeof(gm_tdvq40fmif5j0) == 4 && _Alignof(gm_tdvq40fmif5j0) == 4 && offsetof(gm_tdvq40fmif5j0, a) == 0, "layout of `[1]u32`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; } gm_td7pkamr64l0c;
typedef struct { gm_trqfvmjtt4sij f0; uint32_t f1; uint8_t pe[4]; } gm_tfqiukge1b9q0;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
_Static_assert(sizeof(gm_td7pkamr64l0c) == 80 && _Alignof(gm_td7pkamr64l0c) == 8 && offsetof(gm_td7pkamr64l0c, f0) == 0 && offsetof(gm_td7pkamr64l0c, f1) == 40, "layout of `(q: List(u32), r: List(u32))`");
_Static_assert(sizeof(gm_tfqiukge1b9q0) == 48 && _Alignof(gm_tfqiukge1b9q0) == 8 && offsetof(gm_tfqiukge1b9q0, f0) == 0 && offsetof(gm_tfqiukge1b9q0, f1) == 40, "layout of `(q: List(u32), r: u32)`");
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; } gm_tngtuiuskn938;
_Static_assert(sizeof(gm_tngtuiuskn938) == 96 && _Alignof(gm_tngtuiuskn938) == 8 && offsetof(gm_tngtuiuskn938, f0) == 0 && offsetof(gm_tngtuiuskn938, f1) == 48, "layout of `Rat`");
struct gm_fr_abs_v7cf214 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* r */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_add_420lj6o {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_bit_and_3tgam8m {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_bit_or_j1tdrhl {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_bit_xor_tmvdnad {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_bits128_jigkui4 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    unsigned __int128 ret;
};
struct gm_fr_bits_lr3of4i {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    uint64_t ret;
};
struct gm_fr_bitwise_f0f970e {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* a */
    gm_tbci5ospk5nnn l2; /* b */
    gm_trqfvmjtt4sij l4; /* x */
    gm_trqfvmjtt4sij l5; /* y */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_cmp_i1knrgu {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    int32_t ret;
};
struct gm_fr_copy_pmkg67r {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_trqfvmjtt4sij l1; /* l */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_digit_value_8ogbrqp {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_div_f0qrfbr {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    gm_tbci5ospk5nnn l2; /* q */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_div_floor_u3mfihk {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    gm_tbci5ospk5nnn l2; /* q */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_div_mod_floor_eqv1ila {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    gm_tbci5ospk5nnn l2; /* q */
    gm_tbci5ospk5nnn l3; /* r */
    gm_tngtuiuskn938 ret;
};
struct gm_fr_div_rem_sc09dcc {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    gm_trqfvmjtt4sij l2; /* q */
    gm_trqfvmjtt4sij l3; /* r */
    gm_tngtuiuskn938 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_eq_60fjn21 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    uint8_t ret;
};
struct gm_fr_extend_7hs67uj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_from_i128_1n0s49q {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* r */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_from_twos_hcopd4d {
    gm_frame h;
    gm_trqfvmjtt4sij l0; /* t */
    gm_trqfvmjtt4sij l1; /* l */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_from_u128_gl5fk0t {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* l */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_from_u64_ud13q5v {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* l */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_gcd_iabkui0 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    gm_trqfvmjtt4sij l2; /* x */
    gm_trqfvmjtt4sij l3; /* y */
    gm_trqfvmjtt4sij l4; /* r */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_is_even_3kgcpjs {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    uint8_t ret;
};
struct gm_fr_is_negative_k87pp3n {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    uint8_t ret;
};
struct gm_fr_is_positive_su660ab {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    uint8_t ret;
};
struct gm_fr_is_zero_8tcct9o {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    uint8_t ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mag_add_eq1gkek {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* r */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mag_cmp_s39veq6 {
    gm_frame h;
    int32_t ret;
};
struct gm_fr_mag_divrem_09qfqaq {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* r */
    gm_trqfvmjtt4sij l3; /* q */
    gm_trqfvmjtt4sij l5; /* rl */
    gm_trqfvmjtt4sij l9; /* v */
    gm_trqfvmjtt4sij l10; /* u */
    gm_trqfvmjtt4sij l11; /* q */
    gm_trqfvmjtt4sij l32; /* r */
    gm_td7pkamr64l0c ret;
};
struct gm_fr_mag_divrem_small_1qs5pmr {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* q */
    gm_tfqiukge1b9q0 ret;
};
struct gm_fr_mag_inc_ku3vbu2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mag_low_bits_set_mr405qt {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_mag_mul_if5s38k {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* r */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mag_shl_5df643p {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* r */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mag_shr_lfje1ah {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* r */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mag_sub_ro7ahl7 {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* r */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mag_to_u128_f843dal {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_t9p38b040grms ret;
};
struct gm_fr_make_r4pbu77 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* m */
    gm_trqfvmjtt4sij l2; /* l */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_mul_nfj5rjv {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_neg_agd5c5k {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* r */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_parse_fbta82r {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* kept */
    gm_trqfvmjtt4sij l9; /* l */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_pow_mhlb5fr {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* base */
    gm_tbci5ospk5nnn l2; /* result */
    gm_tbci5ospk5nnn l3; /* sq */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rem_ib4l1vl {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    gm_tbci5ospk5nnn l2; /* r */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_reserve_8hbo1q9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_shl_qqecl81 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_shl_small_pijgvpq {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* r */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_shr_4jp99a9 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_trqfvmjtt4sij l2; /* m */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_signed_add_ek0dpmo {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_sub_pktm5cr {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_to_decimal_8bshn5b {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_to_i128_o7ud1ue {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_ta24rd13gupia ret;
};
struct gm_fr_to_i64_4cgpvak {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_t913bb735pvt5 ret;
};
struct gm_fr_to_twos_475ok28 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_trqfvmjtt4sij l2; /* r */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_to_u128_haka99r {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_t9p38b040grms ret;
};
struct gm_fr_to_u64_m01t1da {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_trim_8rdppmk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_eoppkeo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_6r0n90c {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_cfkbroh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_decimal_ke367ab {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_trqfvmjtt4sij l2; /* chunks */
    gm_tfqiukge1b9q0 l4; /* qr */
    gm_b0_1 ret;
};
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_zeros_h0vjgnm {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* l */
    gm_trqfvmjtt4sij ret;
};
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) void gm_f_abs_v7cf214(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_abs_v7cf214_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_add_420lj6o(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_add_420lj6o_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_bit_and_3tgam8m(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_bit_and_3tgam8m_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_bit_or_j1tdrhl(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_bit_or_j1tdrhl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_bit_xor_tmvdnad(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_bit_xor_tmvdnad_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0);
__attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4_c(gm_tbci5ospk5nnn a0);
__attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0);
__attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i_c(gm_tbci5ospk5nnn a0);
__attribute__((aligned(4))) void gm_f_bitwise_f0f970e(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0, const void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_bitwise_f0f970e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0, const void * a1, const void * a2);
inline __attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu(const void * a0, const void * a1);
__attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu_c(gm_tbci5ospk5nnn a0, gm_tbci5ospk5nnn a1);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) uint32_t gm_f_digit_value_8ogbrqp(uint8_t a0);
inline __attribute__((aligned(4))) void gm_f_div_f0qrfbr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_div_f0qrfbr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_div_floor_u3mfihk(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_div_floor_u3mfihk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_mod_floor_eqv1ila(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_mod_floor_eqv1ila_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_rem_sc09dcc(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_rem_sc09dcc_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_rem_sc09dcc_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_rem_sc09dcc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21_c(gm_tbci5ospk5nnn a0, gm_tbci5ospk5nnn a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
__attribute__((aligned(4))) void gm_f_from_twos_hcopd4d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_from_twos_hcopd4d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
__attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
__attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_gcd_iabkui0(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_gcd_iabkui0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_even_3kgcpjs(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_even_3kgcpjs_c(gm_tbci5ospk5nnn a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_k87pp3n(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_negative_k87pp3n_c(gm_tbci5ospk5nnn a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_positive_su660ab(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_positive_su660ab_c(gm_tbci5ospk5nnn a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_8tcct9o(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_zero_8tcct9o_c(gm_tbci5ospk5nnn a0);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_mag_add_eq1gkek(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_mag_add_eq1gkek_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_mag_add_eq1gkek_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_mag_add_eq1gkek_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) int32_t gm_f_mag_cmp_s39veq6(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_mag_divrem_09qfqaq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_mag_divrem_09qfqaq_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_mag_divrem_09qfqaq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_mag_divrem_09qfqaq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_mag_divrem_small_1qs5pmr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_mag_divrem_small_1qs5pmr_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_mag_divrem_small_1qs5pmr_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_mag_divrem_small_1qs5pmr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_mag_inc_ku3vbu2(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_mag_inc_ku3vbu2_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_mag_inc_ku3vbu2_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_mag_inc_ku3vbu2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_mag_low_bits_set_mr405qt(gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_mag_mul_if5s38k(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_mag_mul_if5s38k_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_mag_mul_if5s38k_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_mag_mul_if5s38k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_mag_shl_5df643p(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_mag_shl_5df643p_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_mag_shl_5df643p_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_mag_shl_5df643p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_mag_shr_lfje1ah(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_mag_shr_lfje1ah_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_mag_shr_lfje1ah_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_mag_shr_lfje1ah_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_mag_sub_ro7ahl7(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_mag_sub_ro7ahl7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_mag_to_u128_f843dal(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_t9p38b040grms gm_f_mag_to_u128_f843dal_c(gm_tbci5ospk5nnn a0);
inline __attribute__((aligned(4))) void gm_f_make_r4pbu77(void *gm_out, uint8_t a0, const void * a1);
__attribute__((aligned(4))) gm_tbci5ospk5nnn gm_f_make_r4pbu77_c(uint8_t a0, gm_trqfvmjtt4sij a1);
inline __attribute__((aligned(4))) void gm_f_mul_nfj5rjv(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_mul_nfj5rjv_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_mul_nfj5rjv_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_mul_nfj5rjv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_parse_fbta82r(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_parse_fbta82r_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_parse_fbta82r_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_parse_fbta82r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_pow_mhlb5fr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_pow_mhlb5fr_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_pow_mhlb5fr_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_pow_mhlb5fr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_shl_small_pijgvpq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_shl_small_pijgvpq_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_shl_small_pijgvpq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_shl_small_pijgvpq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_shr_4jp99a9(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_shr_4jp99a9_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_shr_4jp99a9_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_shr_4jp99a9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_signed_add_ek0dpmo(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint8_t a0, gm_b16_8 a1, uint8_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_signed_add_ek0dpmo_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint8_t a0, gm_b16_8 a1, uint8_t a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_to_i128_o7ud1ue(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_ta24rd13gupia gm_f_to_i128_o7ud1ue_c(gm_tbci5ospk5nnn a0);
inline __attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_to_i64_4cgpvak(const void * a0);
__attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_to_i64_4cgpvak_c(gm_tbci5ospk5nnn a0);
__attribute__((aligned(4))) void gm_f_to_twos_475ok28(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_to_twos_475ok28_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_to_u128_haka99r(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_t9p38b040grms gm_f_to_u128_haka99r_c(gm_tbci5ospk5nnn a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_m01t1da(const void * a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_m01t1da_c(gm_tbci5ospk5nnn a0);
__attribute__((aligned(4))) void gm_f_trim_8rdppmk(void * a0);
inline __attribute__((aligned(4))) void gm_f_truncate_eoppkeo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6r0n90c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6r0n90c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cfkbroh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cfkbroh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_e55tuqo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_e55tuqo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_zeros_h0vjgnm(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_zeros_h0vjgnm_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_zeros_h0vjgnm_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_zeros_h0vjgnm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s5gbgbdradbg1[25];
extern const uint8_t gm_s76hci78s6ds4[6];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclv3pj5es0f8o[];
extern const char gm_srcrgc9bkquf6nr[];
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplp0kc3a3fekq4;
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
}
inline __attribute__((aligned(4))) void gm_f_abs_v7cf214(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_abs_v7cf214 F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_copy_pmkg67r((void *)&F.l1, (void *)NULL, cx, NULL, &t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    GM_ST(uint8_t, ((uint8_t *)&F.l1), ((uint8_t)0));
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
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
inline __attribute__((aligned(4))) void gm_f_abs_v7cf214_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_abs_v7cf214 F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_copy_pmkg67r_sso7d0d((void *)&F.l1, (void *)NULL, cx, NULL, &t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    GM_ST(uint8_t, ((uint8_t *)&F.l1), ((uint8_t)0));
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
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
inline __attribute__((aligned(4))) void gm_f_add_420lj6o(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_add_420lj6o F;
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)a1));
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_f_signed_add_ek0dpmo((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t2, t4, t5, t7);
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
inline __attribute__((aligned(4))) void gm_f_add_420lj6o_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_add_420lj6o F;
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)a1));
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_f_signed_add_ek0dpmo_sso7d0d((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t2, t4, t5, t7);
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
inline __attribute__((aligned(4))) void gm_f_bit_and_3tgam8m(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_bit_and_3tgam8m F;
    GM_STACK_CHECK(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_t9qkh0rsooc8d t2;
    GM_ST(uint8_t, ((uint8_t *)&t2 + 0), ((uint8_t)0ULL));
    gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l0));
    gm_tbci5ospk5nnn t4 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
    gm_f_bitwise_f0f970e((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t2, &t3, &t4);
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
inline __attribute__((aligned(4))) void gm_f_bit_and_3tgam8m_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_bit_and_3tgam8m F;
    GM_STACK_CHECK(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_t9qkh0rsooc8d t2;
    GM_ST(uint8_t, ((uint8_t *)&t2 + 0), ((uint8_t)0ULL));
    gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l0));
    gm_tbci5ospk5nnn t4 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
    gm_f_bitwise_f0f970e_sso7d0d((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t2, &t3, &t4);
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
inline __attribute__((aligned(4))) void gm_f_bit_or_j1tdrhl(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_bit_or_j1tdrhl F;
    GM_STACK_CHECK(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_t9qkh0rsooc8d t2;
    GM_ST(uint8_t, ((uint8_t *)&t2 + 0), ((uint8_t)1ULL));
    gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l0));
    gm_tbci5ospk5nnn t4 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
    gm_f_bitwise_f0f970e((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t2, &t3, &t4);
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
inline __attribute__((aligned(4))) void gm_f_bit_or_j1tdrhl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_bit_or_j1tdrhl F;
    GM_STACK_CHECK(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_t9qkh0rsooc8d t2;
    GM_ST(uint8_t, ((uint8_t *)&t2 + 0), ((uint8_t)1ULL));
    gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l0));
    gm_tbci5ospk5nnn t4 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
    gm_f_bitwise_f0f970e_sso7d0d((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t2, &t3, &t4);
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
inline __attribute__((aligned(4))) void gm_f_bit_xor_tmvdnad(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_bit_xor_tmvdnad F;
    GM_STACK_CHECK(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t9qkh0rsooc8d t2;
    GM_ST(uint8_t, ((uint8_t *)&t2 + 0), ((uint8_t)2ULL));
    gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
    gm_tbci5ospk5nnn t4 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
    gm_f_bitwise_f0f970e((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t2, &t3, &t4);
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
inline __attribute__((aligned(4))) void gm_f_bit_xor_tmvdnad_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_bit_xor_tmvdnad F;
    GM_STACK_CHECK(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t9qkh0rsooc8d t2;
    GM_ST(uint8_t, ((uint8_t *)&t2 + 0), ((uint8_t)2ULL));
    gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
    gm_tbci5ospk5nnn t4 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
    gm_f_bitwise_f0f970e_sso7d0d((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t2, &t3, &t4);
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
inline __attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cmp_i1knrgu F;
    int32_t gm_l2; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (!(t2 == t3));
    if (t4) {
        uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)a0));
        if (t5) {
            F.ret = ((int32_t)-1LL);
            goto gm_fret;
        }
        F.ret = ((int32_t)1LL);
        goto gm_fret;
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
    int32_t t10 = gm_f_mag_cmp_s39veq6(t7, t9);
    gm_l2 = t10;
    uint8_t t11 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t11) {
        int32_t t12 = gm_l2;
        if (t12 == ((int32_t)-2147483648LL)) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 360, 28);
        int32_t t13 = (int32_t)((uint32_t)0 - (uint32_t)t12);
        F.ret = t13;
        goto gm_fret;
    }
    int32_t t14 = gm_l2;
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_copy_pmkg67r F;
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_go2qg0b((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t3, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        uint8_t t7 = GM_LD(uint8_t, ((uint8_t *)a0));
        gm_trqfvmjtt4sij t8 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), t7);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t8);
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
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_copy_pmkg67r F;
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_go2qg0b_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_extend_7hs67uj_sso7d0d((void *)NULL, cx, NULL, t3, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        uint8_t t7 = GM_LD(uint8_t, ((uint8_t *)a0));
        gm_trqfvmjtt4sij t8 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), t7);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t8);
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
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0) {
    struct gm_fr_current_3k4dvai F;
    gm_t3mf58gv9kf3n gm_l0; /* self */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3mf58gv9kf3n t2 = gm_l0;
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0) {
    struct gm_fr_current_3k4dvai F;
    gm_t3mf58gv9kf3n gm_l0; /* self */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3mf58gv9kf3n t2 = gm_l0;
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0) {
    struct gm_fr_current_3k4dvai F;
    gm_t3mf58gv9kf3n gm_l0; /* self */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3mf58gv9kf3n t2 = gm_l0;
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_div_f0qrfbr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_div_f0qrfbr F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tngtuiuskn938 gm_l3;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l0));
        gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
        gm_f_div_rem_sc09dcc((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 48);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_div_f0qrfbr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_div_f0qrfbr F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tngtuiuskn938 gm_l3;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l0));
        gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
        gm_f_div_rem_sc09dcc_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 48);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_div_floor_u3mfihk(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_div_floor_u3mfihk F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tngtuiuskn938 gm_l3;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
        gm_f_div_mod_floor_eqv1ila((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 48);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_div_floor_u3mfihk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_div_floor_u3mfihk F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tngtuiuskn938 gm_l3;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
        gm_f_div_mod_floor_eqv1ila_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 48);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
    if (!t3) gm_trap("unwrap of null", gm_srcf5u59b6eh8ac, 97, 10);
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
    if (!t3) gm_trap("unwrap of null", gm_srcf5u59b6eh8ac, 97, 10);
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
inline __attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eq_60fjn21 F;
    GM_STACK_CHECK_SHALLOW(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l2;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = ((t2 == t3));
    if (t4) {
        gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
        gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
        int32_t t9 = gm_f_mag_cmp_s39veq6(t6, t8);
        uint8_t t10 = ((t9 == ((int32_t)0LL)));
        gm_l2 = t10;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_7hs67uj F;
    void * gm_l0; /* l */
    gm_b16_8 gm_l1; /* xs */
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
    uint64_t x9 = t5;
    uint64_t r7 = (uint64_t)(x9 - t6); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 98, 8);
    uint64_t t10 = r7;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t12 = (t10 < t11);
    if (t12) {
        void * t13 = gm_l0;
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t15 = gm_l1;
        gm_b0_1 t16 = gm_f_regrow_2onqfca((void *)NULL, cx, NULL, t13, t14, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, ((uint8_t *)t17));
        uint64_t t19 = gm_l2;
        uint64_t t20 = gm_l2;
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r22; bool o23 = __builtin_add_overflow(t20, t21, &r22);
        if (o23) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 102, 36);
        uint64_t t24 = r22;
        uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)t19;
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 4);
    }
    void * t28 = gm_l0;
    void * t29 = gm_l0;
    void * t30 = GM_LD(void *, ((uint8_t *)t29));
    uint64_t t31 = gm_l2;
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t r33; bool o34 = __builtin_add_overflow(t31, t32, &r33);
    if (o34) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 104, 30);
    uint64_t t35 = r33;
    uint64_t t36 = ((uintptr_t)t35) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
    GM_ST(gm_b16_8, ((uint8_t *)t28), t37);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_7hs67uj F;
    void * gm_l0; /* l */
    gm_b16_8 gm_l1; /* xs */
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
    uint64_t x9 = t5;
    uint64_t r7 = (uint64_t)(x9 - t6); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 98, 8);
    uint64_t t10 = r7;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t12 = (t10 < t11);
    if (t12) {
        void * t13 = gm_l0;
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t15 = gm_l1;
        gm_b0_1 t16 = gm_f_regrow_2onqfca_s3ehn79((void *)NULL, cx, NULL, t13, t14, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, ((uint8_t *)t17));
        uint64_t t19 = gm_l2;
        uint64_t t20 = gm_l2;
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r22; bool o23 = __builtin_add_overflow(t20, t21, &r22);
        if (o23) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 102, 36);
        uint64_t t24 = r22;
        uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)t19;
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 4);
    }
    void * t28 = gm_l0;
    void * t29 = gm_l0;
    void * t30 = GM_LD(void *, ((uint8_t *)t29));
    uint64_t t31 = gm_l2;
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t r33; bool o34 = __builtin_add_overflow(t31, t32, &r33);
    if (o34) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 104, 30);
    uint64_t t35 = r33;
    uint64_t t36 = ((uintptr_t)t35) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
    GM_ST(gm_b16_8, ((uint8_t *)t28), t37);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_7hs67uj F;
    void * gm_l0; /* l */
    gm_b16_8 gm_l1; /* xs */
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
    uint64_t x9 = t5;
    uint64_t r7 = (uint64_t)(x9 - t6); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 98, 8);
    uint64_t t10 = r7;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t12 = (t10 < t11);
    if (t12) {
        void * t13 = gm_l0;
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t15 = gm_l1;
        gm_b0_1 t16 = gm_f_regrow_2onqfca_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, ((uint8_t *)t17));
        uint64_t t19 = gm_l2;
        uint64_t t20 = gm_l2;
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r22; bool o23 = __builtin_add_overflow(t20, t21, &r22);
        if (o23) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 102, 36);
        uint64_t t24 = r22;
        uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)t19;
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 4);
    }
    void * t28 = gm_l0;
    void * t29 = gm_l0;
    void * t30 = GM_LD(void *, ((uint8_t *)t29));
    uint64_t t31 = gm_l2;
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t r33; bool o34 = __builtin_add_overflow(t31, t32, &r33);
    if (o34) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 104, 30);
    uint64_t t35 = r33;
    uint64_t t36 = ((uintptr_t)t35) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
    GM_ST(gm_b16_8, ((uint8_t *)t28), t37);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_7hs67uj F;
    void * gm_l0; /* l */
    gm_b16_8 gm_l1; /* xs */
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
    uint64_t x9 = t5;
    uint64_t r7 = (uint64_t)(x9 - t6); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 98, 8);
    uint64_t t10 = r7;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t12 = (t10 < t11);
    if (t12) {
        void * t13 = gm_l0;
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t15 = gm_l1;
        gm_b0_1 t16 = gm_f_regrow_2onqfca_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t17 = gm_l0;
        void * t18 = GM_LD(void *, ((uint8_t *)t17));
        uint64_t t19 = gm_l2;
        uint64_t t20 = gm_l2;
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r22; bool o23 = __builtin_add_overflow(t20, t21, &r22);
        if (o23) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 102, 36);
        uint64_t t24 = r22;
        uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)t19;
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 4);
    }
    void * t28 = gm_l0;
    void * t29 = gm_l0;
    void * t30 = GM_LD(void *, ((uint8_t *)t29));
    uint64_t t31 = gm_l2;
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t r33; bool o34 = __builtin_add_overflow(t31, t32, &r33);
    if (o34) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 104, 30);
    uint64_t t35 = r33;
    uint64_t t36 = ((uintptr_t)t35) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
    GM_ST(gm_b16_8, ((uint8_t *)t28), t37);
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
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0) {
    struct gm_fr_from_i128_1n0s49q F;
    __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 65u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        __int128 t2 = gm_l0;
        unsigned __int128 t3 = (t2 > ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) ? (unsigned __int128)t2 - (unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) : (unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) - (unsigned __int128)t2);
        gm_f_from_u128_gl5fk0t((void *)&F.l1, (void *)NULL, cx, NULL, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    __int128 t4 = gm_l0;
    uint8_t t5 = (t4 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
    GM_ST(uint8_t, ((uint8_t *)&F.l1), t5);
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0) {
    struct gm_fr_from_i128_1n0s49q F;
    __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 65u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        __int128 t2 = gm_l0;
        unsigned __int128 t3 = (t2 > ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) ? (unsigned __int128)t2 - (unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) : (unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) - (unsigned __int128)t2);
        gm_f_from_u128_gl5fk0t_sso7d0d((void *)&F.l1, (void *)NULL, cx, NULL, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    __int128 t4 = gm_l0;
    uint8_t t5 = (t4 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
    GM_ST(uint8_t, ((uint8_t *)&F.l1), t5);
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_even_3kgcpjs(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_even_3kgcpjs F;
    GM_STACK_CHECK_SHALLOW(&F, 38u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l1;
    uint64_t t2 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        void * t4 = GM_LD(void *, (((uint8_t *)a0) + 8));
        uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t5)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t5, gm_srclv3pj5es0f8o, 344, 57);
        uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t4) + (uintptr_t)((uint64_t)0ULL) * 4));
        uint32_t t7 = (uint32_t)(t6 & ((uint32_t)1ULL));
        uint8_t t8 = ((t7 == ((uint32_t)0ULL)));
        gm_l1 = t8;
    }
    uint8_t t9 = gm_l1;
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_k87pp3n(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_negative_k87pp3n F;
    GM_STACK_CHECK_SHALLOW(&F, 3u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_positive_su660ab(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_positive_su660ab F;
    GM_STACK_CHECK_SHALLOW(&F, 15u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l1;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    uint8_t t3 = (uint8_t)!t2;
    if (t3) {
        uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
        uint8_t t5 = (t4 > ((uint64_t)0ULL));
        gm_l1 = t5;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t6 = gm_l1;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_8tcct9o(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_zero_8tcct9o F;
    GM_STACK_CHECK_SHALLOW(&F, 11u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t3);
    goto gm_fdone;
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
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uvfu1k1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ijtp9lo();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uvfu1k1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ijtp9lo();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uvfu1k1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ijtp9lo();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_trqfvmjtt4sij *)gm_out) + 24), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_mag_inc_ku3vbu2(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_mag_inc_ku3vbu2 F;
    gm_b16_8 gm_l0; /* a */
    gm_tdvq40fmif5j0 gm_l1; /* one */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tdvq40fmif5j0 t2;
    GM_ST(uint32_t, ((uint8_t *)&t2 + 0), ((uint32_t)1ULL));
    gm_l1 = t2;
    gm_b16_8 t3 = gm_l0;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    uint64_t t5 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t6;
    GM_ST(void *, (uint8_t *)&t6, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(t5));
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_f_mag_add_eq1gkek((void *)&(*(gm_trqfvmjtt4sij *)gm_out), (void *)NULL, cx, NULL, t3, t7);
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
inline __attribute__((aligned(4))) void gm_f_mag_inc_ku3vbu2_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_mag_inc_ku3vbu2 F;
    gm_b16_8 gm_l0; /* a */
    gm_tdvq40fmif5j0 gm_l1; /* one */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tdvq40fmif5j0 t2;
    GM_ST(uint32_t, ((uint8_t *)&t2 + 0), ((uint32_t)1ULL));
    gm_l1 = t2;
    gm_b16_8 t3 = gm_l0;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    uint64_t t5 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t6;
    GM_ST(void *, (uint8_t *)&t6, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(t5));
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_f_mag_add_eq1gkek_s3ehn79((void *)&(*(gm_trqfvmjtt4sij *)gm_out), (void *)NULL, cx, NULL, t3, t7);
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
inline __attribute__((aligned(4))) void gm_f_mag_inc_ku3vbu2_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_mag_inc_ku3vbu2 F;
    gm_b16_8 gm_l0; /* a */
    gm_tdvq40fmif5j0 gm_l1; /* one */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tdvq40fmif5j0 t2;
    GM_ST(uint32_t, ((uint8_t *)&t2 + 0), ((uint32_t)1ULL));
    gm_l1 = t2;
    gm_b16_8 t3 = gm_l0;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    uint64_t t5 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t6;
    GM_ST(void *, (uint8_t *)&t6, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(t5));
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_f_mag_add_eq1gkek_s8bq5vr((void *)&(*(gm_trqfvmjtt4sij *)gm_out), (void *)NULL, cx, NULL, t3, t7);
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
inline __attribute__((aligned(4))) void gm_f_mag_inc_ku3vbu2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_mag_inc_ku3vbu2 F;
    gm_b16_8 gm_l0; /* a */
    gm_tdvq40fmif5j0 gm_l1; /* one */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tdvq40fmif5j0 t2;
    GM_ST(uint32_t, ((uint8_t *)&t2 + 0), ((uint32_t)1ULL));
    gm_l1 = t2;
    gm_b16_8 t3 = gm_l0;
    void * t4 = (void *)((uint8_t *)&gm_l1);
    uint64_t t5 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t6;
    GM_ST(void *, (uint8_t *)&t6, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(t5));
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_f_mag_add_eq1gkek_sso7d0d((void *)&(*(gm_trqfvmjtt4sij *)gm_out), (void *)NULL, cx, NULL, t3, t7);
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
inline __attribute__((aligned(4))) void gm_f_make_r4pbu77(void *gm_out, uint8_t a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_make_r4pbu77 F;
    uint8_t gm_l0; /* negative */
    GM_STACK_CHECK_SHALLOW(&F, 61u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    uint8_t gm_l3;
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&F.l1), 40);
    }
    void * t2 = (void *)((uint8_t *)&F.l2);
    gm_f_trim_8rdppmk(t2);
    uint8_t t3 = gm_l0;
    if (t3) {
        uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        uint8_t t5 = (t4 > ((uint64_t)0ULL));
        gm_l3 = t5;
    } else {
        gm_l3 = ((uint8_t)0);
    }
    {
        uint8_t t6 = gm_l3;
        gm_trqfvmjtt4sij t7 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), t6);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t7);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_mul_nfj5rjv(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_mul_nfj5rjv F;
    GM_STACK_CHECK(&F, 107u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    memcpy(&F.l1, a1, sizeof F.l1);
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    uint8_t t4 = (!(t2 == t3));
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_trqfvmjtt4sij t9;
    gm_f_mag_mul_if5s38k((void *)&t9, (void *)NULL, cx, NULL, t6, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t4, &t9);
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
inline __attribute__((aligned(4))) void gm_f_mul_nfj5rjv_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_mul_nfj5rjv F;
    GM_STACK_CHECK(&F, 107u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    memcpy(&F.l1, a1, sizeof F.l1);
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    uint8_t t4 = (!(t2 == t3));
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_trqfvmjtt4sij t9;
    gm_f_mag_mul_if5s38k_s3ehn79((void *)&t9, (void *)NULL, cx, NULL, t6, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t4, &t9);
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
inline __attribute__((aligned(4))) void gm_f_mul_nfj5rjv_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_mul_nfj5rjv F;
    GM_STACK_CHECK(&F, 107u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    memcpy(&F.l1, a1, sizeof F.l1);
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    uint8_t t4 = (!(t2 == t3));
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_trqfvmjtt4sij t9;
    gm_f_mag_mul_if5s38k_s8bq5vr((void *)&t9, (void *)NULL, cx, NULL, t6, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t4, &t9);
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
inline __attribute__((aligned(4))) void gm_f_mul_nfj5rjv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_mul_nfj5rjv F;
    GM_STACK_CHECK(&F, 107u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    memcpy(&F.l1, a1, sizeof F.l1);
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
    uint8_t t4 = (!(t2 == t3));
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_trqfvmjtt4sij t9;
    gm_f_mag_mul_if5s38k_sso7d0d((void *)&t9, (void *)NULL, cx, NULL, t6, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t4, &t9);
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
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_neg_agd5c5k F;
    GM_STACK_CHECK(&F, 61u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    uint8_t gm_l2;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l0));
        gm_f_copy_pmkg67r((void *)&F.l1, (void *)NULL, cx, NULL, &t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    uint8_t t4 = (uint8_t)!t3;
    if (t4) {
        uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)&F.l0) + 8) + 8));
        uint8_t t6 = (t5 > ((uint64_t)0ULL));
        gm_l2 = t6;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t7 = gm_l2;
    GM_ST(uint8_t, ((uint8_t *)&F.l1), t7);
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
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
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_neg_agd5c5k F;
    GM_STACK_CHECK(&F, 61u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    uint8_t gm_l2;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l0));
        gm_f_copy_pmkg67r_sso7d0d((void *)&F.l1, (void *)NULL, cx, NULL, &t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    uint8_t t4 = (uint8_t)!t3;
    if (t4) {
        uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)&F.l0) + 8) + 8));
        uint8_t t6 = (t5 > ((uint64_t)0ULL));
        gm_l2 = t6;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t7 = gm_l2;
    GM_ST(uint8_t, ((uint8_t *)&F.l1), t7);
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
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
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_one_08qg1op F;
    GM_STACK_CHECK(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_f_from_u64_ud13q5v_s3ehn79((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_one_08qg1op F;
    GM_STACK_CHECK(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_f_from_u64_ud13q5v_s8bq5vr((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_one_08qg1op F;
    GM_STACK_CHECK(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_f_from_u64_ud13q5v_sso7d0d((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, ((uint64_t)1ULL));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_push_im9d4ro F;
    void * gm_l0; /* l */
    uint32_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_d914i5u();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_2onqfca((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint32_t t15 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
    GM_ST(gm_b16_8, ((uint8_t *)t16), t22);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_push_im9d4ro F;
    void * gm_l0; /* l */
    uint32_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_d914i5u();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_2onqfca_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint32_t t15 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
    GM_ST(gm_b16_8, ((uint8_t *)t16), t22);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_push_im9d4ro F;
    void * gm_l0; /* l */
    uint32_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_d914i5u();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_2onqfca_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint32_t t15 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
    GM_ST(gm_b16_8, ((uint8_t *)t16), t22);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_push_im9d4ro F;
    void * gm_l0; /* l */
    uint32_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_d914i5u();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_2onqfca_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint32_t t15 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
    GM_ST(gm_b16_8, ((uint8_t *)t16), t22);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_t83rg2m F;
    void * gm_l0; /* l */
    uint8_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_ijtp9lo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_3cp9o8d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint8_t t15 = gm_l1;
    GM_ST(uint8_t, (((uint8_t *)t13) + (uintptr_t)t14 * 1), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
    GM_ST(gm_b16_8, ((uint8_t *)t16), t22);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_t83rg2m F;
    void * gm_l0; /* l */
    uint8_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_ijtp9lo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_3cp9o8d_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint8_t t15 = gm_l1;
    GM_ST(uint8_t, (((uint8_t *)t13) + (uintptr_t)t14 * 1), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
    GM_ST(gm_b16_8, ((uint8_t *)t16), t22);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_t83rg2m F;
    void * gm_l0; /* l */
    uint8_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_ijtp9lo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_3cp9o8d_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint8_t t15 = gm_l1;
    GM_ST(uint8_t, (((uint8_t *)t13) + (uintptr_t)t14 * 1), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
    GM_ST(gm_b16_8, ((uint8_t *)t16), t22);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_t83rg2m F;
    void * gm_l0; /* l */
    uint8_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_ijtp9lo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_3cp9o8d_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint8_t t15 = gm_l1;
    GM_ST(uint8_t, (((uint8_t *)t13) + (uintptr_t)t14 * 1), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
    GM_ST(gm_b16_8, ((uint8_t *)t16), t22);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_2onqfca F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_2onqfca F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_2onqfca F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_2onqfca F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_3cp9o8d F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)1ULL), ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_3cp9o8d F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)1ULL), ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_3cp9o8d F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)1ULL), ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_3cp9o8d F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)1ULL), ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_rem_ib4l1vl F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tngtuiuskn938 gm_l3;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
        gm_f_div_rem_sc09dcc((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 48), 48);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_rem_ib4l1vl F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tngtuiuskn938 gm_l3;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
        gm_f_div_rem_sc09dcc_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 48), 48);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_8hbo1q9 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    uint64_t x9 = t5;
    uint64_t r7 = (uint64_t)(x9 - t6); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_2onqfca((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_8hbo1q9 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    uint64_t x9 = t5;
    uint64_t r7 = (uint64_t)(x9 - t6); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_2onqfca_s3ehn79((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_8hbo1q9 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    uint64_t x9 = t5;
    uint64_t r7 = (uint64_t)(x9 - t6); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_2onqfca_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_8hbo1q9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_8hbo1q9 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    uint64_t x9 = t5;
    uint64_t r7 = (uint64_t)(x9 - t6); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_2onqfca_sso7d0d((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_shl_qqecl81 F;
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    uint64_t t5 = gm_l1;
    gm_trqfvmjtt4sij t6;
    gm_f_mag_shl_5df643p((void *)&t6, (void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t2, &t6);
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
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_shl_qqecl81 F;
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    uint64_t t5 = gm_l1;
    gm_trqfvmjtt4sij t6;
    gm_f_mag_shl_5df643p_s3ehn79((void *)&t6, (void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t2, &t6);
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
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_shl_qqecl81 F;
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    uint64_t t5 = gm_l1;
    gm_trqfvmjtt4sij t6;
    gm_f_mag_shl_5df643p_s8bq5vr((void *)&t6, (void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t2, &t6);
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
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_shl_qqecl81 F;
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 89u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    uint64_t t5 = gm_l1;
    gm_trqfvmjtt4sij t6;
    gm_f_mag_shl_5df643p_sso7d0d((void *)&t6, (void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t2, &t6);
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
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_sub_pktm5cr F;
    GM_STACK_CHECK(&F, 67u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t6 = (uint8_t)!t5;
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_f_signed_add_ek0dpmo((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t2, t4, t6, t8);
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
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_sub_pktm5cr F;
    GM_STACK_CHECK(&F, 67u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t6 = (uint8_t)!t5;
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_f_signed_add_ek0dpmo_sso7d0d((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t2, t4, t6, t8);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_decimal_8bshn5b F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_write_decimal_ke367ab((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)), t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t5 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t6 = gm_f_into_slice_hq0te56((void *)NULL, cx, NULL, t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_decimal_8bshn5b F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_write_decimal_ke367ab_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)), t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t5 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t6 = gm_f_into_slice_hq0te56_sso7d0d((void *)NULL, cx, NULL, t5);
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
inline __attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_to_i64_4cgpvak(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_i64_4cgpvak F;
    __int128 gm_l1; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 233u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_ta24rd13gupia gm_l2;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_to_i128_o7ud1ue((void *)&gm_l2, &t2);
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t3) {
        __int128 t4 = GM_LD(__int128, ((uint8_t *)&gm_l2));
        gm_l1 = t4;
    } else {
        gm_t913bb735pvt5 t5;
        memset(&t5, 0, sizeof t5);
        F.ret = t5;
        goto gm_fret;
    }
    __int128 t6 = gm_l1;
    gm_t913bb735pvt5 t7;
    int64_t t8 = (int64_t)t6;
    gm_t913bb735pvt5 t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(int64_t, ((uint8_t *)&t9), t8);
    ((uint8_t *)&t9)[8] = 1;
    gm_t913bb735pvt5 t10;
    memset(&t10, 0, sizeof t10);
    t7 = ((__int128)(t6) >= ((__int128)(((unsigned __int128)18446744073709551615ULL << 64) | 9223372036854775808ULL)) && ((__int128)(t6) < 0 || (unsigned __int128)(t6) <= (((unsigned __int128)0ULL << 64) | 9223372036854775807ULL))) ? t9 : t10;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_to_u128_haka99r(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_u128_haka99r F;
    GM_STACK_CHECK_SHALLOW(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t2) {
        memset(&(*(gm_t9p38b040grms *)gm_out), 0, sizeof (*(gm_t9p38b040grms *)gm_out));
        goto gm_fdone;
    }
    {
        gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_mag_to_u128_f843dal((void *)&(*(gm_t9p38b040grms *)gm_out), &t3);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_m01t1da(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_u64_m01t1da F;
    unsigned __int128 gm_l1; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 233u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t9p38b040grms gm_l2;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_to_u128_haka99r((void *)&gm_l2, &t2);
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t3) {
        unsigned __int128 t4 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l2));
        gm_l1 = t4;
    } else {
        gm_tf5srh4mp4b3i t5;
        memset(&t5, 0, sizeof t5);
        F.ret = t5;
        goto gm_fret;
    }
    unsigned __int128 t6 = gm_l1;
    gm_tf5srh4mp4b3i t7;
    uint64_t t8 = (uint64_t)t6;
    gm_tf5srh4mp4b3i t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t9), t8);
    ((uint8_t *)&t9)[8] = 1;
    gm_tf5srh4mp4b3i t10;
    memset(&t10, 0, sizeof t10);
    t7 = ((unsigned __int128)(t6) <= (((unsigned __int128)0ULL << 64) | 18446744073709551615ULL)) ? t9 : t10;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_truncate_eoppkeo(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_eoppkeo F;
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
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6r0n90c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_write_6r0n90c F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s76hci78s6ds4));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b0_1 t5 = gm_f_write_e55tuqo((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplp0kc3a3fekq4), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6r0n90c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_write_6r0n90c F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s76hci78s6ds4));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b0_1 t5 = gm_f_write_e55tuqo_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplp0kc3a3fekq4), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cfkbroh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_write_cfkbroh F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(2));
    gm_b0_1 t5 = gm_f_write_e55tuqo((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplk34ojqiaho84), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_cfkbroh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_write_cfkbroh F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* args */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(2));
    gm_b0_1 t5 = gm_f_write_e55tuqo_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplk34ojqiaho84), t4);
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
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_go2qg0b_s3ehn79((void *)&t2, (void *)NULL, cx, NULL);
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
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_go2qg0b_s8bq5vr((void *)&t2, (void *)NULL, cx, NULL);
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
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_go2qg0b_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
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
extern __attribute__((aligned(4))) void gm_f_abs_v7cf214(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) void gm_f_abs_v7cf214_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) void gm_f_add_420lj6o(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_add_420lj6o_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_bit_and_3tgam8m(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_bit_and_3tgam8m_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_bit_or_j1tdrhl(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_bit_or_j1tdrhl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_bit_xor_tmvdnad(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_bit_xor_tmvdnad_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bits128_jigkui4 F;
    gm_b16_8 gm_l1; /* l */
    unsigned __int128 gm_l2; /* v */
    uint64_t gm_l3; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 302u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    unsigned __int128 gm_l4;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
    gm_l1 = t5;
    gm_l2 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t7 = (t6 < ((uint64_t)4ULL) ? t6 : ((uint64_t)4ULL));
    gm_l3 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l3;
            uint8_t t9 = (t8 > ((uint64_t)0ULL));
            if (!t9) {
                goto gm_lb1;
            }
            {
                uint64_t t10 = gm_l3;
                uint64_t x13 = t10;
                uint64_t r11 = (uint64_t)(x13 - ((uint64_t)1ULL)); bool o12 = r11 > x13;
                if (o12) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 401, 9);
                uint64_t t14 = r11;
                gm_l3 = t14;
                unsigned __int128 t15 = gm_l2;
                unsigned __int128 n16 = (unsigned __int128)((uint64_t)32ULL);
                if (n16 >= 128) gm_trap_shift((uint64_t)n16, "u128", gm_srclv3pj5es0f8o, 402, 14);
                unsigned __int128 t17 = (unsigned __int128)((unsigned __int128)t15 << (int)n16);
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t20 = gm_l3;
                if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srclv3pj5es0f8o, 402, 31);
                uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t18) + (uintptr_t)t20 * 4));
                unsigned __int128 t22 = (unsigned __int128)t21;
                unsigned __int128 t23 = (unsigned __int128)(t17 | t22);
                gm_l2 = t23;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint8_t t24 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t24) {
        unsigned __int128 t25 = gm_l2;
        unsigned __int128 t26 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)) - (unsigned __int128)t25);
        gm_l4 = t26;
    } else {
        unsigned __int128 t27 = gm_l2;
        gm_l4 = t27;
    }
    unsigned __int128 t28 = gm_l4;
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4_c(gm_tbci5ospk5nnn a0) { return gm_f_bits128_jigkui4(&a0); }
inline __attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bits_lr3of4i F;
    uint64_t gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    gm_l1 = t2;
    uint64_t t3 = gm_l1;
    uint8_t t4 = ((t3 == ((uint64_t)0ULL)));
    if (t4) {
        F.ret = ((uint64_t)0ULL);
        goto gm_fret;
    }
    uint64_t t5 = gm_l1;
    uint64_t x8 = t5;
    uint64_t r6 = (uint64_t)(x8 - ((uint64_t)1ULL)); bool o7 = r6 > x8;
    if (o7) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 370, 16);
    uint64_t t9 = r6;
    uint64_t t10 = (uint64_t)t9;
    uint64_t r11; bool o12 = __builtin_mul_overflow(t10, ((uint64_t)32ULL), &r11);
    if (o12) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 370, 12);
    uint64_t t13 = r11;
    void * t14 = GM_LD(void *, (((uint8_t *)a0) + 8));
    uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    uint64_t t16 = gm_l1;
    uint64_t x19 = t16;
    uint64_t r17 = (uint64_t)(x19 - ((uint64_t)1ULL)); bool o18 = r17 > x19;
    if (o18) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 370, 50);
    uint64_t t20 = r17;
    if ((uintptr_t)t20 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t20, t15, gm_srclv3pj5es0f8o, 370, 44);
    uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t14) + (uintptr_t)t20 * 4));
    uint32_t t22 = (uint32_t)gm_clz(((unsigned __int128)(uint32_t)(t21) & (((unsigned __int128)1 << 32) - 1)), 32);
    uint32_t x25 = ((uint32_t)32ULL);
    uint32_t r23 = (uint32_t)(x25 - t22); bool o24 = r23 > x25;
    if (o24) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 370, 34);
    uint32_t t26 = r23;
    uint64_t t27 = (uint64_t)t26;
    uint64_t r28; bool o29 = __builtin_add_overflow(t13, t27, &r28);
    if (o29) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 370, 12);
    uint64_t t30 = r28;
    F.ret = t30;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i_c(gm_tbci5ospk5nnn a0) { return gm_f_bits_lr3of4i(&a0); }
__attribute__((aligned(4))) void gm_f_bitwise_f0f970e(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0, const void * a1, const void * a2) {
    struct gm_fr_bitwise_f0f970e F;
    gm_t9qkh0rsooc8d gm_l0; /* op */
    uint64_t gm_l3; /* len */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    GM_STACK_CHECK(&F, 501u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t gm_l9;
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
    gm_l3 = t11;
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)a2) + 8) + 8));
    uint64_t t13 = gm_l3;
    uint8_t t14 = (t12 > t13);
    if (t14) {
        uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)a2) + 8) + 8));
        gm_l3 = t15;
    }
    uint64_t t16 = gm_l3;
    uint64_t r17; bool o18 = __builtin_add_overflow(t16, ((uint64_t)1ULL), &r17);
    if (o18) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 571, 5);
    uint64_t t19 = r17;
    gm_l3 = t19;
    {
        uint64_t t20 = gm_l3;
        gm_tbci5ospk5nnn t21 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
        gm_f_to_twos_475ok28((void *)&F.l4, (void *)NULL, cx, NULL, &t21, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint64_t t22 = gm_l3;
        gm_tbci5ospk5nnn t23 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a2));
        gm_f_to_twos_475ok28((void *)&F.l5, (void *)NULL, cx, NULL, &t23, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t24 = gm_l3;
    gm_l6 = t24;
    {
        for (;;) {
            uint64_t t25 = gm_l7;
            uint64_t t26 = gm_l6;
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t28 = gm_l7;
                        gm_l8 = t28;
                        void * t29 = GM_LD(void *, ((uint8_t *)&F.l4));
                        uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                        uint64_t t31 = gm_l8;
                        if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_srclv3pj5es0f8o, 575, 9);
                        {
                            {
                                uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                                uint8_t t33 = (uint8_t)(t32 == ((uint8_t)0ULL));
                                if (!t33) {
                                    goto gm_lb7;
                                }
                                void * t34 = GM_LD(void *, ((uint8_t *)&F.l4));
                                uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                uint64_t t36 = gm_l8;
                                if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srclv3pj5es0f8o, 576, 21);
                                uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)t34) + (uintptr_t)t36 * 4));
                                void * t38 = GM_LD(void *, ((uint8_t *)&F.l5));
                                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                uint64_t t40 = gm_l8;
                                if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_srclv3pj5es0f8o, 576, 28);
                                uint32_t t41 = GM_LD(uint32_t, (((uint8_t *)t38) + (uintptr_t)t40 * 4));
                                uint32_t t42 = (uint32_t)(t37 & t41);
                                gm_l9 = t42;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                                uint8_t t44 = (uint8_t)(t43 == ((uint8_t)1ULL));
                                if (!t44) {
                                    goto gm_lb8;
                                }
                                void * t45 = GM_LD(void *, ((uint8_t *)&F.l4));
                                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                uint64_t t47 = gm_l8;
                                if ((uintptr_t)t47 >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)t47, t46, gm_srclv3pj5es0f8o, 577, 20);
                                uint32_t t48 = GM_LD(uint32_t, (((uint8_t *)t45) + (uintptr_t)t47 * 4));
                                void * t49 = GM_LD(void *, ((uint8_t *)&F.l5));
                                uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                uint64_t t51 = gm_l8;
                                if ((uintptr_t)t51 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t51, t50, gm_srclv3pj5es0f8o, 577, 27);
                                uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)t49) + (uintptr_t)t51 * 4));
                                uint32_t t53 = (uint32_t)(t48 | t52);
                                gm_l9 = t53;
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                                uint8_t t55 = (uint8_t)(t54 == ((uint8_t)2ULL));
                                if (!t55) {
                                    goto gm_lb9;
                                }
                                void * t56 = GM_LD(void *, ((uint8_t *)&F.l4));
                                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                uint64_t t58 = gm_l8;
                                if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srclv3pj5es0f8o, 578, 21);
                                uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)t56) + (uintptr_t)t58 * 4));
                                void * t60 = GM_LD(void *, ((uint8_t *)&F.l5));
                                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                uint64_t t62 = gm_l8;
                                if ((uintptr_t)t62 >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)t62, t61, gm_srclv3pj5es0f8o, 578, 28);
                                uint32_t t63 = GM_LD(uint32_t, (((uint8_t *)t60) + (uintptr_t)t62 * 4));
                                uint32_t t64 = (uint32_t)(t59 ^ t63);
                                gm_l9 = t64;
                                goto gm_lb6;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 575, 16);
                        }
gm_lb6:;
                        uint32_t t65 = gm_l9;
                        GM_ST(uint32_t, (((uint8_t *)t29) + (uintptr_t)t31 * 4), t65);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 574, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t66 = gm_l7;
            uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t67;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t68 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l4));
        gm_f_from_twos_hcopd4d((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, &t68);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) void gm_f_bitwise_f0f970e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_t9qkh0rsooc8d a0, const void * a1, const void * a2) {
    struct gm_fr_bitwise_f0f970e F;
    gm_t9qkh0rsooc8d gm_l0; /* op */
    uint64_t gm_l3; /* len */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    GM_STACK_CHECK(&F, 501u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t gm_l9;
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
    gm_l3 = t11;
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)a2) + 8) + 8));
    uint64_t t13 = gm_l3;
    uint8_t t14 = (t12 > t13);
    if (t14) {
        uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)a2) + 8) + 8));
        gm_l3 = t15;
    }
    uint64_t t16 = gm_l3;
    uint64_t r17; bool o18 = __builtin_add_overflow(t16, ((uint64_t)1ULL), &r17);
    if (o18) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 571, 5);
    uint64_t t19 = r17;
    gm_l3 = t19;
    {
        uint64_t t20 = gm_l3;
        gm_tbci5ospk5nnn t21 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
        gm_f_to_twos_475ok28_sso7d0d((void *)&F.l4, (void *)NULL, cx, NULL, &t21, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint64_t t22 = gm_l3;
        gm_tbci5ospk5nnn t23 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a2));
        gm_f_to_twos_475ok28_sso7d0d((void *)&F.l5, (void *)NULL, cx, NULL, &t23, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t24 = gm_l3;
    gm_l6 = t24;
    {
        for (;;) {
            uint64_t t25 = gm_l7;
            uint64_t t26 = gm_l6;
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t28 = gm_l7;
                        gm_l8 = t28;
                        void * t29 = GM_LD(void *, ((uint8_t *)&F.l4));
                        uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                        uint64_t t31 = gm_l8;
                        if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_srclv3pj5es0f8o, 575, 9);
                        {
                            {
                                uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                                uint8_t t33 = (uint8_t)(t32 == ((uint8_t)0ULL));
                                if (!t33) {
                                    goto gm_lb7;
                                }
                                void * t34 = GM_LD(void *, ((uint8_t *)&F.l4));
                                uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                uint64_t t36 = gm_l8;
                                if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srclv3pj5es0f8o, 576, 21);
                                uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)t34) + (uintptr_t)t36 * 4));
                                void * t38 = GM_LD(void *, ((uint8_t *)&F.l5));
                                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                uint64_t t40 = gm_l8;
                                if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_srclv3pj5es0f8o, 576, 28);
                                uint32_t t41 = GM_LD(uint32_t, (((uint8_t *)t38) + (uintptr_t)t40 * 4));
                                uint32_t t42 = (uint32_t)(t37 & t41);
                                gm_l9 = t42;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                                uint8_t t44 = (uint8_t)(t43 == ((uint8_t)1ULL));
                                if (!t44) {
                                    goto gm_lb8;
                                }
                                void * t45 = GM_LD(void *, ((uint8_t *)&F.l4));
                                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                uint64_t t47 = gm_l8;
                                if ((uintptr_t)t47 >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)t47, t46, gm_srclv3pj5es0f8o, 577, 20);
                                uint32_t t48 = GM_LD(uint32_t, (((uint8_t *)t45) + (uintptr_t)t47 * 4));
                                void * t49 = GM_LD(void *, ((uint8_t *)&F.l5));
                                uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                uint64_t t51 = gm_l8;
                                if ((uintptr_t)t51 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t51, t50, gm_srclv3pj5es0f8o, 577, 27);
                                uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)t49) + (uintptr_t)t51 * 4));
                                uint32_t t53 = (uint32_t)(t48 | t52);
                                gm_l9 = t53;
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                                uint8_t t55 = (uint8_t)(t54 == ((uint8_t)2ULL));
                                if (!t55) {
                                    goto gm_lb9;
                                }
                                void * t56 = GM_LD(void *, ((uint8_t *)&F.l4));
                                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                uint64_t t58 = gm_l8;
                                if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srclv3pj5es0f8o, 578, 21);
                                uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)t56) + (uintptr_t)t58 * 4));
                                void * t60 = GM_LD(void *, ((uint8_t *)&F.l5));
                                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                uint64_t t62 = gm_l8;
                                if ((uintptr_t)t62 >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)t62, t61, gm_srclv3pj5es0f8o, 578, 28);
                                uint32_t t63 = GM_LD(uint32_t, (((uint8_t *)t60) + (uintptr_t)t62 * 4));
                                uint32_t t64 = (uint32_t)(t59 ^ t63);
                                gm_l9 = t64;
                                goto gm_lb6;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 575, 16);
                        }
gm_lb6:;
                        uint32_t t65 = gm_l9;
                        GM_ST(uint32_t, (((uint8_t *)t29) + (uintptr_t)t31 * 4), t65);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 574, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t66 = gm_l7;
            uint64_t t67 = (uint64_t)((uint64_t)t66 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t67;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t68 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l4));
        gm_f_from_twos_hcopd4d_sso7d0d((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, &t68);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
extern __attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu(const void * a0, const void * a1);
__attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu_c(gm_tbci5ospk5nnn a0, gm_tbci5ospk5nnn a1) { return gm_f_cmp_i1knrgu(&a0, &a1); }
extern __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) void gm_f_copy_pmkg67r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) uint32_t gm_f_digit_value_8ogbrqp(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_digit_value_8ogbrqp F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t gm_l1;
    {
        {
            uint8_t t7 = gm_l0;
            uint8_t t8 = (t7 >= ((uint8_t)48ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint8_t t9 = (t7 <= ((uint8_t)57ULL));
            if (!t9) {
                goto gm_lb2;
            }
            uint8_t t10 = gm_l0;
            uint8_t x13 = t10;
            uint8_t r11 = (uint8_t)(x13 - ((uint8_t)48ULL)); bool o12 = r11 > x13;
            if (o12) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 629, 22);
            uint8_t t14 = r11;
            uint32_t t15 = (uint32_t)t14;
            gm_l1 = t15;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t16 = gm_l0;
            uint8_t t17 = (t16 >= ((uint8_t)97ULL));
            if (!t17) {
                goto gm_lb3;
            }
            uint8_t t18 = (t16 <= ((uint8_t)102ULL));
            if (!t18) {
                goto gm_lb3;
            }
            uint8_t t19 = gm_l0;
            uint8_t x22 = t19;
            uint8_t r20 = (uint8_t)(x22 - ((uint8_t)97ULL)); bool o21 = r20 > x22;
            if (o21) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 630, 22);
            uint8_t t23 = r20;
            uint32_t t24 = (uint32_t)t23;
            uint32_t r25; bool o26 = __builtin_add_overflow(t24, ((uint32_t)10ULL), &r25);
            if (o26) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 630, 18);
            uint32_t t27 = r25;
            gm_l1 = t27;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t28 = gm_l0;
            uint8_t t29 = (t28 >= ((uint8_t)65ULL));
            if (!t29) {
                goto gm_lb4;
            }
            uint8_t t30 = (t28 <= ((uint8_t)70ULL));
            if (!t30) {
                goto gm_lb4;
            }
            uint8_t t31 = gm_l0;
            uint8_t x34 = t31;
            uint8_t r32 = (uint8_t)(x34 - ((uint8_t)65ULL)); bool o33 = r32 > x34;
            if (o33) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 631, 22);
            uint8_t t35 = r32;
            uint32_t t36 = (uint32_t)t35;
            uint32_t r37; bool o38 = __builtin_add_overflow(t36, ((uint32_t)10ULL), &r37);
            if (o38) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 631, 18);
            uint32_t t39 = r37;
            gm_l1 = t39;
            goto gm_lb1;
        }
gm_lb4:;
        {
            gm_l1 = ((uint32_t)0ULL);
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 628, 40);
    }
gm_lb1:;
    uint32_t t40 = gm_l1;
    F.ret = t40;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_div_f0qrfbr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_div_f0qrfbr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_div_floor_u3mfihk(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_div_floor_u3mfihk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_div_mod_floor_eqv1ila(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_div_mod_floor_eqv1ila F;
    GM_STACK_CHECK(&F, 677u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tngtuiuskn938 gm_l4;
    {
        gm_tbci5ospk5nnn t4 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_tbci5ospk5nnn t5 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
        gm_f_div_rem_sc09dcc((void *)&gm_l4, (void *)NULL, cx, NULL, &t4, &t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l4), 48);
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l4) + 48), 48);
    }
    {
        {
            {
                uint8_t t6 = gm_f_is_zero_8tcct9o(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l3)));
                uint8_t t7 = (uint8_t)!t6;
                if (!t7) {
                    goto gm_lb2;
                }
            }
            uint8_t t8 = GM_LD(uint8_t, ((uint8_t *)&F.l3));
            uint8_t t9 = GM_LD(uint8_t, ((uint8_t *)a1));
            uint8_t t10 = (!(t8 == t9));
            if (!t10) {
                goto gm_lb2;
            }
            {
                gm_tbci5ospk5nnn t11 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l2));
                gm_tbci5ospk5nnn t12;
                gm_f_one_08qg1op((void *)&t12, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tbci5ospk5nnn t13;
                gm_f_sub_pktm5cr((void *)&t13, (void *)NULL, cx, NULL, &t11, &t12);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tbci5ospk5nnn t14;
                gm_f_add_420lj6o((void *)&t14, (void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l3)), &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tngtuiuskn938 t15;
                GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t15 + 0), t13);
                GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t15 + 48), t14);
                memmove(gm_out, (((uint8_t *)&t15) + 0), 96);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_tbci5ospk5nnn t16 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l2));
        gm_tbci5ospk5nnn t17 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l3));
        gm_tngtuiuskn938 t18;
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t18 + 0), t16);
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t18 + 48), t17);
        memmove(gm_out, (((uint8_t *)&t18) + 0), 96);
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
inline __attribute__((aligned(4))) void gm_f_div_mod_floor_eqv1ila_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_div_mod_floor_eqv1ila F;
    GM_STACK_CHECK(&F, 677u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tngtuiuskn938 gm_l4;
    {
        gm_tbci5ospk5nnn t4 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_tbci5ospk5nnn t5 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
        gm_f_div_rem_sc09dcc_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, &t4, &t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l4), 48);
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l4) + 48), 48);
    }
    {
        {
            {
                uint8_t t6 = gm_f_is_zero_8tcct9o(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l3)));
                uint8_t t7 = (uint8_t)!t6;
                if (!t7) {
                    goto gm_lb2;
                }
            }
            uint8_t t8 = GM_LD(uint8_t, ((uint8_t *)&F.l3));
            uint8_t t9 = GM_LD(uint8_t, ((uint8_t *)a1));
            uint8_t t10 = (!(t8 == t9));
            if (!t10) {
                goto gm_lb2;
            }
            {
                gm_tbci5ospk5nnn t11 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l2));
                gm_tbci5ospk5nnn t12;
                gm_f_one_08qg1op_sso7d0d((void *)&t12, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tbci5ospk5nnn t13;
                gm_f_sub_pktm5cr_sso7d0d((void *)&t13, (void *)NULL, cx, NULL, &t11, &t12);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tbci5ospk5nnn t14;
                gm_f_add_420lj6o_sso7d0d((void *)&t14, (void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l3)), &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tngtuiuskn938 t15;
                GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t15 + 0), t13);
                GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t15 + 48), t14);
                memmove(gm_out, (((uint8_t *)&t15) + 0), 96);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_tbci5ospk5nnn t16 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l2));
        gm_tbci5ospk5nnn t17 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l3));
        gm_tngtuiuskn938 t18;
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t18 + 0), t16);
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t18 + 48), t17);
        memmove(gm_out, (((uint8_t *)&t18) + 0), 96);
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
inline __attribute__((aligned(4))) void gm_f_div_rem_sc09dcc(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_div_rem_sc09dcc F;
    GM_STACK_CHECK(&F, 357u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_td7pkamr64l0c gm_l4;
    {
        uint8_t t2 = gm_f_is_zero_8tcct9o(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l1)));
        if (t2) {
            gm_b16_8 t3;
            GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5gbgbdradbg1));
            GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8), gm_srclv3pj5es0f8o, 457, 22);
        }
    }
    {
        gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
        gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
        gm_f_mag_divrem_09qfqaq((void *)&gm_l4, (void *)NULL, cx, NULL, t5, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l4), 40);
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l4) + 40), 40);
    }
    {
        uint8_t t8 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
        uint8_t t9 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
        uint8_t t10 = (!(t8 == t9));
        gm_tbci5ospk5nnn t11;
        gm_f_make_r4pbu77((void *)&t11, t10, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l2)));
        uint8_t t12 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
        gm_tbci5ospk5nnn t13;
        gm_f_make_r4pbu77((void *)&t13, t12, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l3)));
        gm_tngtuiuskn938 t14;
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t14 + 0), t11);
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t14 + 48), t13);
        memmove(gm_out, (((uint8_t *)&t14) + 0), 96);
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
inline __attribute__((aligned(4))) void gm_f_div_rem_sc09dcc_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_div_rem_sc09dcc F;
    GM_STACK_CHECK(&F, 357u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_td7pkamr64l0c gm_l4;
    {
        uint8_t t2 = gm_f_is_zero_8tcct9o(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l1)));
        if (t2) {
            gm_b16_8 t3;
            GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5gbgbdradbg1));
            GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8), gm_srclv3pj5es0f8o, 457, 22);
        }
    }
    {
        gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
        gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
        gm_f_mag_divrem_09qfqaq_s3ehn79((void *)&gm_l4, (void *)NULL, cx, NULL, t5, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l4), 40);
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l4) + 40), 40);
    }
    {
        uint8_t t8 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
        uint8_t t9 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
        uint8_t t10 = (!(t8 == t9));
        gm_tbci5ospk5nnn t11;
        gm_f_make_r4pbu77((void *)&t11, t10, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l2)));
        uint8_t t12 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
        gm_tbci5ospk5nnn t13;
        gm_f_make_r4pbu77((void *)&t13, t12, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l3)));
        gm_tngtuiuskn938 t14;
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t14 + 0), t11);
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t14 + 48), t13);
        memmove(gm_out, (((uint8_t *)&t14) + 0), 96);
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
inline __attribute__((aligned(4))) void gm_f_div_rem_sc09dcc_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_div_rem_sc09dcc F;
    GM_STACK_CHECK(&F, 357u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_td7pkamr64l0c gm_l4;
    {
        uint8_t t2 = gm_f_is_zero_8tcct9o(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l1)));
        if (t2) {
            gm_b16_8 t3;
            GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5gbgbdradbg1));
            GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8), gm_srclv3pj5es0f8o, 457, 22);
        }
    }
    {
        gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
        gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
        gm_f_mag_divrem_09qfqaq_s8bq5vr((void *)&gm_l4, (void *)NULL, cx, NULL, t5, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l4), 40);
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l4) + 40), 40);
    }
    {
        uint8_t t8 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
        uint8_t t9 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
        uint8_t t10 = (!(t8 == t9));
        gm_tbci5ospk5nnn t11;
        gm_f_make_r4pbu77((void *)&t11, t10, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l2)));
        uint8_t t12 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
        gm_tbci5ospk5nnn t13;
        gm_f_make_r4pbu77((void *)&t13, t12, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l3)));
        gm_tngtuiuskn938 t14;
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t14 + 0), t11);
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t14 + 48), t13);
        memmove(gm_out, (((uint8_t *)&t14) + 0), 96);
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
inline __attribute__((aligned(4))) void gm_f_div_rem_sc09dcc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_div_rem_sc09dcc F;
    GM_STACK_CHECK(&F, 357u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_td7pkamr64l0c gm_l4;
    {
        uint8_t t2 = gm_f_is_zero_8tcct9o(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l1)));
        if (t2) {
            gm_b16_8 t3;
            GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5gbgbdradbg1));
            GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t3)), GM_LD(uintptr_t, ((uint8_t *)&t3) + 8), gm_srclv3pj5es0f8o, 457, 22);
        }
    }
    {
        gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
        gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)&F.l1) + 8));
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
        gm_f_mag_divrem_09qfqaq_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t5, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l4), 40);
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l4) + 40), 40);
    }
    {
        uint8_t t8 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
        uint8_t t9 = GM_LD(uint8_t, ((uint8_t *)&F.l1));
        uint8_t t10 = (!(t8 == t9));
        gm_tbci5ospk5nnn t11;
        gm_f_make_r4pbu77((void *)&t11, t10, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l2)));
        uint8_t t12 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
        gm_tbci5ospk5nnn t13;
        gm_f_make_r4pbu77((void *)&t13, t12, &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l3)));
        gm_tngtuiuskn938 t14;
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t14 + 0), t11);
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&t14 + 48), t13);
        memmove(gm_out, (((uint8_t *)&t14) + 0), 96);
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
extern __attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21_c(gm_tbci5ospk5nnn a0, gm_tbci5ospk5nnn a1) { return gm_f_eq_60fjn21(&a0, &a1); }
extern __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
extern __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_twos_hcopd4d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_twos_hcopd4d F;
    uint64_t gm_l2; /* n */
    uint8_t gm_l3; /* negative */
    uint64_t gm_l4; /* carry */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    uint64_t gm_l8; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 308u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l9;
    {
        memmove(((uint8_t *)&F.l1), ((uint8_t *)a0), 40);
    }
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
    gm_l2 = t7;
    uint64_t t8 = gm_l2;
    uint8_t t9 = (t8 > ((uint64_t)0ULL));
    if (t9) {
        void * t10 = GM_LD(void *, ((uint8_t *)&F.l1));
        uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
        uint64_t t12 = gm_l2;
        uint64_t x15 = t12;
        uint64_t r13 = (uint64_t)(x15 - ((uint64_t)1ULL)); bool o14 = r13 > x15;
        if (o14) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 554, 30);
        uint64_t t16 = r13;
        if ((uintptr_t)t16 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t16, t11, gm_srclv3pj5es0f8o, 554, 28);
        uint32_t t17 = GM_LD(uint32_t, (((uint8_t *)t10) + (uintptr_t)t16 * 4));
        unsigned __int128 n18 = (unsigned __int128)((uint64_t)31ULL);
        if (n18 >= 32) gm_trap_shift((uint64_t)n18, "u32", gm_srclv3pj5es0f8o, 554, 28);
        uint32_t t19 = (uint32_t)(t17 >> (int)n18);
        uint8_t t20 = ((t19 == ((uint32_t)1ULL)));
        gm_l9 = t20;
    } else {
        gm_l9 = ((uint8_t)0);
    }
    uint8_t t21 = gm_l9;
    gm_l3 = t21;
    uint8_t t22 = gm_l3;
    if (t22) {
        gm_l4 = ((uint64_t)1ULL);
        gm_l6 = ((uint64_t)0ULL);
        uint64_t t23 = gm_l2;
        gm_l5 = t23;
        {
            for (;;) {
                uint64_t t24 = gm_l6;
                uint64_t t25 = gm_l5;
                uint8_t t26 = (t24 < t25);
                if (!t26) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t27 = gm_l6;
                            gm_l7 = t27;
                            void * t28 = GM_LD(void *, ((uint8_t *)&F.l1));
                            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
                            uint64_t t30 = gm_l7;
                            uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
                            uint32_t t32 = (uint32_t)~t31;
                            uint64_t t33 = (uint64_t)t32;
                            uint64_t t34 = gm_l4;
                            uint64_t r35; bool o36 = __builtin_add_overflow(t33, t34, &r35);
                            if (o36) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 558, 18);
                            uint64_t t37 = r35;
                            gm_l8 = t37;
                            void * t38 = GM_LD(void *, ((uint8_t *)&F.l1));
                            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
                            uint64_t t40 = gm_l7;
                            uint64_t t41 = gm_l8;
                            uint32_t t42 = (uint32_t)t41;
                            GM_ST(uint32_t, (((uint8_t *)t38) + (uintptr_t)t40 * 4), t42);
                            uint64_t t43 = gm_l8;
                            unsigned __int128 n44 = (unsigned __int128)((uint64_t)32ULL);
                            if (n44 >= 64) gm_trap_shift((uint64_t)n44, "u64", gm_srclv3pj5es0f8o, 560, 21);
                            uint64_t t45 = (uint64_t)(t43 >> (int)n44);
                            gm_l4 = t45;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 557, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t46 = gm_l6;
                uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t47;
            }
        }
gm_lb1:;
    }
    {
        uint8_t t48 = gm_l3;
        gm_trqfvmjtt4sij t49 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t48, &t49);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_from_twos_hcopd4d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_twos_hcopd4d F;
    uint64_t gm_l2; /* n */
    uint8_t gm_l3; /* negative */
    uint64_t gm_l4; /* carry */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    uint64_t gm_l8; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 308u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l9;
    {
        memmove(((uint8_t *)&F.l1), ((uint8_t *)a0), 40);
    }
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
    gm_l2 = t7;
    uint64_t t8 = gm_l2;
    uint8_t t9 = (t8 > ((uint64_t)0ULL));
    if (t9) {
        void * t10 = GM_LD(void *, ((uint8_t *)&F.l1));
        uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
        uint64_t t12 = gm_l2;
        uint64_t x15 = t12;
        uint64_t r13 = (uint64_t)(x15 - ((uint64_t)1ULL)); bool o14 = r13 > x15;
        if (o14) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 554, 30);
        uint64_t t16 = r13;
        if ((uintptr_t)t16 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t16, t11, gm_srclv3pj5es0f8o, 554, 28);
        uint32_t t17 = GM_LD(uint32_t, (((uint8_t *)t10) + (uintptr_t)t16 * 4));
        unsigned __int128 n18 = (unsigned __int128)((uint64_t)31ULL);
        if (n18 >= 32) gm_trap_shift((uint64_t)n18, "u32", gm_srclv3pj5es0f8o, 554, 28);
        uint32_t t19 = (uint32_t)(t17 >> (int)n18);
        uint8_t t20 = ((t19 == ((uint32_t)1ULL)));
        gm_l9 = t20;
    } else {
        gm_l9 = ((uint8_t)0);
    }
    uint8_t t21 = gm_l9;
    gm_l3 = t21;
    uint8_t t22 = gm_l3;
    if (t22) {
        gm_l4 = ((uint64_t)1ULL);
        gm_l6 = ((uint64_t)0ULL);
        uint64_t t23 = gm_l2;
        gm_l5 = t23;
        {
            for (;;) {
                uint64_t t24 = gm_l6;
                uint64_t t25 = gm_l5;
                uint8_t t26 = (t24 < t25);
                if (!t26) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            uint64_t t27 = gm_l6;
                            gm_l7 = t27;
                            void * t28 = GM_LD(void *, ((uint8_t *)&F.l1));
                            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
                            uint64_t t30 = gm_l7;
                            uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
                            uint32_t t32 = (uint32_t)~t31;
                            uint64_t t33 = (uint64_t)t32;
                            uint64_t t34 = gm_l4;
                            uint64_t r35; bool o36 = __builtin_add_overflow(t33, t34, &r35);
                            if (o36) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 558, 18);
                            uint64_t t37 = r35;
                            gm_l8 = t37;
                            void * t38 = GM_LD(void *, ((uint8_t *)&F.l1));
                            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
                            uint64_t t40 = gm_l7;
                            uint64_t t41 = gm_l8;
                            uint32_t t42 = (uint32_t)t41;
                            GM_ST(uint32_t, (((uint8_t *)t38) + (uintptr_t)t40 * 4), t42);
                            uint64_t t43 = gm_l8;
                            unsigned __int128 n44 = (unsigned __int128)((uint64_t)32ULL);
                            if (n44 >= 64) gm_trap_shift((uint64_t)n44, "u64", gm_srclv3pj5es0f8o, 560, 21);
                            uint64_t t45 = (uint64_t)(t43 >> (int)n44);
                            gm_l4 = t45;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 557, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t46 = gm_l6;
                uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t47;
            }
        }
gm_lb1:;
    }
    {
        uint8_t t48 = gm_l3;
        gm_trqfvmjtt4sij t49 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t48, &t49);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_gl5fk0t F;
    unsigned __int128 gm_l0; /* v */
    unsigned __int128 gm_l2; /* m */
    GM_STACK_CHECK(&F, 205u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t5;
        gm_f_list_go2qg0b((void *)&t5, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t5;
    }
    unsigned __int128 t6 = gm_l0;
    gm_l2 = t6;
    {
        for (;;) {
            unsigned __int128 t7 = gm_l2;
            uint8_t t8 = (t7 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t8) {
                goto gm_lb1;
            }
            {
                void * t9 = (void *)((uint8_t *)&F.l1);
                unsigned __int128 t10 = gm_l2;
                uint32_t t11 = (uint32_t)t10;
                gm_b0_1 t12 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t9, t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                unsigned __int128 t13 = gm_l2;
                unsigned __int128 n14 = (unsigned __int128)((uint64_t)32ULL);
                if (n14 >= 128) gm_trap_shift((uint64_t)n14, "u128", gm_srclv3pj5es0f8o, 314, 9);
                unsigned __int128 t15 = (unsigned __int128)(t13 >> (int)n14);
                gm_l2 = t15;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t16 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t16);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_gl5fk0t F;
    unsigned __int128 gm_l0; /* v */
    unsigned __int128 gm_l2; /* m */
    GM_STACK_CHECK(&F, 205u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t5;
        gm_f_list_go2qg0b_sso7d0d((void *)&t5, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t5;
    }
    unsigned __int128 t6 = gm_l0;
    gm_l2 = t6;
    {
        for (;;) {
            unsigned __int128 t7 = gm_l2;
            uint8_t t8 = (t7 > ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (!t8) {
                goto gm_lb1;
            }
            {
                void * t9 = (void *)((uint8_t *)&F.l1);
                unsigned __int128 t10 = gm_l2;
                uint32_t t11 = (uint32_t)t10;
                gm_b0_1 t12 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t9, t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                unsigned __int128 t13 = gm_l2;
                unsigned __int128 n14 = (unsigned __int128)((uint64_t)32ULL);
                if (n14 >= 128) gm_trap_shift((uint64_t)n14, "u128", gm_srclv3pj5es0f8o, 314, 9);
                unsigned __int128 t15 = (unsigned __int128)(t13 >> (int)n14);
                gm_l2 = t15;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t16 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t16);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_ud13q5v F;
    uint64_t gm_l0; /* v */
    uint64_t gm_l2; /* m */
    GM_STACK_CHECK(&F, 149u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t5;
        gm_f_list_go2qg0b((void *)&t5, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t5;
    }
    uint64_t t6 = gm_l0;
    gm_l2 = t6;
    {
        for (;;) {
            uint64_t t7 = gm_l2;
            uint8_t t8 = (t7 > ((uint64_t)0ULL));
            if (!t8) {
                goto gm_lb1;
            }
            {
                void * t9 = (void *)((uint8_t *)&F.l1);
                uint64_t t10 = gm_l2;
                uint32_t t11 = (uint32_t)t10;
                gm_b0_1 t12 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t9, t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t13 = gm_l2;
                unsigned __int128 n14 = (unsigned __int128)((uint64_t)32ULL);
                if (n14 >= 64) gm_trap_shift((uint64_t)n14, "u64", gm_srclv3pj5es0f8o, 296, 9);
                uint64_t t15 = (uint64_t)(t13 >> (int)n14);
                gm_l2 = t15;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t16 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t16);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_ud13q5v F;
    uint64_t gm_l0; /* v */
    uint64_t gm_l2; /* m */
    GM_STACK_CHECK(&F, 149u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t5;
        gm_f_list_go2qg0b_s3ehn79((void *)&t5, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t5;
    }
    uint64_t t6 = gm_l0;
    gm_l2 = t6;
    {
        for (;;) {
            uint64_t t7 = gm_l2;
            uint8_t t8 = (t7 > ((uint64_t)0ULL));
            if (!t8) {
                goto gm_lb1;
            }
            {
                void * t9 = (void *)((uint8_t *)&F.l1);
                uint64_t t10 = gm_l2;
                uint32_t t11 = (uint32_t)t10;
                gm_b0_1 t12 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t9, t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t13 = gm_l2;
                unsigned __int128 n14 = (unsigned __int128)((uint64_t)32ULL);
                if (n14 >= 64) gm_trap_shift((uint64_t)n14, "u64", gm_srclv3pj5es0f8o, 296, 9);
                uint64_t t15 = (uint64_t)(t13 >> (int)n14);
                gm_l2 = t15;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t16 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t16);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_ud13q5v F;
    uint64_t gm_l0; /* v */
    uint64_t gm_l2; /* m */
    GM_STACK_CHECK(&F, 149u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t5;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t5, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t5;
    }
    uint64_t t6 = gm_l0;
    gm_l2 = t6;
    {
        for (;;) {
            uint64_t t7 = gm_l2;
            uint8_t t8 = (t7 > ((uint64_t)0ULL));
            if (!t8) {
                goto gm_lb1;
            }
            {
                void * t9 = (void *)((uint8_t *)&F.l1);
                uint64_t t10 = gm_l2;
                uint32_t t11 = (uint32_t)t10;
                gm_b0_1 t12 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t9, t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t13 = gm_l2;
                unsigned __int128 n14 = (unsigned __int128)((uint64_t)32ULL);
                if (n14 >= 64) gm_trap_shift((uint64_t)n14, "u64", gm_srclv3pj5es0f8o, 296, 9);
                uint64_t t15 = (uint64_t)(t13 >> (int)n14);
                gm_l2 = t15;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t16 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t16);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_ud13q5v F;
    uint64_t gm_l0; /* v */
    uint64_t gm_l2; /* m */
    GM_STACK_CHECK(&F, 149u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t5;
        gm_f_list_go2qg0b_sso7d0d((void *)&t5, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t5;
    }
    uint64_t t6 = gm_l0;
    gm_l2 = t6;
    {
        for (;;) {
            uint64_t t7 = gm_l2;
            uint8_t t8 = (t7 > ((uint64_t)0ULL));
            if (!t8) {
                goto gm_lb1;
            }
            {
                void * t9 = (void *)((uint8_t *)&F.l1);
                uint64_t t10 = gm_l2;
                uint32_t t11 = (uint32_t)t10;
                gm_b0_1 t12 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t9, t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t13 = gm_l2;
                unsigned __int128 n14 = (unsigned __int128)((uint64_t)32ULL);
                if (n14 >= 64) gm_trap_shift((uint64_t)n14, "u64", gm_srclv3pj5es0f8o, 296, 9);
                uint64_t t15 = (uint64_t)(t13 >> (int)n14);
                gm_l2 = t15;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t16 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 0), ((uint8_t)0));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tbci5ospk5nnn *)gm_out) + 8), t16);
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
inline __attribute__((aligned(4))) void gm_f_gcd_iabkui0(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_gcd_iabkui0 F;
    GM_STACK_CHECK(&F, 385u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn gm_l5;
    gm_tbci5ospk5nnn gm_l6;
    gm_td7pkamr64l0c gm_l7;
    {
        gm_tbci5ospk5nnn t5 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_abs_v7cf214((void *)&gm_l5, (void *)NULL, cx, NULL, &t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l5) + 8), 40);
    }
    {
        gm_tbci5ospk5nnn t6 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
        gm_f_abs_v7cf214((void *)&gm_l6, (void *)NULL, cx, NULL, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l6) + 8), 40);
    }
    {
        for (;;) {
            uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
            uint8_t t8 = (t7 > ((uint64_t)0ULL));
            if (!t8) {
                goto gm_lb1;
            }
            {
                {
                    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
                    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
                    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&t11));
                    gm_f_mag_divrem_09qfqaq((void *)&gm_l7, (void *)NULL, cx, NULL, t10, t12);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l7) + 40), 40);
                }
                {
                    memmove(((uint8_t *)&F.l2), ((uint8_t *)&F.l3), 40);
                }
                {
                    memmove(((uint8_t *)&F.l3), ((uint8_t *)&F.l4), 40);
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t13 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), ((uint8_t)0), &t13);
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
inline __attribute__((aligned(4))) void gm_f_gcd_iabkui0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_gcd_iabkui0 F;
    GM_STACK_CHECK(&F, 385u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn gm_l5;
    gm_tbci5ospk5nnn gm_l6;
    gm_td7pkamr64l0c gm_l7;
    {
        gm_tbci5ospk5nnn t5 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_abs_v7cf214_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, &t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l5) + 8), 40);
    }
    {
        gm_tbci5ospk5nnn t6 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a1));
        gm_f_abs_v7cf214_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l6) + 8), 40);
    }
    {
        for (;;) {
            uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
            uint8_t t8 = (t7 > ((uint64_t)0ULL));
            if (!t8) {
                goto gm_lb1;
            }
            {
                {
                    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
                    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
                    gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                    gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&t11));
                    gm_f_mag_divrem_09qfqaq_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t10, t12);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l7) + 40), 40);
                }
                {
                    memmove(((uint8_t *)&F.l2), ((uint8_t *)&F.l3), 40);
                }
                {
                    memmove(((uint8_t *)&F.l3), ((uint8_t *)&F.l4), 40);
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t13 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), ((uint8_t)0), &t13);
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
extern __attribute__((aligned(4))) uint8_t gm_f_is_even_3kgcpjs(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_even_3kgcpjs_c(gm_tbci5ospk5nnn a0) { return gm_f_is_even_3kgcpjs(&a0); }
extern __attribute__((aligned(4))) uint8_t gm_f_is_negative_k87pp3n(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_negative_k87pp3n_c(gm_tbci5ospk5nnn a0) { return gm_f_is_negative_k87pp3n(&a0); }
extern __attribute__((aligned(4))) uint8_t gm_f_is_positive_su660ab(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_positive_su660ab_c(gm_tbci5ospk5nnn a0) { return gm_f_is_positive_su660ab(&a0); }
extern __attribute__((aligned(4))) uint8_t gm_f_is_zero_8tcct9o(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_zero_8tcct9o_c(gm_tbci5ospk5nnn a0) { return gm_f_is_zero_8tcct9o(&a0); }
inline __attribute__((aligned(4))) void gm_f_mag_add_eq1gkek(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_mag_add_eq1gkek F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* x */
    gm_b16_8 gm_l3; /* y */
    uint64_t gm_l5; /* carry */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* s */
    GM_STACK_CHECK(&F, 548u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t6j6smj7qoctu gm_l10;
    gm_b16_8 t7 = gm_l0;
    gm_l2 = t7;
    gm_b16_8 t8 = gm_l1;
    gm_l3 = t8;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint8_t t11 = (t9 < t10);
    if (t11) {
        gm_b16_8 t12 = gm_l3;
        gm_b16_8 t13 = gm_l2;
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l10 + 0), t12);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l10 + 16), t13);
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
        gm_l2 = t14;
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 16));
        gm_l3 = t15;
    }
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_go2qg0b((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t16;
    }
    void * t17 = (void *)((uint8_t *)&F.l4);
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    if (o20) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 63, 15);
    uint64_t t21 = r19;
    gm_b0_1 t22 = gm_f_reserve_8hbo1q9((void *)NULL, cx, NULL, t17, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = ((uint64_t)0ULL);
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_l6 = t23;
    {
        for (;;) {
            uint64_t t24 = gm_l7;
            uint64_t t25 = gm_l6;
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t27 = gm_l7;
                        gm_l8 = t27;
                        void * t28 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t30 = gm_l8;
                        uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
                        uint64_t t32 = (uint64_t)t31;
                        uint64_t t33 = gm_l5;
                        uint64_t r34; bool o35 = __builtin_add_overflow(t32, t33, &r34);
                        if (o35) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 66, 14);
                        uint64_t t36 = r34;
                        gm_l9 = t36;
                        uint64_t t37 = gm_l8;
                        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint8_t t39 = (t37 < t38);
                        if (t39) {
                            uint64_t t40 = gm_l9;
                            void * t41 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t43 = gm_l8;
                            uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t41) + (uintptr_t)t43 * 4));
                            uint64_t t45 = (uint64_t)t44;
                            uint64_t r46; bool o47 = __builtin_add_overflow(t40, t45, &r46);
                            if (o47) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 67, 24);
                            uint64_t t48 = r46;
                            gm_l9 = t48;
                        }
                        void * t49 = (void *)((uint8_t *)&F.l4);
                        uint64_t t50 = gm_l9;
                        uint32_t t51 = (uint32_t)t50;
                        gm_b0_1 t52 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t49, t51);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t53 = gm_l9;
                        unsigned __int128 n54 = (unsigned __int128)((uint64_t)32ULL);
                        if (n54 >= 64) gm_trap_shift((uint64_t)n54, "u64", gm_srclv3pj5es0f8o, 69, 17);
                        uint64_t t55 = (uint64_t)(t53 >> (int)n54);
                        gm_l5 = t55;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 65, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t56 = gm_l7;
            uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t57;
        }
    }
gm_lb1:;
    uint64_t t58 = gm_l5;
    uint8_t t59 = (t58 > ((uint64_t)0ULL));
    if (t59) {
        void * t60 = (void *)((uint8_t *)&F.l4);
        uint64_t t61 = gm_l5;
        uint32_t t62 = (uint32_t)t61;
        gm_b0_1 t63 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t60, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l4), 40);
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
inline __attribute__((aligned(4))) void gm_f_mag_add_eq1gkek_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_mag_add_eq1gkek F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* x */
    gm_b16_8 gm_l3; /* y */
    uint64_t gm_l5; /* carry */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* s */
    GM_STACK_CHECK(&F, 548u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t6j6smj7qoctu gm_l10;
    gm_b16_8 t7 = gm_l0;
    gm_l2 = t7;
    gm_b16_8 t8 = gm_l1;
    gm_l3 = t8;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint8_t t11 = (t9 < t10);
    if (t11) {
        gm_b16_8 t12 = gm_l3;
        gm_b16_8 t13 = gm_l2;
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l10 + 0), t12);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l10 + 16), t13);
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
        gm_l2 = t14;
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 16));
        gm_l3 = t15;
    }
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_go2qg0b_s3ehn79((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t16;
    }
    void * t17 = (void *)((uint8_t *)&F.l4);
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    if (o20) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 63, 15);
    uint64_t t21 = r19;
    gm_b0_1 t22 = gm_f_reserve_8hbo1q9_s3ehn79((void *)NULL, cx, NULL, t17, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = ((uint64_t)0ULL);
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_l6 = t23;
    {
        for (;;) {
            uint64_t t24 = gm_l7;
            uint64_t t25 = gm_l6;
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t27 = gm_l7;
                        gm_l8 = t27;
                        void * t28 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t30 = gm_l8;
                        uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
                        uint64_t t32 = (uint64_t)t31;
                        uint64_t t33 = gm_l5;
                        uint64_t r34; bool o35 = __builtin_add_overflow(t32, t33, &r34);
                        if (o35) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 66, 14);
                        uint64_t t36 = r34;
                        gm_l9 = t36;
                        uint64_t t37 = gm_l8;
                        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint8_t t39 = (t37 < t38);
                        if (t39) {
                            uint64_t t40 = gm_l9;
                            void * t41 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t43 = gm_l8;
                            uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t41) + (uintptr_t)t43 * 4));
                            uint64_t t45 = (uint64_t)t44;
                            uint64_t r46; bool o47 = __builtin_add_overflow(t40, t45, &r46);
                            if (o47) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 67, 24);
                            uint64_t t48 = r46;
                            gm_l9 = t48;
                        }
                        void * t49 = (void *)((uint8_t *)&F.l4);
                        uint64_t t50 = gm_l9;
                        uint32_t t51 = (uint32_t)t50;
                        gm_b0_1 t52 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t49, t51);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t53 = gm_l9;
                        unsigned __int128 n54 = (unsigned __int128)((uint64_t)32ULL);
                        if (n54 >= 64) gm_trap_shift((uint64_t)n54, "u64", gm_srclv3pj5es0f8o, 69, 17);
                        uint64_t t55 = (uint64_t)(t53 >> (int)n54);
                        gm_l5 = t55;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 65, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t56 = gm_l7;
            uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t57;
        }
    }
gm_lb1:;
    uint64_t t58 = gm_l5;
    uint8_t t59 = (t58 > ((uint64_t)0ULL));
    if (t59) {
        void * t60 = (void *)((uint8_t *)&F.l4);
        uint64_t t61 = gm_l5;
        uint32_t t62 = (uint32_t)t61;
        gm_b0_1 t63 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t60, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l4), 40);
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
inline __attribute__((aligned(4))) void gm_f_mag_add_eq1gkek_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_mag_add_eq1gkek F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* x */
    gm_b16_8 gm_l3; /* y */
    uint64_t gm_l5; /* carry */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* s */
    GM_STACK_CHECK(&F, 548u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t6j6smj7qoctu gm_l10;
    gm_b16_8 t7 = gm_l0;
    gm_l2 = t7;
    gm_b16_8 t8 = gm_l1;
    gm_l3 = t8;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint8_t t11 = (t9 < t10);
    if (t11) {
        gm_b16_8 t12 = gm_l3;
        gm_b16_8 t13 = gm_l2;
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l10 + 0), t12);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l10 + 16), t13);
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
        gm_l2 = t14;
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 16));
        gm_l3 = t15;
    }
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t16;
    }
    void * t17 = (void *)((uint8_t *)&F.l4);
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    if (o20) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 63, 15);
    uint64_t t21 = r19;
    gm_b0_1 t22 = gm_f_reserve_8hbo1q9_s8bq5vr((void *)NULL, cx, NULL, t17, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = ((uint64_t)0ULL);
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_l6 = t23;
    {
        for (;;) {
            uint64_t t24 = gm_l7;
            uint64_t t25 = gm_l6;
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t27 = gm_l7;
                        gm_l8 = t27;
                        void * t28 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t30 = gm_l8;
                        uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
                        uint64_t t32 = (uint64_t)t31;
                        uint64_t t33 = gm_l5;
                        uint64_t r34; bool o35 = __builtin_add_overflow(t32, t33, &r34);
                        if (o35) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 66, 14);
                        uint64_t t36 = r34;
                        gm_l9 = t36;
                        uint64_t t37 = gm_l8;
                        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint8_t t39 = (t37 < t38);
                        if (t39) {
                            uint64_t t40 = gm_l9;
                            void * t41 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t43 = gm_l8;
                            uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t41) + (uintptr_t)t43 * 4));
                            uint64_t t45 = (uint64_t)t44;
                            uint64_t r46; bool o47 = __builtin_add_overflow(t40, t45, &r46);
                            if (o47) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 67, 24);
                            uint64_t t48 = r46;
                            gm_l9 = t48;
                        }
                        void * t49 = (void *)((uint8_t *)&F.l4);
                        uint64_t t50 = gm_l9;
                        uint32_t t51 = (uint32_t)t50;
                        gm_b0_1 t52 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t49, t51);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t53 = gm_l9;
                        unsigned __int128 n54 = (unsigned __int128)((uint64_t)32ULL);
                        if (n54 >= 64) gm_trap_shift((uint64_t)n54, "u64", gm_srclv3pj5es0f8o, 69, 17);
                        uint64_t t55 = (uint64_t)(t53 >> (int)n54);
                        gm_l5 = t55;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 65, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t56 = gm_l7;
            uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t57;
        }
    }
gm_lb1:;
    uint64_t t58 = gm_l5;
    uint8_t t59 = (t58 > ((uint64_t)0ULL));
    if (t59) {
        void * t60 = (void *)((uint8_t *)&F.l4);
        uint64_t t61 = gm_l5;
        uint32_t t62 = (uint32_t)t61;
        gm_b0_1 t63 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t60, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l4), 40);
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
inline __attribute__((aligned(4))) void gm_f_mag_add_eq1gkek_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_mag_add_eq1gkek F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l2; /* x */
    gm_b16_8 gm_l3; /* y */
    uint64_t gm_l5; /* carry */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* s */
    GM_STACK_CHECK(&F, 548u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t6j6smj7qoctu gm_l10;
    gm_b16_8 t7 = gm_l0;
    gm_l2 = t7;
    gm_b16_8 t8 = gm_l1;
    gm_l3 = t8;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint8_t t11 = (t9 < t10);
    if (t11) {
        gm_b16_8 t12 = gm_l3;
        gm_b16_8 t13 = gm_l2;
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l10 + 0), t12);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l10 + 16), t13);
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
        gm_l2 = t14;
        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 16));
        gm_l3 = t15;
    }
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_go2qg0b_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t16;
    }
    void * t17 = (void *)((uint8_t *)&F.l4);
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
    if (o20) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 63, 15);
    uint64_t t21 = r19;
    gm_b0_1 t22 = gm_f_reserve_8hbo1q9_sso7d0d((void *)NULL, cx, NULL, t17, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = ((uint64_t)0ULL);
    gm_l7 = ((uint64_t)0ULL);
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    gm_l6 = t23;
    {
        for (;;) {
            uint64_t t24 = gm_l7;
            uint64_t t25 = gm_l6;
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t27 = gm_l7;
                        gm_l8 = t27;
                        void * t28 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t30 = gm_l8;
                        uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
                        uint64_t t32 = (uint64_t)t31;
                        uint64_t t33 = gm_l5;
                        uint64_t r34; bool o35 = __builtin_add_overflow(t32, t33, &r34);
                        if (o35) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 66, 14);
                        uint64_t t36 = r34;
                        gm_l9 = t36;
                        uint64_t t37 = gm_l8;
                        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint8_t t39 = (t37 < t38);
                        if (t39) {
                            uint64_t t40 = gm_l9;
                            void * t41 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t43 = gm_l8;
                            uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t41) + (uintptr_t)t43 * 4));
                            uint64_t t45 = (uint64_t)t44;
                            uint64_t r46; bool o47 = __builtin_add_overflow(t40, t45, &r46);
                            if (o47) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 67, 24);
                            uint64_t t48 = r46;
                            gm_l9 = t48;
                        }
                        void * t49 = (void *)((uint8_t *)&F.l4);
                        uint64_t t50 = gm_l9;
                        uint32_t t51 = (uint32_t)t50;
                        gm_b0_1 t52 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t49, t51);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t53 = gm_l9;
                        unsigned __int128 n54 = (unsigned __int128)((uint64_t)32ULL);
                        if (n54 >= 64) gm_trap_shift((uint64_t)n54, "u64", gm_srclv3pj5es0f8o, 69, 17);
                        uint64_t t55 = (uint64_t)(t53 >> (int)n54);
                        gm_l5 = t55;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 65, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t56 = gm_l7;
            uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t57;
        }
    }
gm_lb1:;
    uint64_t t58 = gm_l5;
    uint8_t t59 = (t58 > ((uint64_t)0ULL));
    if (t59) {
        void * t60 = (void *)((uint8_t *)&F.l4);
        uint64_t t61 = gm_l5;
        uint32_t t62 = (uint32_t)t61;
        gm_b0_1 t63 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t60, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l4), 40);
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
inline __attribute__((aligned(4))) int32_t gm_f_mag_cmp_s39veq6(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mag_cmp_s39veq6 F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 229u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t7 = (t5 < t6);
    if (t7) {
        F.ret = ((int32_t)-1LL);
        goto gm_fret;
    }
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t10 = (t8 > t9);
    if (t10) {
        F.ret = ((int32_t)1LL);
        goto gm_fret;
    }
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l2 = t11;
    {
        for (;;) {
            uint64_t t12 = gm_l2;
            uint8_t t13 = (t12 > ((uint64_t)0ULL));
            if (!t13) {
                goto gm_lb1;
            }
            {
                uint64_t t14 = gm_l2;
                uint64_t x17 = t14;
                uint64_t r15 = (uint64_t)(x17 - ((uint64_t)1ULL)); bool o16 = r15 > x17;
                if (o16) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 51, 9);
                uint64_t t18 = r15;
                gm_l2 = t18;
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t21 = gm_l2;
                if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_srclv3pj5es0f8o, 52, 12);
                uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)t19) + (uintptr_t)t21 * 4));
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t25 = gm_l2;
                if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srclv3pj5es0f8o, 52, 19);
                uint32_t t26 = GM_LD(uint32_t, (((uint8_t *)t23) + (uintptr_t)t25 * 4));
                uint8_t t27 = (t22 < t26);
                if (t27) {
                    F.ret = ((int32_t)-1LL);
                    goto gm_fret;
                }
                void * t28 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t30 = gm_l2;
                if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_srclv3pj5es0f8o, 53, 12);
                uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t34 = gm_l2;
                if ((uintptr_t)t34 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t34, t33, gm_srclv3pj5es0f8o, 53, 19);
                uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)t32) + (uintptr_t)t34 * 4));
                uint8_t t36 = (t31 > t35);
                if (t36) {
                    F.ret = ((int32_t)1LL);
                    goto gm_fret;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    F.ret = ((int32_t)0LL);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_mag_divrem_09qfqaq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_mag_divrem_09qfqaq F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    uint32_t gm_l4; /* r */
    uint64_t gm_l6; /* n */
    uint64_t gm_l7; /* m */
    uint32_t gm_l8; /* s */
    uint64_t gm_l12; /* base */
    uint64_t gm_l13; /* vtop */
    uint64_t gm_l14; /* vnext */
    uint64_t gm_l15; /* j */
    uint64_t gm_l16; /* num */
    uint64_t gm_l17; /* qhat */
    uint64_t gm_l18; /* rhat */
    uint64_t gm_l19; /* carry */
    uint64_t gm_l20; /* borrow */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* i */
    uint64_t gm_l24; /* p */
    uint64_t gm_l25; /* t */
    uint64_t gm_l26; /* t */
    uint64_t gm_l27; /* c */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* i */
    uint64_t gm_l31; /* sum */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* i */
    uint32_t gm_l36; /* x */
    uint32_t gm_l37; /* hi */
    GM_STACK_CHECK(&F, 2783u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tfqiukge1b9q0 gm_l38;
    uint8_t gm_l39;
    {
        gm_b16_8 t23 = gm_l0;
        gm_b16_8 t24 = gm_l1;
        int32_t t25 = gm_f_mag_cmp_s39veq6(t23, t24);
        uint8_t t26 = (t25 < ((int32_t)0LL));
        if (t26) {
            {
                gm_trqfvmjtt4sij t27;
                gm_f_list_go2qg0b((void *)&t27, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t27;
            }
            void * t28 = (void *)((uint8_t *)&F.l2);
            gm_b16_8 t29 = gm_l0;
            gm_b0_1 t30 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                gm_trqfvmjtt4sij t31;
                gm_f_list_go2qg0b((void *)&t31, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_trqfvmjtt4sij t32 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
                gm_td7pkamr64l0c t33;
                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 0), t31);
                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 40), t32);
                memmove(gm_out, (((uint8_t *)&t33) + 0), 80);
                goto gm_fdone;
            }
        }
        uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t35 = ((t34 == ((uint64_t)1ULL)));
        if (t35) {
            {
                gm_b16_8 t36 = gm_l0;
                void * t37 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t38, gm_srclv3pj5es0f8o, 150, 39);
                uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)t37) + (uintptr_t)((uint64_t)0ULL) * 4));
                gm_f_mag_divrem_small_1qs5pmr((void *)&gm_l38, (void *)NULL, cx, NULL, t36, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l38), 40);
            }
            uint32_t t40 = GM_LD(uint32_t, (((uint8_t *)&gm_l38) + 40));
            gm_l4 = t40;
            {
                gm_trqfvmjtt4sij t41;
                gm_f_list_go2qg0b((void *)&t41, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t41;
            }
            uint32_t t42 = gm_l4;
            uint8_t t43 = (t42 > ((uint32_t)0ULL));
            if (t43) {
                void * t44 = (void *)((uint8_t *)&F.l5);
                uint32_t t45 = gm_l4;
                gm_b0_1 t46 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t44, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_trqfvmjtt4sij t47 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
                gm_trqfvmjtt4sij t48 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
                gm_td7pkamr64l0c t49;
                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t49 + 0), t47);
                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t49 + 40), t48);
                memmove(gm_out, (((uint8_t *)&t49) + 0), 80);
                goto gm_fdone;
            }
        }
        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l6 = t50;
        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t52 = gm_l6;
        uint64_t x55 = t51;
        uint64_t r53 = (uint64_t)(x55 - t52); bool o54 = r53 > x55;
        if (o54) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 156, 10);
        uint64_t t56 = r53;
        gm_l7 = t56;
        void * t57 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t59 = gm_l6;
        uint64_t x62 = t59;
        uint64_t r60 = (uint64_t)(x62 - ((uint64_t)1ULL)); bool o61 = r60 > x62;
        if (o61) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 157, 17);
        uint64_t t63 = r60;
        if ((uintptr_t)t63 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t63, t58, gm_srclv3pj5es0f8o, 157, 15);
        uint32_t t64 = GM_LD(uint32_t, (((uint8_t *)t57) + (uintptr_t)t63 * 4));
        uint32_t t65 = (uint32_t)gm_clz(((unsigned __int128)(uint32_t)(t64) & (((unsigned __int128)1 << 32) - 1)), 32);
        gm_l8 = t65;
        gm_b16_8 t66 = gm_l1;
        uint32_t t67 = gm_l8;
        gm_f_shl_small_pijgvpq((void *)&F.l9, (void *)NULL, cx, NULL, t66, t67, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t68 = gm_l0;
        uint32_t t69 = gm_l8;
        gm_f_shl_small_pijgvpq((void *)&F.l10, (void *)NULL, cx, NULL, t68, t69, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint64_t t70 = gm_l7;
        uint64_t r71; bool o72 = __builtin_add_overflow(t70, ((uint64_t)1ULL), &r71);
        if (o72) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 160, 16);
        uint64_t t73 = r71;
        gm_trqfvmjtt4sij t74;
        gm_f_zeros_h0vjgnm((void *)&t74, (void *)NULL, cx, NULL, t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t74;
        gm_l12 = ((uint64_t)4294967296ULL);
        void * t75 = GM_LD(void *, ((uint8_t *)&F.l9));
        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        uint64_t t77 = gm_l6;
        uint64_t x80 = t77;
        uint64_t r78 = (uint64_t)(x80 - ((uint64_t)1ULL)); bool o79 = r78 > x80;
        if (o79) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 162, 19);
        uint64_t t81 = r78;
        if ((uintptr_t)t81 >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)t81, t76, gm_srclv3pj5es0f8o, 162, 17);
        uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)t75) + (uintptr_t)t81 * 4));
        uint64_t t83 = (uint64_t)t82;
        gm_l13 = t83;
        void * t84 = GM_LD(void *, ((uint8_t *)&F.l9));
        uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        uint64_t t86 = gm_l6;
        uint64_t x89 = t86;
        uint64_t r87 = (uint64_t)(x89 - ((uint64_t)2ULL)); bool o88 = r87 > x89;
        if (o88) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 163, 20);
        uint64_t t90 = r87;
        if ((uintptr_t)t90 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t90, t85, gm_srclv3pj5es0f8o, 163, 18);
        uint32_t t91 = GM_LD(uint32_t, (((uint8_t *)t84) + (uintptr_t)t90 * 4));
        uint64_t t92 = (uint64_t)t91;
        gm_l14 = t92;
        uint64_t t93 = gm_l7;
        uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
        if (o95) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 164, 10);
        uint64_t t96 = r94;
        gm_l15 = t96;
        {
            for (;;) {
                uint64_t t97 = gm_l15;
                uint8_t t98 = (t97 > ((uint64_t)0ULL));
                if (!t98) {
                    goto gm_lb1;
                }
                {
                    uint64_t t99 = gm_l15;
                    uint64_t x102 = t99;
                    uint64_t r100 = (uint64_t)(x102 - ((uint64_t)1ULL)); bool o101 = r100 > x102;
                    if (o101) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 166, 9);
                    uint64_t t103 = r100;
                    gm_l15 = t103;
                    void * t104 = GM_LD(void *, ((uint8_t *)&F.l10));
                    uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                    uint64_t t106 = gm_l15;
                    uint64_t t107 = gm_l6;
                    uint64_t r108; bool o109 = __builtin_add_overflow(t106, t107, &r108);
                    if (o109) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 167, 23);
                    uint64_t t110 = r108;
                    if ((uintptr_t)t110 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t110, t105, gm_srclv3pj5es0f8o, 167, 21);
                    uint32_t t111 = GM_LD(uint32_t, (((uint8_t *)t104) + (uintptr_t)t110 * 4));
                    uint64_t t112 = (uint64_t)t111;
                    unsigned __int128 n113 = (unsigned __int128)((uint64_t)32ULL);
                    if (n113 >= 64) gm_trap_shift((uint64_t)n113, "u64", gm_srclv3pj5es0f8o, 167, 17);
                    uint64_t t114 = (uint64_t)((uint64_t)t112 << (int)n113);
                    void * t115 = GM_LD(void *, ((uint8_t *)&F.l10));
                    uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                    uint64_t t117 = gm_l15;
                    uint64_t t118 = gm_l6;
                    uint64_t r119; bool o120 = __builtin_add_overflow(t117, t118, &r119);
                    if (o120) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 167, 47);
                    uint64_t t121 = r119;
                    uint64_t x124 = t121;
                    uint64_t r122 = (uint64_t)(x124 - ((uint64_t)1ULL)); bool o123 = r122 > x124;
                    if (o123) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 167, 47);
                    uint64_t t125 = r122;
                    if ((uintptr_t)t125 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t125, t116, gm_srclv3pj5es0f8o, 167, 45);
                    uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)t115) + (uintptr_t)t125 * 4));
                    uint64_t t127 = (uint64_t)t126;
                    uint64_t t128 = (uint64_t)(t114 | t127);
                    gm_l16 = t128;
                    uint64_t t129 = gm_l16;
                    uint64_t t130 = gm_l13;
                    if (t130 == 0) gm_trap("division by zero", gm_srclv3pj5es0f8o, 168, 17);
                    uint64_t t131 = (uint64_t)(t129 / t130);
                    gm_l17 = t131;
                    uint64_t t132 = gm_l16;
                    uint64_t t133 = gm_l13;
                    if (t133 == 0) gm_trap("division by zero", gm_srclv3pj5es0f8o, 169, 17);
                    uint64_t t134 = (uint64_t)(t132 % t133);
                    gm_l18 = t134;
                    {
                        for (;;) {
                            uint64_t t135 = gm_l17;
                            uint64_t t136 = gm_l12;
                            uint8_t t137 = (t135 >= t136);
                            if (t137) {
                                gm_l39 = ((uint8_t)1);
                            } else {
                                uint64_t t138 = gm_l17;
                                uint64_t t139 = gm_l14;
                                uint64_t r140; bool o141 = __builtin_mul_overflow(t138, t139, &r140);
                                if (o141) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 170, 31);
                                uint64_t t142 = r140;
                                uint64_t t143 = gm_l18;
                                unsigned __int128 n144 = (unsigned __int128)((uint64_t)32ULL);
                                if (n144 >= 64) gm_trap_shift((uint64_t)n144, "u64", gm_srclv3pj5es0f8o, 170, 48);
                                uint64_t t145 = (uint64_t)((uint64_t)t143 << (int)n144);
                                void * t146 = GM_LD(void *, ((uint8_t *)&F.l10));
                                uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                uint64_t t148 = gm_l15;
                                uint64_t t149 = gm_l6;
                                uint64_t r150; bool o151 = __builtin_add_overflow(t148, t149, &r150);
                                if (o151) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 170, 69);
                                uint64_t t152 = r150;
                                uint64_t x155 = t152;
                                uint64_t r153 = (uint64_t)(x155 - ((uint64_t)2ULL)); bool o154 = r153 > x155;
                                if (o154) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 170, 69);
                                uint64_t t156 = r153;
                                if ((uintptr_t)t156 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t156, t147, gm_srclv3pj5es0f8o, 170, 67);
                                uint32_t t157 = GM_LD(uint32_t, (((uint8_t *)t146) + (uintptr_t)t156 * 4));
                                uint64_t t158 = (uint64_t)t157;
                                uint64_t t159 = (uint64_t)(t145 | t158);
                                uint8_t t160 = (t142 > t159);
                                gm_l39 = t160;
                            }
                            uint8_t t161 = gm_l39;
                            if (!t161) {
                                goto gm_lb4;
                            }
                            {
                                uint64_t t162 = gm_l17;
                                uint64_t x165 = t162;
                                uint64_t r163 = (uint64_t)(x165 - ((uint64_t)1ULL)); bool o164 = r163 > x165;
                                if (o164) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 171, 13);
                                uint64_t t166 = r163;
                                gm_l17 = t166;
                                uint64_t t167 = gm_l18;
                                uint64_t t168 = gm_l13;
                                uint64_t r169; bool o170 = __builtin_add_overflow(t167, t168, &r169);
                                if (o170) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 172, 13);
                                uint64_t t171 = r169;
                                gm_l18 = t171;
                                uint64_t t172 = gm_l18;
                                uint64_t t173 = gm_l12;
                                uint8_t t174 = (t172 >= t173);
                                if (t174) {
                                    goto gm_lb4;
                                }
                            }
gm_lb6:;
                        }
                    }
gm_lb4:;
                    gm_l19 = ((uint64_t)0ULL);
                    gm_l20 = ((uint64_t)0ULL);
                    gm_l22 = ((uint64_t)0ULL);
                    uint64_t t175 = gm_l6;
                    gm_l21 = t175;
                    {
                        for (;;) {
                            uint64_t t176 = gm_l22;
                            uint64_t t177 = gm_l21;
                            uint8_t t178 = (t176 < t177);
                            if (!t178) {
                                goto gm_lb7;
                            }
                            {
                                {
                                    {
                                        uint64_t t179 = gm_l22;
                                        gm_l23 = t179;
                                        uint64_t t180 = gm_l17;
                                        void * t181 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        uint64_t t183 = gm_l23;
                                        if ((uintptr_t)t183 >= (uintptr_t)(t182)) gm_trap_index((uintptr_t)t183, t182, gm_srclv3pj5es0f8o, 179, 29);
                                        uint32_t t184 = GM_LD(uint32_t, (((uint8_t *)t181) + (uintptr_t)t183 * 4));
                                        uint64_t t185 = (uint64_t)t184;
                                        uint64_t r186; bool o187 = __builtin_mul_overflow(t180, t185, &r186);
                                        if (o187) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 179, 18);
                                        uint64_t t188 = r186;
                                        uint64_t t189 = gm_l19;
                                        uint64_t r190; bool o191 = __builtin_add_overflow(t188, t189, &r190);
                                        if (o191) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 179, 18);
                                        uint64_t t192 = r190;
                                        gm_l24 = t192;
                                        uint64_t t193 = gm_l24;
                                        unsigned __int128 n194 = (unsigned __int128)((uint64_t)32ULL);
                                        if (n194 >= 64) gm_trap_shift((uint64_t)n194, "u64", gm_srclv3pj5es0f8o, 180, 21);
                                        uint64_t t195 = (uint64_t)(t193 >> (int)n194);
                                        gm_l19 = t195;
                                        void * t196 = GM_LD(void *, ((uint8_t *)&F.l10));
                                        uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                        uint64_t t198 = gm_l23;
                                        uint64_t t199 = gm_l15;
                                        uint64_t r200; bool o201 = __builtin_add_overflow(t198, t199, &r200);
                                        if (o201) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 181, 24);
                                        uint64_t t202 = r200;
                                        if ((uintptr_t)t202 >= (uintptr_t)(t197)) gm_trap_index((uintptr_t)t202, t197, gm_srclv3pj5es0f8o, 181, 22);
                                        uint32_t t203 = GM_LD(uint32_t, (((uint8_t *)t196) + (uintptr_t)t202 * 4));
                                        uint64_t t204 = (uint64_t)t203;
                                        uint64_t t205 = gm_l12;
                                        uint64_t r206; bool o207 = __builtin_add_overflow(t204, t205, &r206);
                                        if (o207) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 181, 18);
                                        uint64_t t208 = r206;
                                        uint64_t t209 = gm_l24;
                                        uint64_t t210 = (uint64_t)(t209 & ((uint64_t)4294967295ULL));
                                        uint64_t x213 = t208;
                                        uint64_t r211 = (uint64_t)(x213 - t210); bool o212 = r211 > x213;
                                        if (o212) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 181, 18);
                                        uint64_t t214 = r211;
                                        uint64_t t215 = gm_l20;
                                        uint64_t x218 = t214;
                                        uint64_t r216 = (uint64_t)(x218 - t215); bool o217 = r216 > x218;
                                        if (o217) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 181, 18);
                                        uint64_t t219 = r216;
                                        gm_l25 = t219;
                                        void * t220 = GM_LD(void *, ((uint8_t *)&F.l10));
                                        uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                        uint64_t t222 = gm_l23;
                                        uint64_t t223 = gm_l15;
                                        uint64_t r224; bool o225 = __builtin_add_overflow(t222, t223, &r224);
                                        if (o225) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 182, 15);
                                        uint64_t t226 = r224;
                                        if ((uintptr_t)t226 >= (uintptr_t)(t221)) gm_trap_index((uintptr_t)t226, t221, gm_srclv3pj5es0f8o, 182, 13);
                                        uint64_t t227 = gm_l25;
                                        uint32_t t228 = (uint32_t)t227;
                                        GM_ST(uint32_t, (((uint8_t *)t220) + (uintptr_t)t226 * 4), t228);
                                        uint64_t t229 = gm_l25;
                                        unsigned __int128 n230 = (unsigned __int128)((uint64_t)32ULL);
                                        if (n230 >= 64) gm_trap_shift((uint64_t)n230, "u64", gm_srclv3pj5es0f8o, 183, 27);
                                        uint64_t t231 = (uint64_t)(t229 >> (int)n230);
                                        uint64_t x234 = ((uint64_t)1ULL);
                                        uint64_t r232 = (uint64_t)(x234 - t231); bool o233 = r232 > x234;
                                        if (o233) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 183, 22);
                                        uint64_t t235 = r232;
                                        gm_l20 = t235;
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 178, 9);
                                }
gm_lb10:;
                            }
gm_lb9:;
                            uint64_t t236 = gm_l22;
                            uint64_t t237 = (uint64_t)((uint64_t)t236 + (uint64_t)((uint64_t)1ULL));
                            gm_l22 = t237;
                        }
                    }
gm_lb7:;
                    void * t238 = GM_LD(void *, ((uint8_t *)&F.l10));
                    uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                    uint64_t t240 = gm_l15;
                    uint64_t t241 = gm_l6;
                    uint64_t r242; bool o243 = __builtin_add_overflow(t240, t241, &r242);
                    if (o243) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 185, 20);
                    uint64_t t244 = r242;
                    if ((uintptr_t)t244 >= (uintptr_t)(t239)) gm_trap_index((uintptr_t)t244, t239, gm_srclv3pj5es0f8o, 185, 18);
                    uint32_t t245 = GM_LD(uint32_t, (((uint8_t *)t238) + (uintptr_t)t244 * 4));
                    uint64_t t246 = (uint64_t)t245;
                    uint64_t t247 = gm_l12;
                    uint64_t r248; bool o249 = __builtin_add_overflow(t246, t247, &r248);
                    if (o249) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 185, 14);
                    uint64_t t250 = r248;
                    uint64_t t251 = gm_l19;
                    uint64_t x254 = t250;
                    uint64_t r252 = (uint64_t)(x254 - t251); bool o253 = r252 > x254;
                    if (o253) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 185, 14);
                    uint64_t t255 = r252;
                    uint64_t t256 = gm_l20;
                    uint64_t x259 = t255;
                    uint64_t r257 = (uint64_t)(x259 - t256); bool o258 = r257 > x259;
                    if (o258) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 185, 14);
                    uint64_t t260 = r257;
                    gm_l26 = t260;
                    void * t261 = GM_LD(void *, ((uint8_t *)&F.l10));
                    uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                    uint64_t t263 = gm_l15;
                    uint64_t t264 = gm_l6;
                    uint64_t r265; bool o266 = __builtin_add_overflow(t263, t264, &r265);
                    if (o266) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 186, 11);
                    uint64_t t267 = r265;
                    if ((uintptr_t)t267 >= (uintptr_t)(t262)) gm_trap_index((uintptr_t)t267, t262, gm_srclv3pj5es0f8o, 186, 9);
                    uint64_t t268 = gm_l26;
                    uint32_t t269 = (uint32_t)t268;
                    GM_ST(uint32_t, (((uint8_t *)t261) + (uintptr_t)t267 * 4), t269);
                    uint64_t t270 = gm_l26;
                    unsigned __int128 n271 = (unsigned __int128)((uint64_t)32ULL);
                    if (n271 >= 64) gm_trap_shift((uint64_t)n271, "u64", gm_srclv3pj5es0f8o, 187, 23);
                    uint64_t t272 = (uint64_t)(t270 >> (int)n271);
                    uint64_t x275 = ((uint64_t)1ULL);
                    uint64_t r273 = (uint64_t)(x275 - t272); bool o274 = r273 > x275;
                    if (o274) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 187, 18);
                    uint64_t t276 = r273;
                    gm_l20 = t276;
                    uint64_t t277 = gm_l20;
                    uint8_t t278 = (t277 > ((uint64_t)0ULL));
                    if (t278) {
                        uint64_t t279 = gm_l17;
                        uint64_t x282 = t279;
                        uint64_t r280 = (uint64_t)(x282 - ((uint64_t)1ULL)); bool o281 = r280 > x282;
                        if (o281) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 190, 13);
                        uint64_t t283 = r280;
                        gm_l17 = t283;
                        gm_l27 = ((uint64_t)0ULL);
                        gm_l29 = ((uint64_t)0ULL);
                        uint64_t t284 = gm_l6;
                        gm_l28 = t284;
                        {
                            for (;;) {
                                uint64_t t285 = gm_l29;
                                uint64_t t286 = gm_l28;
                                uint8_t t287 = (t285 < t286);
                                if (!t287) {
                                    goto gm_lb12;
                                }
                                {
                                    {
                                        {
                                            uint64_t t288 = gm_l29;
                                            gm_l30 = t288;
                                            void * t289 = GM_LD(void *, ((uint8_t *)&F.l10));
                                            uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                            uint64_t t291 = gm_l30;
                                            uint64_t t292 = gm_l15;
                                            uint64_t r293; bool o294 = __builtin_add_overflow(t291, t292, &r293);
                                            if (o294) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 193, 30);
                                            uint64_t t295 = r293;
                                            if ((uintptr_t)t295 >= (uintptr_t)(t290)) gm_trap_index((uintptr_t)t295, t290, gm_srclv3pj5es0f8o, 193, 28);
                                            uint32_t t296 = GM_LD(uint32_t, (((uint8_t *)t289) + (uintptr_t)t295 * 4));
                                            uint64_t t297 = (uint64_t)t296;
                                            void * t298 = GM_LD(void *, ((uint8_t *)&F.l9));
                                            uint64_t t299 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                            uint64_t t300 = gm_l30;
                                            if ((uintptr_t)t300 >= (uintptr_t)(t299)) gm_trap_index((uintptr_t)t300, t299, gm_srclv3pj5es0f8o, 193, 44);
                                            uint32_t t301 = GM_LD(uint32_t, (((uint8_t *)t298) + (uintptr_t)t300 * 4));
                                            uint64_t t302 = (uint64_t)t301;
                                            uint64_t r303; bool o304 = __builtin_add_overflow(t297, t302, &r303);
                                            if (o304) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 193, 24);
                                            uint64_t t305 = r303;
                                            uint64_t t306 = gm_l27;
                                            uint64_t r307; bool o308 = __builtin_add_overflow(t305, t306, &r307);
                                            if (o308) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 193, 24);
                                            uint64_t t309 = r307;
                                            gm_l31 = t309;
                                            void * t310 = GM_LD(void *, ((uint8_t *)&F.l10));
                                            uint64_t t311 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                            uint64_t t312 = gm_l30;
                                            uint64_t t313 = gm_l15;
                                            uint64_t r314; bool o315 = __builtin_add_overflow(t312, t313, &r314);
                                            if (o315) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 194, 19);
                                            uint64_t t316 = r314;
                                            if ((uintptr_t)t316 >= (uintptr_t)(t311)) gm_trap_index((uintptr_t)t316, t311, gm_srclv3pj5es0f8o, 194, 17);
                                            uint64_t t317 = gm_l31;
                                            uint32_t t318 = (uint32_t)t317;
                                            GM_ST(uint32_t, (((uint8_t *)t310) + (uintptr_t)t316 * 4), t318);
                                            uint64_t t319 = gm_l31;
                                            unsigned __int128 n320 = (unsigned __int128)((uint64_t)32ULL);
                                            if (n320 >= 64) gm_trap_shift((uint64_t)n320, "u64", gm_srclv3pj5es0f8o, 195, 21);
                                            uint64_t t321 = (uint64_t)(t319 >> (int)n320);
                                            gm_l27 = t321;
                                            goto gm_lb15;
                                        }
gm_lb16:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 192, 13);
                                    }
gm_lb15:;
                                }
gm_lb14:;
                                uint64_t t322 = gm_l29;
                                uint64_t t323 = (uint64_t)((uint64_t)t322 + (uint64_t)((uint64_t)1ULL));
                                gm_l29 = t323;
                            }
                        }
gm_lb12:;
                        void * t324 = GM_LD(void *, ((uint8_t *)&F.l10));
                        uint64_t t325 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                        uint64_t t326 = gm_l15;
                        uint64_t t327 = gm_l6;
                        uint64_t r328; bool o329 = __builtin_add_overflow(t326, t327, &r328);
                        if (o329) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 197, 15);
                        uint64_t t330 = r328;
                        if ((uintptr_t)t330 >= (uintptr_t)(t325)) gm_trap_index((uintptr_t)t330, t325, gm_srclv3pj5es0f8o, 197, 13);
                        void * t331 = GM_LD(void *, ((uint8_t *)&F.l10));
                        uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                        uint64_t t333 = gm_l15;
                        uint64_t t334 = gm_l6;
                        uint64_t r335; bool o336 = __builtin_add_overflow(t333, t334, &r335);
                        if (o336) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 197, 26);
                        uint64_t t337 = r335;
                        if ((uintptr_t)t337 >= (uintptr_t)(t332)) gm_trap_index((uintptr_t)t337, t332, gm_srclv3pj5es0f8o, 197, 24);
                        uint32_t t338 = GM_LD(uint32_t, (((uint8_t *)t331) + (uintptr_t)t337 * 4));
                        uint64_t t339 = gm_l27;
                        uint32_t t340 = (uint32_t)t339;
                        uint32_t t341 = (uint32_t)((uint32_t)t338 + (uint32_t)t340);
                        GM_ST(uint32_t, (((uint8_t *)t324) + (uintptr_t)t330 * 4), t341);
                    }
                    void * t342 = GM_LD(void *, ((uint8_t *)&F.l11));
                    uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                    uint64_t t344 = gm_l15;
                    if ((uintptr_t)t344 >= (uintptr_t)(t343)) gm_trap_index((uintptr_t)t344, t343, gm_srclv3pj5es0f8o, 199, 9);
                    uint64_t t345 = gm_l17;
                    uint32_t t346 = (uint32_t)t345;
                    GM_ST(uint32_t, (((uint8_t *)t342) + (uintptr_t)t344 * 4), t346);
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    {
        void * t347 = (void *)((uint8_t *)&F.l11);
        gm_f_trim_8rdppmk(t347);
        gm_trqfvmjtt4sij t348;
        gm_f_list_go2qg0b((void *)&t348, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l32 = t348;
        void * t349 = (void *)((uint8_t *)&F.l32);
        uint64_t t350 = gm_l6;
        gm_b0_1 t351 = gm_f_reserve_8hbo1q9((void *)NULL, cx, NULL, t349, t350);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l34 = ((uint64_t)0ULL);
        uint64_t t352 = gm_l6;
        gm_l33 = t352;
        {
            for (;;) {
                uint64_t t353 = gm_l34;
                uint64_t t354 = gm_l33;
                uint8_t t355 = (t353 < t354);
                if (!t355) {
                    goto gm_lb17;
                }
                {
                    {
                        {
                            uint64_t t356 = gm_l34;
                            gm_l35 = t356;
                            void * t357 = GM_LD(void *, ((uint8_t *)&F.l10));
                            uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                            uint64_t t359 = gm_l35;
                            if ((uintptr_t)t359 >= (uintptr_t)(t358)) gm_trap_index((uintptr_t)t359, t358, gm_srclv3pj5es0f8o, 206, 14);
                            uint32_t t360 = GM_LD(uint32_t, (((uint8_t *)t357) + (uintptr_t)t359 * 4));
                            gm_l36 = t360;
                            uint32_t t361 = gm_l8;
                            uint8_t t362 = (t361 > ((uint32_t)0ULL));
                            if (t362) {
                                void * t363 = GM_LD(void *, ((uint8_t *)&F.l10));
                                uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                uint64_t t365 = gm_l35;
                                uint64_t r366; bool o367 = __builtin_add_overflow(t365, ((uint64_t)1ULL), &r366);
                                if (o367) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 208, 21);
                                uint64_t t368 = r366;
                                if ((uintptr_t)t368 >= (uintptr_t)(t364)) gm_trap_index((uintptr_t)t368, t364, gm_srclv3pj5es0f8o, 208, 19);
                                uint32_t t369 = GM_LD(uint32_t, (((uint8_t *)t363) + (uintptr_t)t368 * 4));
                                gm_l37 = t369;
                                uint64_t t370 = gm_l35;
                                uint64_t r371; bool o372 = __builtin_add_overflow(t370, ((uint64_t)1ULL), &r371);
                                if (o372) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 209, 16);
                                uint64_t t373 = r371;
                                uint64_t t374 = gm_l6;
                                uint8_t t375 = ((t373 == t374));
                                if (t375) {
                                    gm_l37 = ((uint32_t)0ULL);
                                }
                                uint32_t t376 = gm_l36;
                                uint32_t t377 = gm_l8;
                                unsigned __int128 n378 = (unsigned __int128)t377;
                                if (n378 >= 32) gm_trap_shift((uint64_t)n378, "u32", gm_srclv3pj5es0f8o, 210, 18);
                                uint32_t t379 = (uint32_t)(t376 >> (int)n378);
                                uint32_t t380 = gm_l37;
                                uint32_t t381 = gm_l8;
                                uint32_t x384 = ((uint32_t)32ULL);
                                uint32_t r382 = (uint32_t)(x384 - t381); bool o383 = r382 > x384;
                                if (o383) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 210, 37);
                                uint32_t t385 = r382;
                                unsigned __int128 n386 = (unsigned __int128)t385;
                                if (n386 >= 32) gm_trap_shift((uint64_t)n386, "u32", gm_srclv3pj5es0f8o, 210, 29);
                                uint32_t t387 = (uint32_t)((uint32_t)t380 << (int)n386);
                                uint32_t t388 = (uint32_t)(t379 | t387);
                                gm_l36 = t388;
                            }
                            void * t389 = (void *)((uint8_t *)&F.l32);
                            uint32_t t390 = gm_l36;
                            gm_b0_1 t391 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t389, t390);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb20;
                        }
gm_lb21:;
                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 205, 5);
                    }
gm_lb20:;
                }
gm_lb19:;
                uint64_t t392 = gm_l34;
                uint64_t t393 = (uint64_t)((uint64_t)t392 + (uint64_t)((uint64_t)1ULL));
                gm_l34 = t393;
            }
        }
gm_lb17:;
        void * t394 = (void *)((uint8_t *)&F.l32);
        gm_f_trim_8rdppmk(t394);
        gm_trqfvmjtt4sij t395 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l11));
        gm_trqfvmjtt4sij t396 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l32));
        gm_td7pkamr64l0c t397;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t397 + 0), t395);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t397 + 40), t396);
        memmove(gm_out, (((uint8_t *)&t397) + 0), 80);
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
__attribute__((aligned(4))) void gm_f_mag_divrem_09qfqaq_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_mag_divrem_09qfqaq F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    uint32_t gm_l4; /* r */
    uint64_t gm_l6; /* n */
    uint64_t gm_l7; /* m */
    uint32_t gm_l8; /* s */
    uint64_t gm_l12; /* base */
    uint64_t gm_l13; /* vtop */
    uint64_t gm_l14; /* vnext */
    uint64_t gm_l15; /* j */
    uint64_t gm_l16; /* num */
    uint64_t gm_l17; /* qhat */
    uint64_t gm_l18; /* rhat */
    uint64_t gm_l19; /* carry */
    uint64_t gm_l20; /* borrow */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* i */
    uint64_t gm_l24; /* p */
    uint64_t gm_l25; /* t */
    uint64_t gm_l26; /* t */
    uint64_t gm_l27; /* c */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* i */
    uint64_t gm_l31; /* sum */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* i */
    uint32_t gm_l36; /* x */
    uint32_t gm_l37; /* hi */
    GM_STACK_CHECK(&F, 2783u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tfqiukge1b9q0 gm_l38;
    uint8_t gm_l39;
    {
        gm_b16_8 t23 = gm_l0;
        gm_b16_8 t24 = gm_l1;
        int32_t t25 = gm_f_mag_cmp_s39veq6(t23, t24);
        uint8_t t26 = (t25 < ((int32_t)0LL));
        if (t26) {
            {
                gm_trqfvmjtt4sij t27;
                gm_f_list_go2qg0b_s3ehn79((void *)&t27, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t27;
            }
            void * t28 = (void *)((uint8_t *)&F.l2);
            gm_b16_8 t29 = gm_l0;
            gm_b0_1 t30 = gm_f_extend_7hs67uj_s3ehn79((void *)NULL, cx, NULL, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                gm_trqfvmjtt4sij t31;
                gm_f_list_go2qg0b_s3ehn79((void *)&t31, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_trqfvmjtt4sij t32 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
                gm_td7pkamr64l0c t33;
                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 0), t31);
                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 40), t32);
                memmove(gm_out, (((uint8_t *)&t33) + 0), 80);
                goto gm_fdone;
            }
        }
        uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t35 = ((t34 == ((uint64_t)1ULL)));
        if (t35) {
            {
                gm_b16_8 t36 = gm_l0;
                void * t37 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t38, gm_srclv3pj5es0f8o, 150, 39);
                uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)t37) + (uintptr_t)((uint64_t)0ULL) * 4));
                gm_f_mag_divrem_small_1qs5pmr_s3ehn79((void *)&gm_l38, (void *)NULL, cx, NULL, t36, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l38), 40);
            }
            uint32_t t40 = GM_LD(uint32_t, (((uint8_t *)&gm_l38) + 40));
            gm_l4 = t40;
            {
                gm_trqfvmjtt4sij t41;
                gm_f_list_go2qg0b_s3ehn79((void *)&t41, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t41;
            }
            uint32_t t42 = gm_l4;
            uint8_t t43 = (t42 > ((uint32_t)0ULL));
            if (t43) {
                void * t44 = (void *)((uint8_t *)&F.l5);
                uint32_t t45 = gm_l4;
                gm_b0_1 t46 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t44, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_trqfvmjtt4sij t47 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
                gm_trqfvmjtt4sij t48 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
                gm_td7pkamr64l0c t49;
                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t49 + 0), t47);
                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t49 + 40), t48);
                memmove(gm_out, (((uint8_t *)&t49) + 0), 80);
                goto gm_fdone;
            }
        }
        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l6 = t50;
        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t52 = gm_l6;
        uint64_t x55 = t51;
        uint64_t r53 = (uint64_t)(x55 - t52); bool o54 = r53 > x55;
        if (o54) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 156, 10);
        uint64_t t56 = r53;
        gm_l7 = t56;
        void * t57 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t59 = gm_l6;
        uint64_t x62 = t59;
        uint64_t r60 = (uint64_t)(x62 - ((uint64_t)1ULL)); bool o61 = r60 > x62;
        if (o61) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 157, 17);
        uint64_t t63 = r60;
        if ((uintptr_t)t63 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t63, t58, gm_srclv3pj5es0f8o, 157, 15);
        uint32_t t64 = GM_LD(uint32_t, (((uint8_t *)t57) + (uintptr_t)t63 * 4));
        uint32_t t65 = (uint32_t)gm_clz(((unsigned __int128)(uint32_t)(t64) & (((unsigned __int128)1 << 32) - 1)), 32);
        gm_l8 = t65;
        gm_b16_8 t66 = gm_l1;
        uint32_t t67 = gm_l8;
        gm_f_shl_small_pijgvpq_s3ehn79((void *)&F.l9, (void *)NULL, cx, NULL, t66, t67, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t68 = gm_l0;
        uint32_t t69 = gm_l8;
        gm_f_shl_small_pijgvpq_s3ehn79((void *)&F.l10, (void *)NULL, cx, NULL, t68, t69, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint64_t t70 = gm_l7;
        uint64_t r71; bool o72 = __builtin_add_overflow(t70, ((uint64_t)1ULL), &r71);
        if (o72) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 160, 16);
        uint64_t t73 = r71;
        gm_trqfvmjtt4sij t74;
        gm_f_zeros_h0vjgnm_s3ehn79((void *)&t74, (void *)NULL, cx, NULL, t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t74;
        gm_l12 = ((uint64_t)4294967296ULL);
        void * t75 = GM_LD(void *, ((uint8_t *)&F.l9));
        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        uint64_t t77 = gm_l6;
        uint64_t x80 = t77;
        uint64_t r78 = (uint64_t)(x80 - ((uint64_t)1ULL)); bool o79 = r78 > x80;
        if (o79) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 162, 19);
        uint64_t t81 = r78;
        if ((uintptr_t)t81 >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)t81, t76, gm_srclv3pj5es0f8o, 162, 17);
        uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)t75) + (uintptr_t)t81 * 4));
        uint64_t t83 = (uint64_t)t82;
        gm_l13 = t83;
        void * t84 = GM_LD(void *, ((uint8_t *)&F.l9));
        uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        uint64_t t86 = gm_l6;
        uint64_t x89 = t86;
        uint64_t r87 = (uint64_t)(x89 - ((uint64_t)2ULL)); bool o88 = r87 > x89;
        if (o88) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 163, 20);
        uint64_t t90 = r87;
        if ((uintptr_t)t90 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t90, t85, gm_srclv3pj5es0f8o, 163, 18);
        uint32_t t91 = GM_LD(uint32_t, (((uint8_t *)t84) + (uintptr_t)t90 * 4));
        uint64_t t92 = (uint64_t)t91;
        gm_l14 = t92;
        uint64_t t93 = gm_l7;
        uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
        if (o95) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 164, 10);
        uint64_t t96 = r94;
        gm_l15 = t96;
        {
            for (;;) {
                uint64_t t97 = gm_l15;
                uint8_t t98 = (t97 > ((uint64_t)0ULL));
                if (!t98) {
                    goto gm_lb1;
                }
                {
                    uint64_t t99 = gm_l15;
                    uint64_t x102 = t99;
                    uint64_t r100 = (uint64_t)(x102 - ((uint64_t)1ULL)); bool o101 = r100 > x102;
                    if (o101) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 166, 9);
                    uint64_t t103 = r100;
                    gm_l15 = t103;
                    void * t104 = GM_LD(void *, ((uint8_t *)&F.l10));
                    uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                    uint64_t t106 = gm_l15;
                    uint64_t t107 = gm_l6;
                    uint64_t r108; bool o109 = __builtin_add_overflow(t106, t107, &r108);
                    if (o109) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 167, 23);
                    uint64_t t110 = r108;
                    if ((uintptr_t)t110 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t110, t105, gm_srclv3pj5es0f8o, 167, 21);
                    uint32_t t111 = GM_LD(uint32_t, (((uint8_t *)t104) + (uintptr_t)t110 * 4));
                    uint64_t t112 = (uint64_t)t111;
                    unsigned __int128 n113 = (unsigned __int128)((uint64_t)32ULL);
                    if (n113 >= 64) gm_trap_shift((uint64_t)n113, "u64", gm_srclv3pj5es0f8o, 167, 17);
                    uint64_t t114 = (uint64_t)((uint64_t)t112 << (int)n113);
                    void * t115 = GM_LD(void *, ((uint8_t *)&F.l10));
                    uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                    uint64_t t117 = gm_l15;
                    uint64_t t118 = gm_l6;
                    uint64_t r119; bool o120 = __builtin_add_overflow(t117, t118, &r119);
                    if (o120) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 167, 47);
                    uint64_t t121 = r119;
                    uint64_t x124 = t121;
                    uint64_t r122 = (uint64_t)(x124 - ((uint64_t)1ULL)); bool o123 = r122 > x124;
                    if (o123) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 167, 47);
                    uint64_t t125 = r122;
                    if ((uintptr_t)t125 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t125, t116, gm_srclv3pj5es0f8o, 167, 45);
                    uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)t115) + (uintptr_t)t125 * 4));
                    uint64_t t127 = (uint64_t)t126;
                    uint64_t t128 = (uint64_t)(t114 | t127);
                    gm_l16 = t128;
                    uint64_t t129 = gm_l16;
                    uint64_t t130 = gm_l13;
                    if (t130 == 0) gm_trap("division by zero", gm_srclv3pj5es0f8o, 168, 17);
                    uint64_t t131 = (uint64_t)(t129 / t130);
                    gm_l17 = t131;
                    uint64_t t132 = gm_l16;
                    uint64_t t133 = gm_l13;
                    if (t133 == 0) gm_trap("division by zero", gm_srclv3pj5es0f8o, 169, 17);
                    uint64_t t134 = (uint64_t)(t132 % t133);
                    gm_l18 = t134;
                    {
                        for (;;) {
                            uint64_t t135 = gm_l17;
                            uint64_t t136 = gm_l12;
                            uint8_t t137 = (t135 >= t136);
                            if (t137) {
                                gm_l39 = ((uint8_t)1);
                            } else {
                                uint64_t t138 = gm_l17;
                                uint64_t t139 = gm_l14;
                                uint64_t r140; bool o141 = __builtin_mul_overflow(t138, t139, &r140);
                                if (o141) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 170, 31);
                                uint64_t t142 = r140;
                                uint64_t t143 = gm_l18;
                                unsigned __int128 n144 = (unsigned __int128)((uint64_t)32ULL);
                                if (n144 >= 64) gm_trap_shift((uint64_t)n144, "u64", gm_srclv3pj5es0f8o, 170, 48);
                                uint64_t t145 = (uint64_t)((uint64_t)t143 << (int)n144);
                                void * t146 = GM_LD(void *, ((uint8_t *)&F.l10));
                                uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                uint64_t t148 = gm_l15;
                                uint64_t t149 = gm_l6;
                                uint64_t r150; bool o151 = __builtin_add_overflow(t148, t149, &r150);
                                if (o151) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 170, 69);
                                uint64_t t152 = r150;
                                uint64_t x155 = t152;
                                uint64_t r153 = (uint64_t)(x155 - ((uint64_t)2ULL)); bool o154 = r153 > x155;
                                if (o154) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 170, 69);
                                uint64_t t156 = r153;
                                if ((uintptr_t)t156 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t156, t147, gm_srclv3pj5es0f8o, 170, 67);
                                uint32_t t157 = GM_LD(uint32_t, (((uint8_t *)t146) + (uintptr_t)t156 * 4));
                                uint64_t t158 = (uint64_t)t157;
                                uint64_t t159 = (uint64_t)(t145 | t158);
                                uint8_t t160 = (t142 > t159);
                                gm_l39 = t160;
                            }
                            uint8_t t161 = gm_l39;
                            if (!t161) {
                                goto gm_lb4;
                            }
                            {
                                uint64_t t162 = gm_l17;
                                uint64_t x165 = t162;
                                uint64_t r163 = (uint64_t)(x165 - ((uint64_t)1ULL)); bool o164 = r163 > x165;
                                if (o164) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 171, 13);
                                uint64_t t166 = r163;
                                gm_l17 = t166;
                                uint64_t t167 = gm_l18;
                                uint64_t t168 = gm_l13;
                                uint64_t r169; bool o170 = __builtin_add_overflow(t167, t168, &r169);
                                if (o170) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 172, 13);
                                uint64_t t171 = r169;
                                gm_l18 = t171;
                                uint64_t t172 = gm_l18;
                                uint64_t t173 = gm_l12;
                                uint8_t t174 = (t172 >= t173);
                                if (t174) {
                                    goto gm_lb4;
                                }
                            }
gm_lb6:;
                        }
                    }
gm_lb4:;
                    gm_l19 = ((uint64_t)0ULL);
                    gm_l20 = ((uint64_t)0ULL);
                    gm_l22 = ((uint64_t)0ULL);
                    uint64_t t175 = gm_l6;
                    gm_l21 = t175;
                    {
                        for (;;) {
                            uint64_t t176 = gm_l22;
                            uint64_t t177 = gm_l21;
                            uint8_t t178 = (t176 < t177);
                            if (!t178) {
                                goto gm_lb7;
                            }
                            {
                                {
                                    {
                                        uint64_t t179 = gm_l22;
                                        gm_l23 = t179;
                                        uint64_t t180 = gm_l17;
                                        void * t181 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        uint64_t t183 = gm_l23;
                                        if ((uintptr_t)t183 >= (uintptr_t)(t182)) gm_trap_index((uintptr_t)t183, t182, gm_srclv3pj5es0f8o, 179, 29);
                                        uint32_t t184 = GM_LD(uint32_t, (((uint8_t *)t181) + (uintptr_t)t183 * 4));
                                        uint64_t t185 = (uint64_t)t184;
                                        uint64_t r186; bool o187 = __builtin_mul_overflow(t180, t185, &r186);
                                        if (o187) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 179, 18);
                                        uint64_t t188 = r186;
                                        uint64_t t189 = gm_l19;
                                        uint64_t r190; bool o191 = __builtin_add_overflow(t188, t189, &r190);
                                        if (o191) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 179, 18);
                                        uint64_t t192 = r190;
                                        gm_l24 = t192;
                                        uint64_t t193 = gm_l24;
                                        unsigned __int128 n194 = (unsigned __int128)((uint64_t)32ULL);
                                        if (n194 >= 64) gm_trap_shift((uint64_t)n194, "u64", gm_srclv3pj5es0f8o, 180, 21);
                                        uint64_t t195 = (uint64_t)(t193 >> (int)n194);
                                        gm_l19 = t195;
                                        void * t196 = GM_LD(void *, ((uint8_t *)&F.l10));
                                        uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                        uint64_t t198 = gm_l23;
                                        uint64_t t199 = gm_l15;
                                        uint64_t r200; bool o201 = __builtin_add_overflow(t198, t199, &r200);
                                        if (o201) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 181, 24);
                                        uint64_t t202 = r200;
                                        if ((uintptr_t)t202 >= (uintptr_t)(t197)) gm_trap_index((uintptr_t)t202, t197, gm_srclv3pj5es0f8o, 181, 22);
                                        uint32_t t203 = GM_LD(uint32_t, (((uint8_t *)t196) + (uintptr_t)t202 * 4));
                                        uint64_t t204 = (uint64_t)t203;
                                        uint64_t t205 = gm_l12;
                                        uint64_t r206; bool o207 = __builtin_add_overflow(t204, t205, &r206);
                                        if (o207) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 181, 18);
                                        uint64_t t208 = r206;
                                        uint64_t t209 = gm_l24;
                                        uint64_t t210 = (uint64_t)(t209 & ((uint64_t)4294967295ULL));
                                        uint64_t x213 = t208;
                                        uint64_t r211 = (uint64_t)(x213 - t210); bool o212 = r211 > x213;
                                        if (o212) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 181, 18);
                                        uint64_t t214 = r211;
                                        uint64_t t215 = gm_l20;
                                        uint64_t x218 = t214;
                                        uint64_t r216 = (uint64_t)(x218 - t215); bool o217 = r216 > x218;
                                        if (o217) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 181, 18);
                                        uint64_t t219 = r216;
                                        gm_l25 = t219;
                                        void * t220 = GM_LD(void *, ((uint8_t *)&F.l10));
                                        uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                        uint64_t t222 = gm_l23;
                                        uint64_t t223 = gm_l15;
                                        uint64_t r224; bool o225 = __builtin_add_overflow(t222, t223, &r224);
                                        if (o225) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 182, 15);
                                        uint64_t t226 = r224;
                                        if ((uintptr_t)t226 >= (uintptr_t)(t221)) gm_trap_index((uintptr_t)t226, t221, gm_srclv3pj5es0f8o, 182, 13);
                                        uint64_t t227 = gm_l25;
                                        uint32_t t228 = (uint32_t)t227;
                                        GM_ST(uint32_t, (((uint8_t *)t220) + (uintptr_t)t226 * 4), t228);
                                        uint64_t t229 = gm_l25;
                                        unsigned __int128 n230 = (unsigned __int128)((uint64_t)32ULL);
                                        if (n230 >= 64) gm_trap_shift((uint64_t)n230, "u64", gm_srclv3pj5es0f8o, 183, 27);
                                        uint64_t t231 = (uint64_t)(t229 >> (int)n230);
                                        uint64_t x234 = ((uint64_t)1ULL);
                                        uint64_t r232 = (uint64_t)(x234 - t231); bool o233 = r232 > x234;
                                        if (o233) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 183, 22);
                                        uint64_t t235 = r232;
                                        gm_l20 = t235;
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 178, 9);
                                }
gm_lb10:;
                            }
gm_lb9:;
                            uint64_t t236 = gm_l22;
                            uint64_t t237 = (uint64_t)((uint64_t)t236 + (uint64_t)((uint64_t)1ULL));
                            gm_l22 = t237;
                        }
                    }
gm_lb7:;
                    void * t238 = GM_LD(void *, ((uint8_t *)&F.l10));
                    uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                    uint64_t t240 = gm_l15;
                    uint64_t t241 = gm_l6;
                    uint64_t r242; bool o243 = __builtin_add_overflow(t240, t241, &r242);
                    if (o243) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 185, 20);
                    uint64_t t244 = r242;
                    if ((uintptr_t)t244 >= (uintptr_t)(t239)) gm_trap_index((uintptr_t)t244, t239, gm_srclv3pj5es0f8o, 185, 18);
                    uint32_t t245 = GM_LD(uint32_t, (((uint8_t *)t238) + (uintptr_t)t244 * 4));
                    uint64_t t246 = (uint64_t)t245;
                    uint64_t t247 = gm_l12;
                    uint64_t r248; bool o249 = __builtin_add_overflow(t246, t247, &r248);
                    if (o249) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 185, 14);
                    uint64_t t250 = r248;
                    uint64_t t251 = gm_l19;
                    uint64_t x254 = t250;
                    uint64_t r252 = (uint64_t)(x254 - t251); bool o253 = r252 > x254;
                    if (o253) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 185, 14);
                    uint64_t t255 = r252;
                    uint64_t t256 = gm_l20;
                    uint64_t x259 = t255;
                    uint64_t r257 = (uint64_t)(x259 - t256); bool o258 = r257 > x259;
                    if (o258) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 185, 14);
                    uint64_t t260 = r257;
                    gm_l26 = t260;
                    void * t261 = GM_LD(void *, ((uint8_t *)&F.l10));
                    uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                    uint64_t t263 = gm_l15;
                    uint64_t t264 = gm_l6;
                    uint64_t r265; bool o266 = __builtin_add_overflow(t263, t264, &r265);
                    if (o266) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 186, 11);
                    uint64_t t267 = r265;
                    if ((uintptr_t)t267 >= (uintptr_t)(t262)) gm_trap_index((uintptr_t)t267, t262, gm_srclv3pj5es0f8o, 186, 9);
                    uint64_t t268 = gm_l26;
                    uint32_t t269 = (uint32_t)t268;
                    GM_ST(uint32_t, (((uint8_t *)t261) + (uintptr_t)t267 * 4), t269);
                    uint64_t t270 = gm_l26;
                    unsigned __int128 n271 = (unsigned __int128)((uint64_t)32ULL);
                    if (n271 >= 64) gm_trap_shift((uint64_t)n271, "u64", gm_srclv3pj5es0f8o, 187, 23);
                    uint64_t t272 = (uint64_t)(t270 >> (int)n271);
                    uint64_t x275 = ((uint64_t)1ULL);
                    uint64_t r273 = (uint64_t)(x275 - t272); bool o274 = r273 > x275;
                    if (o274) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 187, 18);
                    uint64_t t276 = r273;
                    gm_l20 = t276;
                    uint64_t t277 = gm_l20;
                    uint8_t t278 = (t277 > ((uint64_t)0ULL));
                    if (t278) {
                        uint64_t t279 = gm_l17;
                        uint64_t x282 = t279;
                        uint64_t r280 = (uint64_t)(x282 - ((uint64_t)1ULL)); bool o281 = r280 > x282;
                        if (o281) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 190, 13);
                        uint64_t t283 = r280;
                        gm_l17 = t283;
                        gm_l27 = ((uint64_t)0ULL);
                        gm_l29 = ((uint64_t)0ULL);
                        uint64_t t284 = gm_l6;
                        gm_l28 = t284;
                        {
                            for (;;) {
                                uint64_t t285 = gm_l29;
                                uint64_t t286 = gm_l28;
                                uint8_t t287 = (t285 < t286);
                                if (!t287) {
                                    goto gm_lb12;
                                }
                                {
                                    {
                                        {
                                            uint64_t t288 = gm_l29;
                                            gm_l30 = t288;
                                            void * t289 = GM_LD(void *, ((uint8_t *)&F.l10));
                                            uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                            uint64_t t291 = gm_l30;
                                            uint64_t t292 = gm_l15;
                                            uint64_t r293; bool o294 = __builtin_add_overflow(t291, t292, &r293);
                                            if (o294) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 193, 30);
                                            uint64_t t295 = r293;
                                            if ((uintptr_t)t295 >= (uintptr_t)(t290)) gm_trap_index((uintptr_t)t295, t290, gm_srclv3pj5es0f8o, 193, 28);
                                            uint32_t t296 = GM_LD(uint32_t, (((uint8_t *)t289) + (uintptr_t)t295 * 4));
                                            uint64_t t297 = (uint64_t)t296;
                                            void * t298 = GM_LD(void *, ((uint8_t *)&F.l9));
                                            uint64_t t299 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                            uint64_t t300 = gm_l30;
                                            if ((uintptr_t)t300 >= (uintptr_t)(t299)) gm_trap_index((uintptr_t)t300, t299, gm_srclv3pj5es0f8o, 193, 44);
                                            uint32_t t301 = GM_LD(uint32_t, (((uint8_t *)t298) + (uintptr_t)t300 * 4));
                                            uint64_t t302 = (uint64_t)t301;
                                            uint64_t r303; bool o304 = __builtin_add_overflow(t297, t302, &r303);
                                            if (o304) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 193, 24);
                                            uint64_t t305 = r303;
                                            uint64_t t306 = gm_l27;
                                            uint64_t r307; bool o308 = __builtin_add_overflow(t305, t306, &r307);
                                            if (o308) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 193, 24);
                                            uint64_t t309 = r307;
                                            gm_l31 = t309;
                                            void * t310 = GM_LD(void *, ((uint8_t *)&F.l10));
                                            uint64_t t311 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                            uint64_t t312 = gm_l30;
                                            uint64_t t313 = gm_l15;
                                            uint64_t r314; bool o315 = __builtin_add_overflow(t312, t313, &r314);
                                            if (o315) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 194, 19);
                                            uint64_t t316 = r314;
                                            if ((uintptr_t)t316 >= (uintptr_t)(t311)) gm_trap_index((uintptr_t)t316, t311, gm_srclv3pj5es0f8o, 194, 17);
                                            uint64_t t317 = gm_l31;
                                            uint32_t t318 = (uint32_t)t317;
                                            GM_ST(uint32_t, (((uint8_t *)t310) + (uintptr_t)t316 * 4), t318);
                                            uint64_t t319 = gm_l31;
                                            unsigned __int128 n320 = (unsigned __int128)((uint64_t)32ULL);
                                            if (n320 >= 64) gm_trap_shift((uint64_t)n320, "u64", gm_srclv3pj5es0f8o, 195, 21);
                                            uint64_t t321 = (uint64_t)(t319 >> (int)n320);
                                            gm_l27 = t321;
                                            goto gm_lb15;
                                        }
gm_lb16:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 192, 13);
                                    }
gm_lb15:;
                                }
gm_lb14:;
                                uint64_t t322 = gm_l29;
                                uint64_t t323 = (uint64_t)((uint64_t)t322 + (uint64_t)((uint64_t)1ULL));
                                gm_l29 = t323;
                            }
                        }
gm_lb12:;
                        void * t324 = GM_LD(void *, ((uint8_t *)&F.l10));
                        uint64_t t325 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                        uint64_t t326 = gm_l15;
                        uint64_t t327 = gm_l6;
                        uint64_t r328; bool o329 = __builtin_add_overflow(t326, t327, &r328);
                        if (o329) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 197, 15);
                        uint64_t t330 = r328;
                        if ((uintptr_t)t330 >= (uintptr_t)(t325)) gm_trap_index((uintptr_t)t330, t325, gm_srclv3pj5es0f8o, 197, 13);
                        void * t331 = GM_LD(void *, ((uint8_t *)&F.l10));
                        uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                        uint64_t t333 = gm_l15;
                        uint64_t t334 = gm_l6;
                        uint64_t r335; bool o336 = __builtin_add_overflow(t333, t334, &r335);
                        if (o336) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 197, 26);
                        uint64_t t337 = r335;
                        if ((uintptr_t)t337 >= (uintptr_t)(t332)) gm_trap_index((uintptr_t)t337, t332, gm_srclv3pj5es0f8o, 197, 24);
                        uint32_t t338 = GM_LD(uint32_t, (((uint8_t *)t331) + (uintptr_t)t337 * 4));
                        uint64_t t339 = gm_l27;
                        uint32_t t340 = (uint32_t)t339;
                        uint32_t t341 = (uint32_t)((uint32_t)t338 + (uint32_t)t340);
                        GM_ST(uint32_t, (((uint8_t *)t324) + (uintptr_t)t330 * 4), t341);
                    }
                    void * t342 = GM_LD(void *, ((uint8_t *)&F.l11));
                    uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                    uint64_t t344 = gm_l15;
                    if ((uintptr_t)t344 >= (uintptr_t)(t343)) gm_trap_index((uintptr_t)t344, t343, gm_srclv3pj5es0f8o, 199, 9);
                    uint64_t t345 = gm_l17;
                    uint32_t t346 = (uint32_t)t345;
                    GM_ST(uint32_t, (((uint8_t *)t342) + (uintptr_t)t344 * 4), t346);
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    {
        void * t347 = (void *)((uint8_t *)&F.l11);
        gm_f_trim_8rdppmk(t347);
        gm_trqfvmjtt4sij t348;
        gm_f_list_go2qg0b_s3ehn79((void *)&t348, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l32 = t348;
        void * t349 = (void *)((uint8_t *)&F.l32);
        uint64_t t350 = gm_l6;
        gm_b0_1 t351 = gm_f_reserve_8hbo1q9_s3ehn79((void *)NULL, cx, NULL, t349, t350);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l34 = ((uint64_t)0ULL);
        uint64_t t352 = gm_l6;
        gm_l33 = t352;
        {
            for (;;) {
                uint64_t t353 = gm_l34;
                uint64_t t354 = gm_l33;
                uint8_t t355 = (t353 < t354);
                if (!t355) {
                    goto gm_lb17;
                }
                {
                    {
                        {
                            uint64_t t356 = gm_l34;
                            gm_l35 = t356;
                            void * t357 = GM_LD(void *, ((uint8_t *)&F.l10));
                            uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                            uint64_t t359 = gm_l35;
                            if ((uintptr_t)t359 >= (uintptr_t)(t358)) gm_trap_index((uintptr_t)t359, t358, gm_srclv3pj5es0f8o, 206, 14);
                            uint32_t t360 = GM_LD(uint32_t, (((uint8_t *)t357) + (uintptr_t)t359 * 4));
                            gm_l36 = t360;
                            uint32_t t361 = gm_l8;
                            uint8_t t362 = (t361 > ((uint32_t)0ULL));
                            if (t362) {
                                void * t363 = GM_LD(void *, ((uint8_t *)&F.l10));
                                uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                uint64_t t365 = gm_l35;
                                uint64_t r366; bool o367 = __builtin_add_overflow(t365, ((uint64_t)1ULL), &r366);
                                if (o367) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 208, 21);
                                uint64_t t368 = r366;
                                if ((uintptr_t)t368 >= (uintptr_t)(t364)) gm_trap_index((uintptr_t)t368, t364, gm_srclv3pj5es0f8o, 208, 19);
                                uint32_t t369 = GM_LD(uint32_t, (((uint8_t *)t363) + (uintptr_t)t368 * 4));
                                gm_l37 = t369;
                                uint64_t t370 = gm_l35;
                                uint64_t r371; bool o372 = __builtin_add_overflow(t370, ((uint64_t)1ULL), &r371);
                                if (o372) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 209, 16);
                                uint64_t t373 = r371;
                                uint64_t t374 = gm_l6;
                                uint8_t t375 = ((t373 == t374));
                                if (t375) {
                                    gm_l37 = ((uint32_t)0ULL);
                                }
                                uint32_t t376 = gm_l36;
                                uint32_t t377 = gm_l8;
                                unsigned __int128 n378 = (unsigned __int128)t377;
                                if (n378 >= 32) gm_trap_shift((uint64_t)n378, "u32", gm_srclv3pj5es0f8o, 210, 18);
                                uint32_t t379 = (uint32_t)(t376 >> (int)n378);
                                uint32_t t380 = gm_l37;
                                uint32_t t381 = gm_l8;
                                uint32_t x384 = ((uint32_t)32ULL);
                                uint32_t r382 = (uint32_t)(x384 - t381); bool o383 = r382 > x384;
                                if (o383) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 210, 37);
                                uint32_t t385 = r382;
                                unsigned __int128 n386 = (unsigned __int128)t385;
                                if (n386 >= 32) gm_trap_shift((uint64_t)n386, "u32", gm_srclv3pj5es0f8o, 210, 29);
                                uint32_t t387 = (uint32_t)((uint32_t)t380 << (int)n386);
                                uint32_t t388 = (uint32_t)(t379 | t387);
                                gm_l36 = t388;
                            }
                            void * t389 = (void *)((uint8_t *)&F.l32);
                            uint32_t t390 = gm_l36;
                            gm_b0_1 t391 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t389, t390);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb20;
                        }
gm_lb21:;
                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 205, 5);
                    }
gm_lb20:;
                }
gm_lb19:;
                uint64_t t392 = gm_l34;
                uint64_t t393 = (uint64_t)((uint64_t)t392 + (uint64_t)((uint64_t)1ULL));
                gm_l34 = t393;
            }
        }
gm_lb17:;
        void * t394 = (void *)((uint8_t *)&F.l32);
        gm_f_trim_8rdppmk(t394);
        gm_trqfvmjtt4sij t395 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l11));
        gm_trqfvmjtt4sij t396 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l32));
        gm_td7pkamr64l0c t397;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t397 + 0), t395);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t397 + 40), t396);
        memmove(gm_out, (((uint8_t *)&t397) + 0), 80);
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
__attribute__((aligned(4))) void gm_f_mag_divrem_09qfqaq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_mag_divrem_09qfqaq F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    uint32_t gm_l4; /* r */
    uint64_t gm_l6; /* n */
    uint64_t gm_l7; /* m */
    uint32_t gm_l8; /* s */
    uint64_t gm_l12; /* base */
    uint64_t gm_l13; /* vtop */
    uint64_t gm_l14; /* vnext */
    uint64_t gm_l15; /* j */
    uint64_t gm_l16; /* num */
    uint64_t gm_l17; /* qhat */
    uint64_t gm_l18; /* rhat */
    uint64_t gm_l19; /* carry */
    uint64_t gm_l20; /* borrow */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* i */
    uint64_t gm_l24; /* p */
    uint64_t gm_l25; /* t */
    uint64_t gm_l26; /* t */
    uint64_t gm_l27; /* c */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* i */
    uint64_t gm_l31; /* sum */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* i */
    uint32_t gm_l36; /* x */
    uint32_t gm_l37; /* hi */
    GM_STACK_CHECK(&F, 2783u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tfqiukge1b9q0 gm_l38;
    uint8_t gm_l39;
    {
        gm_b16_8 t23 = gm_l0;
        gm_b16_8 t24 = gm_l1;
        int32_t t25 = gm_f_mag_cmp_s39veq6(t23, t24);
        uint8_t t26 = (t25 < ((int32_t)0LL));
        if (t26) {
            {
                gm_trqfvmjtt4sij t27;
                gm_f_list_go2qg0b_s8bq5vr((void *)&t27, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t27;
            }
            void * t28 = (void *)((uint8_t *)&F.l2);
            gm_b16_8 t29 = gm_l0;
            gm_b0_1 t30 = gm_f_extend_7hs67uj_s8bq5vr((void *)NULL, cx, NULL, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                gm_trqfvmjtt4sij t31;
                gm_f_list_go2qg0b_s8bq5vr((void *)&t31, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_trqfvmjtt4sij t32 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
                gm_td7pkamr64l0c t33;
                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 0), t31);
                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 40), t32);
                memmove(gm_out, (((uint8_t *)&t33) + 0), 80);
                goto gm_fdone;
            }
        }
        uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t35 = ((t34 == ((uint64_t)1ULL)));
        if (t35) {
            {
                gm_b16_8 t36 = gm_l0;
                void * t37 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t38, gm_srclv3pj5es0f8o, 150, 39);
                uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)t37) + (uintptr_t)((uint64_t)0ULL) * 4));
                gm_f_mag_divrem_small_1qs5pmr_s8bq5vr((void *)&gm_l38, (void *)NULL, cx, NULL, t36, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l38), 40);
            }
            uint32_t t40 = GM_LD(uint32_t, (((uint8_t *)&gm_l38) + 40));
            gm_l4 = t40;
            {
                gm_trqfvmjtt4sij t41;
                gm_f_list_go2qg0b_s8bq5vr((void *)&t41, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t41;
            }
            uint32_t t42 = gm_l4;
            uint8_t t43 = (t42 > ((uint32_t)0ULL));
            if (t43) {
                void * t44 = (void *)((uint8_t *)&F.l5);
                uint32_t t45 = gm_l4;
                gm_b0_1 t46 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t44, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_trqfvmjtt4sij t47 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
                gm_trqfvmjtt4sij t48 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
                gm_td7pkamr64l0c t49;
                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t49 + 0), t47);
                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t49 + 40), t48);
                memmove(gm_out, (((uint8_t *)&t49) + 0), 80);
                goto gm_fdone;
            }
        }
        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l6 = t50;
        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t52 = gm_l6;
        uint64_t x55 = t51;
        uint64_t r53 = (uint64_t)(x55 - t52); bool o54 = r53 > x55;
        if (o54) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 156, 10);
        uint64_t t56 = r53;
        gm_l7 = t56;
        void * t57 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t59 = gm_l6;
        uint64_t x62 = t59;
        uint64_t r60 = (uint64_t)(x62 - ((uint64_t)1ULL)); bool o61 = r60 > x62;
        if (o61) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 157, 17);
        uint64_t t63 = r60;
        if ((uintptr_t)t63 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t63, t58, gm_srclv3pj5es0f8o, 157, 15);
        uint32_t t64 = GM_LD(uint32_t, (((uint8_t *)t57) + (uintptr_t)t63 * 4));
        uint32_t t65 = (uint32_t)gm_clz(((unsigned __int128)(uint32_t)(t64) & (((unsigned __int128)1 << 32) - 1)), 32);
        gm_l8 = t65;
        gm_b16_8 t66 = gm_l1;
        uint32_t t67 = gm_l8;
        gm_f_shl_small_pijgvpq_s8bq5vr((void *)&F.l9, (void *)NULL, cx, NULL, t66, t67, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t68 = gm_l0;
        uint32_t t69 = gm_l8;
        gm_f_shl_small_pijgvpq_s8bq5vr((void *)&F.l10, (void *)NULL, cx, NULL, t68, t69, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint64_t t70 = gm_l7;
        uint64_t r71; bool o72 = __builtin_add_overflow(t70, ((uint64_t)1ULL), &r71);
        if (o72) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 160, 16);
        uint64_t t73 = r71;
        gm_trqfvmjtt4sij t74;
        gm_f_zeros_h0vjgnm_s8bq5vr((void *)&t74, (void *)NULL, cx, NULL, t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t74;
        gm_l12 = ((uint64_t)4294967296ULL);
        void * t75 = GM_LD(void *, ((uint8_t *)&F.l9));
        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        uint64_t t77 = gm_l6;
        uint64_t x80 = t77;
        uint64_t r78 = (uint64_t)(x80 - ((uint64_t)1ULL)); bool o79 = r78 > x80;
        if (o79) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 162, 19);
        uint64_t t81 = r78;
        if ((uintptr_t)t81 >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)t81, t76, gm_srclv3pj5es0f8o, 162, 17);
        uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)t75) + (uintptr_t)t81 * 4));
        uint64_t t83 = (uint64_t)t82;
        gm_l13 = t83;
        void * t84 = GM_LD(void *, ((uint8_t *)&F.l9));
        uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        uint64_t t86 = gm_l6;
        uint64_t x89 = t86;
        uint64_t r87 = (uint64_t)(x89 - ((uint64_t)2ULL)); bool o88 = r87 > x89;
        if (o88) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 163, 20);
        uint64_t t90 = r87;
        if ((uintptr_t)t90 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t90, t85, gm_srclv3pj5es0f8o, 163, 18);
        uint32_t t91 = GM_LD(uint32_t, (((uint8_t *)t84) + (uintptr_t)t90 * 4));
        uint64_t t92 = (uint64_t)t91;
        gm_l14 = t92;
        uint64_t t93 = gm_l7;
        uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
        if (o95) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 164, 10);
        uint64_t t96 = r94;
        gm_l15 = t96;
        {
            for (;;) {
                uint64_t t97 = gm_l15;
                uint8_t t98 = (t97 > ((uint64_t)0ULL));
                if (!t98) {
                    goto gm_lb1;
                }
                {
                    uint64_t t99 = gm_l15;
                    uint64_t x102 = t99;
                    uint64_t r100 = (uint64_t)(x102 - ((uint64_t)1ULL)); bool o101 = r100 > x102;
                    if (o101) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 166, 9);
                    uint64_t t103 = r100;
                    gm_l15 = t103;
                    void * t104 = GM_LD(void *, ((uint8_t *)&F.l10));
                    uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                    uint64_t t106 = gm_l15;
                    uint64_t t107 = gm_l6;
                    uint64_t r108; bool o109 = __builtin_add_overflow(t106, t107, &r108);
                    if (o109) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 167, 23);
                    uint64_t t110 = r108;
                    if ((uintptr_t)t110 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t110, t105, gm_srclv3pj5es0f8o, 167, 21);
                    uint32_t t111 = GM_LD(uint32_t, (((uint8_t *)t104) + (uintptr_t)t110 * 4));
                    uint64_t t112 = (uint64_t)t111;
                    unsigned __int128 n113 = (unsigned __int128)((uint64_t)32ULL);
                    if (n113 >= 64) gm_trap_shift((uint64_t)n113, "u64", gm_srclv3pj5es0f8o, 167, 17);
                    uint64_t t114 = (uint64_t)((uint64_t)t112 << (int)n113);
                    void * t115 = GM_LD(void *, ((uint8_t *)&F.l10));
                    uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                    uint64_t t117 = gm_l15;
                    uint64_t t118 = gm_l6;
                    uint64_t r119; bool o120 = __builtin_add_overflow(t117, t118, &r119);
                    if (o120) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 167, 47);
                    uint64_t t121 = r119;
                    uint64_t x124 = t121;
                    uint64_t r122 = (uint64_t)(x124 - ((uint64_t)1ULL)); bool o123 = r122 > x124;
                    if (o123) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 167, 47);
                    uint64_t t125 = r122;
                    if ((uintptr_t)t125 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t125, t116, gm_srclv3pj5es0f8o, 167, 45);
                    uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)t115) + (uintptr_t)t125 * 4));
                    uint64_t t127 = (uint64_t)t126;
                    uint64_t t128 = (uint64_t)(t114 | t127);
                    gm_l16 = t128;
                    uint64_t t129 = gm_l16;
                    uint64_t t130 = gm_l13;
                    if (t130 == 0) gm_trap("division by zero", gm_srclv3pj5es0f8o, 168, 17);
                    uint64_t t131 = (uint64_t)(t129 / t130);
                    gm_l17 = t131;
                    uint64_t t132 = gm_l16;
                    uint64_t t133 = gm_l13;
                    if (t133 == 0) gm_trap("division by zero", gm_srclv3pj5es0f8o, 169, 17);
                    uint64_t t134 = (uint64_t)(t132 % t133);
                    gm_l18 = t134;
                    {
                        for (;;) {
                            uint64_t t135 = gm_l17;
                            uint64_t t136 = gm_l12;
                            uint8_t t137 = (t135 >= t136);
                            if (t137) {
                                gm_l39 = ((uint8_t)1);
                            } else {
                                uint64_t t138 = gm_l17;
                                uint64_t t139 = gm_l14;
                                uint64_t r140; bool o141 = __builtin_mul_overflow(t138, t139, &r140);
                                if (o141) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 170, 31);
                                uint64_t t142 = r140;
                                uint64_t t143 = gm_l18;
                                unsigned __int128 n144 = (unsigned __int128)((uint64_t)32ULL);
                                if (n144 >= 64) gm_trap_shift((uint64_t)n144, "u64", gm_srclv3pj5es0f8o, 170, 48);
                                uint64_t t145 = (uint64_t)((uint64_t)t143 << (int)n144);
                                void * t146 = GM_LD(void *, ((uint8_t *)&F.l10));
                                uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                uint64_t t148 = gm_l15;
                                uint64_t t149 = gm_l6;
                                uint64_t r150; bool o151 = __builtin_add_overflow(t148, t149, &r150);
                                if (o151) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 170, 69);
                                uint64_t t152 = r150;
                                uint64_t x155 = t152;
                                uint64_t r153 = (uint64_t)(x155 - ((uint64_t)2ULL)); bool o154 = r153 > x155;
                                if (o154) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 170, 69);
                                uint64_t t156 = r153;
                                if ((uintptr_t)t156 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t156, t147, gm_srclv3pj5es0f8o, 170, 67);
                                uint32_t t157 = GM_LD(uint32_t, (((uint8_t *)t146) + (uintptr_t)t156 * 4));
                                uint64_t t158 = (uint64_t)t157;
                                uint64_t t159 = (uint64_t)(t145 | t158);
                                uint8_t t160 = (t142 > t159);
                                gm_l39 = t160;
                            }
                            uint8_t t161 = gm_l39;
                            if (!t161) {
                                goto gm_lb4;
                            }
                            {
                                uint64_t t162 = gm_l17;
                                uint64_t x165 = t162;
                                uint64_t r163 = (uint64_t)(x165 - ((uint64_t)1ULL)); bool o164 = r163 > x165;
                                if (o164) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 171, 13);
                                uint64_t t166 = r163;
                                gm_l17 = t166;
                                uint64_t t167 = gm_l18;
                                uint64_t t168 = gm_l13;
                                uint64_t r169; bool o170 = __builtin_add_overflow(t167, t168, &r169);
                                if (o170) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 172, 13);
                                uint64_t t171 = r169;
                                gm_l18 = t171;
                                uint64_t t172 = gm_l18;
                                uint64_t t173 = gm_l12;
                                uint8_t t174 = (t172 >= t173);
                                if (t174) {
                                    goto gm_lb4;
                                }
                            }
gm_lb6:;
                        }
                    }
gm_lb4:;
                    gm_l19 = ((uint64_t)0ULL);
                    gm_l20 = ((uint64_t)0ULL);
                    gm_l22 = ((uint64_t)0ULL);
                    uint64_t t175 = gm_l6;
                    gm_l21 = t175;
                    {
                        for (;;) {
                            uint64_t t176 = gm_l22;
                            uint64_t t177 = gm_l21;
                            uint8_t t178 = (t176 < t177);
                            if (!t178) {
                                goto gm_lb7;
                            }
                            {
                                {
                                    {
                                        uint64_t t179 = gm_l22;
                                        gm_l23 = t179;
                                        uint64_t t180 = gm_l17;
                                        void * t181 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        uint64_t t183 = gm_l23;
                                        if ((uintptr_t)t183 >= (uintptr_t)(t182)) gm_trap_index((uintptr_t)t183, t182, gm_srclv3pj5es0f8o, 179, 29);
                                        uint32_t t184 = GM_LD(uint32_t, (((uint8_t *)t181) + (uintptr_t)t183 * 4));
                                        uint64_t t185 = (uint64_t)t184;
                                        uint64_t r186; bool o187 = __builtin_mul_overflow(t180, t185, &r186);
                                        if (o187) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 179, 18);
                                        uint64_t t188 = r186;
                                        uint64_t t189 = gm_l19;
                                        uint64_t r190; bool o191 = __builtin_add_overflow(t188, t189, &r190);
                                        if (o191) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 179, 18);
                                        uint64_t t192 = r190;
                                        gm_l24 = t192;
                                        uint64_t t193 = gm_l24;
                                        unsigned __int128 n194 = (unsigned __int128)((uint64_t)32ULL);
                                        if (n194 >= 64) gm_trap_shift((uint64_t)n194, "u64", gm_srclv3pj5es0f8o, 180, 21);
                                        uint64_t t195 = (uint64_t)(t193 >> (int)n194);
                                        gm_l19 = t195;
                                        void * t196 = GM_LD(void *, ((uint8_t *)&F.l10));
                                        uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                        uint64_t t198 = gm_l23;
                                        uint64_t t199 = gm_l15;
                                        uint64_t r200; bool o201 = __builtin_add_overflow(t198, t199, &r200);
                                        if (o201) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 181, 24);
                                        uint64_t t202 = r200;
                                        if ((uintptr_t)t202 >= (uintptr_t)(t197)) gm_trap_index((uintptr_t)t202, t197, gm_srclv3pj5es0f8o, 181, 22);
                                        uint32_t t203 = GM_LD(uint32_t, (((uint8_t *)t196) + (uintptr_t)t202 * 4));
                                        uint64_t t204 = (uint64_t)t203;
                                        uint64_t t205 = gm_l12;
                                        uint64_t r206; bool o207 = __builtin_add_overflow(t204, t205, &r206);
                                        if (o207) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 181, 18);
                                        uint64_t t208 = r206;
                                        uint64_t t209 = gm_l24;
                                        uint64_t t210 = (uint64_t)(t209 & ((uint64_t)4294967295ULL));
                                        uint64_t x213 = t208;
                                        uint64_t r211 = (uint64_t)(x213 - t210); bool o212 = r211 > x213;
                                        if (o212) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 181, 18);
                                        uint64_t t214 = r211;
                                        uint64_t t215 = gm_l20;
                                        uint64_t x218 = t214;
                                        uint64_t r216 = (uint64_t)(x218 - t215); bool o217 = r216 > x218;
                                        if (o217) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 181, 18);
                                        uint64_t t219 = r216;
                                        gm_l25 = t219;
                                        void * t220 = GM_LD(void *, ((uint8_t *)&F.l10));
                                        uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                        uint64_t t222 = gm_l23;
                                        uint64_t t223 = gm_l15;
                                        uint64_t r224; bool o225 = __builtin_add_overflow(t222, t223, &r224);
                                        if (o225) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 182, 15);
                                        uint64_t t226 = r224;
                                        if ((uintptr_t)t226 >= (uintptr_t)(t221)) gm_trap_index((uintptr_t)t226, t221, gm_srclv3pj5es0f8o, 182, 13);
                                        uint64_t t227 = gm_l25;
                                        uint32_t t228 = (uint32_t)t227;
                                        GM_ST(uint32_t, (((uint8_t *)t220) + (uintptr_t)t226 * 4), t228);
                                        uint64_t t229 = gm_l25;
                                        unsigned __int128 n230 = (unsigned __int128)((uint64_t)32ULL);
                                        if (n230 >= 64) gm_trap_shift((uint64_t)n230, "u64", gm_srclv3pj5es0f8o, 183, 27);
                                        uint64_t t231 = (uint64_t)(t229 >> (int)n230);
                                        uint64_t x234 = ((uint64_t)1ULL);
                                        uint64_t r232 = (uint64_t)(x234 - t231); bool o233 = r232 > x234;
                                        if (o233) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 183, 22);
                                        uint64_t t235 = r232;
                                        gm_l20 = t235;
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 178, 9);
                                }
gm_lb10:;
                            }
gm_lb9:;
                            uint64_t t236 = gm_l22;
                            uint64_t t237 = (uint64_t)((uint64_t)t236 + (uint64_t)((uint64_t)1ULL));
                            gm_l22 = t237;
                        }
                    }
gm_lb7:;
                    void * t238 = GM_LD(void *, ((uint8_t *)&F.l10));
                    uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                    uint64_t t240 = gm_l15;
                    uint64_t t241 = gm_l6;
                    uint64_t r242; bool o243 = __builtin_add_overflow(t240, t241, &r242);
                    if (o243) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 185, 20);
                    uint64_t t244 = r242;
                    if ((uintptr_t)t244 >= (uintptr_t)(t239)) gm_trap_index((uintptr_t)t244, t239, gm_srclv3pj5es0f8o, 185, 18);
                    uint32_t t245 = GM_LD(uint32_t, (((uint8_t *)t238) + (uintptr_t)t244 * 4));
                    uint64_t t246 = (uint64_t)t245;
                    uint64_t t247 = gm_l12;
                    uint64_t r248; bool o249 = __builtin_add_overflow(t246, t247, &r248);
                    if (o249) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 185, 14);
                    uint64_t t250 = r248;
                    uint64_t t251 = gm_l19;
                    uint64_t x254 = t250;
                    uint64_t r252 = (uint64_t)(x254 - t251); bool o253 = r252 > x254;
                    if (o253) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 185, 14);
                    uint64_t t255 = r252;
                    uint64_t t256 = gm_l20;
                    uint64_t x259 = t255;
                    uint64_t r257 = (uint64_t)(x259 - t256); bool o258 = r257 > x259;
                    if (o258) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 185, 14);
                    uint64_t t260 = r257;
                    gm_l26 = t260;
                    void * t261 = GM_LD(void *, ((uint8_t *)&F.l10));
                    uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                    uint64_t t263 = gm_l15;
                    uint64_t t264 = gm_l6;
                    uint64_t r265; bool o266 = __builtin_add_overflow(t263, t264, &r265);
                    if (o266) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 186, 11);
                    uint64_t t267 = r265;
                    if ((uintptr_t)t267 >= (uintptr_t)(t262)) gm_trap_index((uintptr_t)t267, t262, gm_srclv3pj5es0f8o, 186, 9);
                    uint64_t t268 = gm_l26;
                    uint32_t t269 = (uint32_t)t268;
                    GM_ST(uint32_t, (((uint8_t *)t261) + (uintptr_t)t267 * 4), t269);
                    uint64_t t270 = gm_l26;
                    unsigned __int128 n271 = (unsigned __int128)((uint64_t)32ULL);
                    if (n271 >= 64) gm_trap_shift((uint64_t)n271, "u64", gm_srclv3pj5es0f8o, 187, 23);
                    uint64_t t272 = (uint64_t)(t270 >> (int)n271);
                    uint64_t x275 = ((uint64_t)1ULL);
                    uint64_t r273 = (uint64_t)(x275 - t272); bool o274 = r273 > x275;
                    if (o274) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 187, 18);
                    uint64_t t276 = r273;
                    gm_l20 = t276;
                    uint64_t t277 = gm_l20;
                    uint8_t t278 = (t277 > ((uint64_t)0ULL));
                    if (t278) {
                        uint64_t t279 = gm_l17;
                        uint64_t x282 = t279;
                        uint64_t r280 = (uint64_t)(x282 - ((uint64_t)1ULL)); bool o281 = r280 > x282;
                        if (o281) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 190, 13);
                        uint64_t t283 = r280;
                        gm_l17 = t283;
                        gm_l27 = ((uint64_t)0ULL);
                        gm_l29 = ((uint64_t)0ULL);
                        uint64_t t284 = gm_l6;
                        gm_l28 = t284;
                        {
                            for (;;) {
                                uint64_t t285 = gm_l29;
                                uint64_t t286 = gm_l28;
                                uint8_t t287 = (t285 < t286);
                                if (!t287) {
                                    goto gm_lb12;
                                }
                                {
                                    {
                                        {
                                            uint64_t t288 = gm_l29;
                                            gm_l30 = t288;
                                            void * t289 = GM_LD(void *, ((uint8_t *)&F.l10));
                                            uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                            uint64_t t291 = gm_l30;
                                            uint64_t t292 = gm_l15;
                                            uint64_t r293; bool o294 = __builtin_add_overflow(t291, t292, &r293);
                                            if (o294) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 193, 30);
                                            uint64_t t295 = r293;
                                            if ((uintptr_t)t295 >= (uintptr_t)(t290)) gm_trap_index((uintptr_t)t295, t290, gm_srclv3pj5es0f8o, 193, 28);
                                            uint32_t t296 = GM_LD(uint32_t, (((uint8_t *)t289) + (uintptr_t)t295 * 4));
                                            uint64_t t297 = (uint64_t)t296;
                                            void * t298 = GM_LD(void *, ((uint8_t *)&F.l9));
                                            uint64_t t299 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                            uint64_t t300 = gm_l30;
                                            if ((uintptr_t)t300 >= (uintptr_t)(t299)) gm_trap_index((uintptr_t)t300, t299, gm_srclv3pj5es0f8o, 193, 44);
                                            uint32_t t301 = GM_LD(uint32_t, (((uint8_t *)t298) + (uintptr_t)t300 * 4));
                                            uint64_t t302 = (uint64_t)t301;
                                            uint64_t r303; bool o304 = __builtin_add_overflow(t297, t302, &r303);
                                            if (o304) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 193, 24);
                                            uint64_t t305 = r303;
                                            uint64_t t306 = gm_l27;
                                            uint64_t r307; bool o308 = __builtin_add_overflow(t305, t306, &r307);
                                            if (o308) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 193, 24);
                                            uint64_t t309 = r307;
                                            gm_l31 = t309;
                                            void * t310 = GM_LD(void *, ((uint8_t *)&F.l10));
                                            uint64_t t311 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                            uint64_t t312 = gm_l30;
                                            uint64_t t313 = gm_l15;
                                            uint64_t r314; bool o315 = __builtin_add_overflow(t312, t313, &r314);
                                            if (o315) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 194, 19);
                                            uint64_t t316 = r314;
                                            if ((uintptr_t)t316 >= (uintptr_t)(t311)) gm_trap_index((uintptr_t)t316, t311, gm_srclv3pj5es0f8o, 194, 17);
                                            uint64_t t317 = gm_l31;
                                            uint32_t t318 = (uint32_t)t317;
                                            GM_ST(uint32_t, (((uint8_t *)t310) + (uintptr_t)t316 * 4), t318);
                                            uint64_t t319 = gm_l31;
                                            unsigned __int128 n320 = (unsigned __int128)((uint64_t)32ULL);
                                            if (n320 >= 64) gm_trap_shift((uint64_t)n320, "u64", gm_srclv3pj5es0f8o, 195, 21);
                                            uint64_t t321 = (uint64_t)(t319 >> (int)n320);
                                            gm_l27 = t321;
                                            goto gm_lb15;
                                        }
gm_lb16:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 192, 13);
                                    }
gm_lb15:;
                                }
gm_lb14:;
                                uint64_t t322 = gm_l29;
                                uint64_t t323 = (uint64_t)((uint64_t)t322 + (uint64_t)((uint64_t)1ULL));
                                gm_l29 = t323;
                            }
                        }
gm_lb12:;
                        void * t324 = GM_LD(void *, ((uint8_t *)&F.l10));
                        uint64_t t325 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                        uint64_t t326 = gm_l15;
                        uint64_t t327 = gm_l6;
                        uint64_t r328; bool o329 = __builtin_add_overflow(t326, t327, &r328);
                        if (o329) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 197, 15);
                        uint64_t t330 = r328;
                        if ((uintptr_t)t330 >= (uintptr_t)(t325)) gm_trap_index((uintptr_t)t330, t325, gm_srclv3pj5es0f8o, 197, 13);
                        void * t331 = GM_LD(void *, ((uint8_t *)&F.l10));
                        uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                        uint64_t t333 = gm_l15;
                        uint64_t t334 = gm_l6;
                        uint64_t r335; bool o336 = __builtin_add_overflow(t333, t334, &r335);
                        if (o336) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 197, 26);
                        uint64_t t337 = r335;
                        if ((uintptr_t)t337 >= (uintptr_t)(t332)) gm_trap_index((uintptr_t)t337, t332, gm_srclv3pj5es0f8o, 197, 24);
                        uint32_t t338 = GM_LD(uint32_t, (((uint8_t *)t331) + (uintptr_t)t337 * 4));
                        uint64_t t339 = gm_l27;
                        uint32_t t340 = (uint32_t)t339;
                        uint32_t t341 = (uint32_t)((uint32_t)t338 + (uint32_t)t340);
                        GM_ST(uint32_t, (((uint8_t *)t324) + (uintptr_t)t330 * 4), t341);
                    }
                    void * t342 = GM_LD(void *, ((uint8_t *)&F.l11));
                    uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                    uint64_t t344 = gm_l15;
                    if ((uintptr_t)t344 >= (uintptr_t)(t343)) gm_trap_index((uintptr_t)t344, t343, gm_srclv3pj5es0f8o, 199, 9);
                    uint64_t t345 = gm_l17;
                    uint32_t t346 = (uint32_t)t345;
                    GM_ST(uint32_t, (((uint8_t *)t342) + (uintptr_t)t344 * 4), t346);
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    {
        void * t347 = (void *)((uint8_t *)&F.l11);
        gm_f_trim_8rdppmk(t347);
        gm_trqfvmjtt4sij t348;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t348, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l32 = t348;
        void * t349 = (void *)((uint8_t *)&F.l32);
        uint64_t t350 = gm_l6;
        gm_b0_1 t351 = gm_f_reserve_8hbo1q9_s8bq5vr((void *)NULL, cx, NULL, t349, t350);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l34 = ((uint64_t)0ULL);
        uint64_t t352 = gm_l6;
        gm_l33 = t352;
        {
            for (;;) {
                uint64_t t353 = gm_l34;
                uint64_t t354 = gm_l33;
                uint8_t t355 = (t353 < t354);
                if (!t355) {
                    goto gm_lb17;
                }
                {
                    {
                        {
                            uint64_t t356 = gm_l34;
                            gm_l35 = t356;
                            void * t357 = GM_LD(void *, ((uint8_t *)&F.l10));
                            uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                            uint64_t t359 = gm_l35;
                            if ((uintptr_t)t359 >= (uintptr_t)(t358)) gm_trap_index((uintptr_t)t359, t358, gm_srclv3pj5es0f8o, 206, 14);
                            uint32_t t360 = GM_LD(uint32_t, (((uint8_t *)t357) + (uintptr_t)t359 * 4));
                            gm_l36 = t360;
                            uint32_t t361 = gm_l8;
                            uint8_t t362 = (t361 > ((uint32_t)0ULL));
                            if (t362) {
                                void * t363 = GM_LD(void *, ((uint8_t *)&F.l10));
                                uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                uint64_t t365 = gm_l35;
                                uint64_t r366; bool o367 = __builtin_add_overflow(t365, ((uint64_t)1ULL), &r366);
                                if (o367) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 208, 21);
                                uint64_t t368 = r366;
                                if ((uintptr_t)t368 >= (uintptr_t)(t364)) gm_trap_index((uintptr_t)t368, t364, gm_srclv3pj5es0f8o, 208, 19);
                                uint32_t t369 = GM_LD(uint32_t, (((uint8_t *)t363) + (uintptr_t)t368 * 4));
                                gm_l37 = t369;
                                uint64_t t370 = gm_l35;
                                uint64_t r371; bool o372 = __builtin_add_overflow(t370, ((uint64_t)1ULL), &r371);
                                if (o372) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 209, 16);
                                uint64_t t373 = r371;
                                uint64_t t374 = gm_l6;
                                uint8_t t375 = ((t373 == t374));
                                if (t375) {
                                    gm_l37 = ((uint32_t)0ULL);
                                }
                                uint32_t t376 = gm_l36;
                                uint32_t t377 = gm_l8;
                                unsigned __int128 n378 = (unsigned __int128)t377;
                                if (n378 >= 32) gm_trap_shift((uint64_t)n378, "u32", gm_srclv3pj5es0f8o, 210, 18);
                                uint32_t t379 = (uint32_t)(t376 >> (int)n378);
                                uint32_t t380 = gm_l37;
                                uint32_t t381 = gm_l8;
                                uint32_t x384 = ((uint32_t)32ULL);
                                uint32_t r382 = (uint32_t)(x384 - t381); bool o383 = r382 > x384;
                                if (o383) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 210, 37);
                                uint32_t t385 = r382;
                                unsigned __int128 n386 = (unsigned __int128)t385;
                                if (n386 >= 32) gm_trap_shift((uint64_t)n386, "u32", gm_srclv3pj5es0f8o, 210, 29);
                                uint32_t t387 = (uint32_t)((uint32_t)t380 << (int)n386);
                                uint32_t t388 = (uint32_t)(t379 | t387);
                                gm_l36 = t388;
                            }
                            void * t389 = (void *)((uint8_t *)&F.l32);
                            uint32_t t390 = gm_l36;
                            gm_b0_1 t391 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t389, t390);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb20;
                        }
gm_lb21:;
                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 205, 5);
                    }
gm_lb20:;
                }
gm_lb19:;
                uint64_t t392 = gm_l34;
                uint64_t t393 = (uint64_t)((uint64_t)t392 + (uint64_t)((uint64_t)1ULL));
                gm_l34 = t393;
            }
        }
gm_lb17:;
        void * t394 = (void *)((uint8_t *)&F.l32);
        gm_f_trim_8rdppmk(t394);
        gm_trqfvmjtt4sij t395 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l11));
        gm_trqfvmjtt4sij t396 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l32));
        gm_td7pkamr64l0c t397;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t397 + 0), t395);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t397 + 40), t396);
        memmove(gm_out, (((uint8_t *)&t397) + 0), 80);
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
__attribute__((aligned(4))) void gm_f_mag_divrem_09qfqaq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_mag_divrem_09qfqaq F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    uint32_t gm_l4; /* r */
    uint64_t gm_l6; /* n */
    uint64_t gm_l7; /* m */
    uint32_t gm_l8; /* s */
    uint64_t gm_l12; /* base */
    uint64_t gm_l13; /* vtop */
    uint64_t gm_l14; /* vnext */
    uint64_t gm_l15; /* j */
    uint64_t gm_l16; /* num */
    uint64_t gm_l17; /* qhat */
    uint64_t gm_l18; /* rhat */
    uint64_t gm_l19; /* carry */
    uint64_t gm_l20; /* borrow */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* i */
    uint64_t gm_l24; /* p */
    uint64_t gm_l25; /* t */
    uint64_t gm_l26; /* t */
    uint64_t gm_l27; /* c */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* i */
    uint64_t gm_l31; /* sum */
    uint64_t gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* i */
    uint32_t gm_l36; /* x */
    uint32_t gm_l37; /* hi */
    GM_STACK_CHECK(&F, 2783u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tfqiukge1b9q0 gm_l38;
    uint8_t gm_l39;
    {
        gm_b16_8 t23 = gm_l0;
        gm_b16_8 t24 = gm_l1;
        int32_t t25 = gm_f_mag_cmp_s39veq6(t23, t24);
        uint8_t t26 = (t25 < ((int32_t)0LL));
        if (t26) {
            {
                gm_trqfvmjtt4sij t27;
                gm_f_list_go2qg0b_sso7d0d((void *)&t27, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t27;
            }
            void * t28 = (void *)((uint8_t *)&F.l2);
            gm_b16_8 t29 = gm_l0;
            gm_b0_1 t30 = gm_f_extend_7hs67uj_sso7d0d((void *)NULL, cx, NULL, t28, t29);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                gm_trqfvmjtt4sij t31;
                gm_f_list_go2qg0b_sso7d0d((void *)&t31, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_trqfvmjtt4sij t32 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
                gm_td7pkamr64l0c t33;
                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 0), t31);
                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 40), t32);
                memmove(gm_out, (((uint8_t *)&t33) + 0), 80);
                goto gm_fdone;
            }
        }
        uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t35 = ((t34 == ((uint64_t)1ULL)));
        if (t35) {
            {
                gm_b16_8 t36 = gm_l0;
                void * t37 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t38, gm_srclv3pj5es0f8o, 150, 39);
                uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)t37) + (uintptr_t)((uint64_t)0ULL) * 4));
                gm_f_mag_divrem_small_1qs5pmr_sso7d0d((void *)&gm_l38, (void *)NULL, cx, NULL, t36, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l38), 40);
            }
            uint32_t t40 = GM_LD(uint32_t, (((uint8_t *)&gm_l38) + 40));
            gm_l4 = t40;
            {
                gm_trqfvmjtt4sij t41;
                gm_f_list_go2qg0b_sso7d0d((void *)&t41, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t41;
            }
            uint32_t t42 = gm_l4;
            uint8_t t43 = (t42 > ((uint32_t)0ULL));
            if (t43) {
                void * t44 = (void *)((uint8_t *)&F.l5);
                uint32_t t45 = gm_l4;
                gm_b0_1 t46 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t44, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_trqfvmjtt4sij t47 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l3));
                gm_trqfvmjtt4sij t48 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l5));
                gm_td7pkamr64l0c t49;
                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t49 + 0), t47);
                GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t49 + 40), t48);
                memmove(gm_out, (((uint8_t *)&t49) + 0), 80);
                goto gm_fdone;
            }
        }
        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_l6 = t50;
        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t52 = gm_l6;
        uint64_t x55 = t51;
        uint64_t r53 = (uint64_t)(x55 - t52); bool o54 = r53 > x55;
        if (o54) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 156, 10);
        uint64_t t56 = r53;
        gm_l7 = t56;
        void * t57 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t59 = gm_l6;
        uint64_t x62 = t59;
        uint64_t r60 = (uint64_t)(x62 - ((uint64_t)1ULL)); bool o61 = r60 > x62;
        if (o61) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 157, 17);
        uint64_t t63 = r60;
        if ((uintptr_t)t63 >= (uintptr_t)(t58)) gm_trap_index((uintptr_t)t63, t58, gm_srclv3pj5es0f8o, 157, 15);
        uint32_t t64 = GM_LD(uint32_t, (((uint8_t *)t57) + (uintptr_t)t63 * 4));
        uint32_t t65 = (uint32_t)gm_clz(((unsigned __int128)(uint32_t)(t64) & (((unsigned __int128)1 << 32) - 1)), 32);
        gm_l8 = t65;
        gm_b16_8 t66 = gm_l1;
        uint32_t t67 = gm_l8;
        gm_f_shl_small_pijgvpq_sso7d0d((void *)&F.l9, (void *)NULL, cx, NULL, t66, t67, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t68 = gm_l0;
        uint32_t t69 = gm_l8;
        gm_f_shl_small_pijgvpq_sso7d0d((void *)&F.l10, (void *)NULL, cx, NULL, t68, t69, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint64_t t70 = gm_l7;
        uint64_t r71; bool o72 = __builtin_add_overflow(t70, ((uint64_t)1ULL), &r71);
        if (o72) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 160, 16);
        uint64_t t73 = r71;
        gm_trqfvmjtt4sij t74;
        gm_f_zeros_h0vjgnm_sso7d0d((void *)&t74, (void *)NULL, cx, NULL, t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t74;
        gm_l12 = ((uint64_t)4294967296ULL);
        void * t75 = GM_LD(void *, ((uint8_t *)&F.l9));
        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        uint64_t t77 = gm_l6;
        uint64_t x80 = t77;
        uint64_t r78 = (uint64_t)(x80 - ((uint64_t)1ULL)); bool o79 = r78 > x80;
        if (o79) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 162, 19);
        uint64_t t81 = r78;
        if ((uintptr_t)t81 >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)t81, t76, gm_srclv3pj5es0f8o, 162, 17);
        uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)t75) + (uintptr_t)t81 * 4));
        uint64_t t83 = (uint64_t)t82;
        gm_l13 = t83;
        void * t84 = GM_LD(void *, ((uint8_t *)&F.l9));
        uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        uint64_t t86 = gm_l6;
        uint64_t x89 = t86;
        uint64_t r87 = (uint64_t)(x89 - ((uint64_t)2ULL)); bool o88 = r87 > x89;
        if (o88) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 163, 20);
        uint64_t t90 = r87;
        if ((uintptr_t)t90 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t90, t85, gm_srclv3pj5es0f8o, 163, 18);
        uint32_t t91 = GM_LD(uint32_t, (((uint8_t *)t84) + (uintptr_t)t90 * 4));
        uint64_t t92 = (uint64_t)t91;
        gm_l14 = t92;
        uint64_t t93 = gm_l7;
        uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
        if (o95) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 164, 10);
        uint64_t t96 = r94;
        gm_l15 = t96;
        {
            for (;;) {
                uint64_t t97 = gm_l15;
                uint8_t t98 = (t97 > ((uint64_t)0ULL));
                if (!t98) {
                    goto gm_lb1;
                }
                {
                    uint64_t t99 = gm_l15;
                    uint64_t x102 = t99;
                    uint64_t r100 = (uint64_t)(x102 - ((uint64_t)1ULL)); bool o101 = r100 > x102;
                    if (o101) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 166, 9);
                    uint64_t t103 = r100;
                    gm_l15 = t103;
                    void * t104 = GM_LD(void *, ((uint8_t *)&F.l10));
                    uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                    uint64_t t106 = gm_l15;
                    uint64_t t107 = gm_l6;
                    uint64_t r108; bool o109 = __builtin_add_overflow(t106, t107, &r108);
                    if (o109) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 167, 23);
                    uint64_t t110 = r108;
                    if ((uintptr_t)t110 >= (uintptr_t)(t105)) gm_trap_index((uintptr_t)t110, t105, gm_srclv3pj5es0f8o, 167, 21);
                    uint32_t t111 = GM_LD(uint32_t, (((uint8_t *)t104) + (uintptr_t)t110 * 4));
                    uint64_t t112 = (uint64_t)t111;
                    unsigned __int128 n113 = (unsigned __int128)((uint64_t)32ULL);
                    if (n113 >= 64) gm_trap_shift((uint64_t)n113, "u64", gm_srclv3pj5es0f8o, 167, 17);
                    uint64_t t114 = (uint64_t)((uint64_t)t112 << (int)n113);
                    void * t115 = GM_LD(void *, ((uint8_t *)&F.l10));
                    uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                    uint64_t t117 = gm_l15;
                    uint64_t t118 = gm_l6;
                    uint64_t r119; bool o120 = __builtin_add_overflow(t117, t118, &r119);
                    if (o120) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 167, 47);
                    uint64_t t121 = r119;
                    uint64_t x124 = t121;
                    uint64_t r122 = (uint64_t)(x124 - ((uint64_t)1ULL)); bool o123 = r122 > x124;
                    if (o123) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 167, 47);
                    uint64_t t125 = r122;
                    if ((uintptr_t)t125 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t125, t116, gm_srclv3pj5es0f8o, 167, 45);
                    uint32_t t126 = GM_LD(uint32_t, (((uint8_t *)t115) + (uintptr_t)t125 * 4));
                    uint64_t t127 = (uint64_t)t126;
                    uint64_t t128 = (uint64_t)(t114 | t127);
                    gm_l16 = t128;
                    uint64_t t129 = gm_l16;
                    uint64_t t130 = gm_l13;
                    if (t130 == 0) gm_trap("division by zero", gm_srclv3pj5es0f8o, 168, 17);
                    uint64_t t131 = (uint64_t)(t129 / t130);
                    gm_l17 = t131;
                    uint64_t t132 = gm_l16;
                    uint64_t t133 = gm_l13;
                    if (t133 == 0) gm_trap("division by zero", gm_srclv3pj5es0f8o, 169, 17);
                    uint64_t t134 = (uint64_t)(t132 % t133);
                    gm_l18 = t134;
                    {
                        for (;;) {
                            uint64_t t135 = gm_l17;
                            uint64_t t136 = gm_l12;
                            uint8_t t137 = (t135 >= t136);
                            if (t137) {
                                gm_l39 = ((uint8_t)1);
                            } else {
                                uint64_t t138 = gm_l17;
                                uint64_t t139 = gm_l14;
                                uint64_t r140; bool o141 = __builtin_mul_overflow(t138, t139, &r140);
                                if (o141) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 170, 31);
                                uint64_t t142 = r140;
                                uint64_t t143 = gm_l18;
                                unsigned __int128 n144 = (unsigned __int128)((uint64_t)32ULL);
                                if (n144 >= 64) gm_trap_shift((uint64_t)n144, "u64", gm_srclv3pj5es0f8o, 170, 48);
                                uint64_t t145 = (uint64_t)((uint64_t)t143 << (int)n144);
                                void * t146 = GM_LD(void *, ((uint8_t *)&F.l10));
                                uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                uint64_t t148 = gm_l15;
                                uint64_t t149 = gm_l6;
                                uint64_t r150; bool o151 = __builtin_add_overflow(t148, t149, &r150);
                                if (o151) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 170, 69);
                                uint64_t t152 = r150;
                                uint64_t x155 = t152;
                                uint64_t r153 = (uint64_t)(x155 - ((uint64_t)2ULL)); bool o154 = r153 > x155;
                                if (o154) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 170, 69);
                                uint64_t t156 = r153;
                                if ((uintptr_t)t156 >= (uintptr_t)(t147)) gm_trap_index((uintptr_t)t156, t147, gm_srclv3pj5es0f8o, 170, 67);
                                uint32_t t157 = GM_LD(uint32_t, (((uint8_t *)t146) + (uintptr_t)t156 * 4));
                                uint64_t t158 = (uint64_t)t157;
                                uint64_t t159 = (uint64_t)(t145 | t158);
                                uint8_t t160 = (t142 > t159);
                                gm_l39 = t160;
                            }
                            uint8_t t161 = gm_l39;
                            if (!t161) {
                                goto gm_lb4;
                            }
                            {
                                uint64_t t162 = gm_l17;
                                uint64_t x165 = t162;
                                uint64_t r163 = (uint64_t)(x165 - ((uint64_t)1ULL)); bool o164 = r163 > x165;
                                if (o164) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 171, 13);
                                uint64_t t166 = r163;
                                gm_l17 = t166;
                                uint64_t t167 = gm_l18;
                                uint64_t t168 = gm_l13;
                                uint64_t r169; bool o170 = __builtin_add_overflow(t167, t168, &r169);
                                if (o170) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 172, 13);
                                uint64_t t171 = r169;
                                gm_l18 = t171;
                                uint64_t t172 = gm_l18;
                                uint64_t t173 = gm_l12;
                                uint8_t t174 = (t172 >= t173);
                                if (t174) {
                                    goto gm_lb4;
                                }
                            }
gm_lb6:;
                        }
                    }
gm_lb4:;
                    gm_l19 = ((uint64_t)0ULL);
                    gm_l20 = ((uint64_t)0ULL);
                    gm_l22 = ((uint64_t)0ULL);
                    uint64_t t175 = gm_l6;
                    gm_l21 = t175;
                    {
                        for (;;) {
                            uint64_t t176 = gm_l22;
                            uint64_t t177 = gm_l21;
                            uint8_t t178 = (t176 < t177);
                            if (!t178) {
                                goto gm_lb7;
                            }
                            {
                                {
                                    {
                                        uint64_t t179 = gm_l22;
                                        gm_l23 = t179;
                                        uint64_t t180 = gm_l17;
                                        void * t181 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        uint64_t t183 = gm_l23;
                                        if ((uintptr_t)t183 >= (uintptr_t)(t182)) gm_trap_index((uintptr_t)t183, t182, gm_srclv3pj5es0f8o, 179, 29);
                                        uint32_t t184 = GM_LD(uint32_t, (((uint8_t *)t181) + (uintptr_t)t183 * 4));
                                        uint64_t t185 = (uint64_t)t184;
                                        uint64_t r186; bool o187 = __builtin_mul_overflow(t180, t185, &r186);
                                        if (o187) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 179, 18);
                                        uint64_t t188 = r186;
                                        uint64_t t189 = gm_l19;
                                        uint64_t r190; bool o191 = __builtin_add_overflow(t188, t189, &r190);
                                        if (o191) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 179, 18);
                                        uint64_t t192 = r190;
                                        gm_l24 = t192;
                                        uint64_t t193 = gm_l24;
                                        unsigned __int128 n194 = (unsigned __int128)((uint64_t)32ULL);
                                        if (n194 >= 64) gm_trap_shift((uint64_t)n194, "u64", gm_srclv3pj5es0f8o, 180, 21);
                                        uint64_t t195 = (uint64_t)(t193 >> (int)n194);
                                        gm_l19 = t195;
                                        void * t196 = GM_LD(void *, ((uint8_t *)&F.l10));
                                        uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                        uint64_t t198 = gm_l23;
                                        uint64_t t199 = gm_l15;
                                        uint64_t r200; bool o201 = __builtin_add_overflow(t198, t199, &r200);
                                        if (o201) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 181, 24);
                                        uint64_t t202 = r200;
                                        if ((uintptr_t)t202 >= (uintptr_t)(t197)) gm_trap_index((uintptr_t)t202, t197, gm_srclv3pj5es0f8o, 181, 22);
                                        uint32_t t203 = GM_LD(uint32_t, (((uint8_t *)t196) + (uintptr_t)t202 * 4));
                                        uint64_t t204 = (uint64_t)t203;
                                        uint64_t t205 = gm_l12;
                                        uint64_t r206; bool o207 = __builtin_add_overflow(t204, t205, &r206);
                                        if (o207) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 181, 18);
                                        uint64_t t208 = r206;
                                        uint64_t t209 = gm_l24;
                                        uint64_t t210 = (uint64_t)(t209 & ((uint64_t)4294967295ULL));
                                        uint64_t x213 = t208;
                                        uint64_t r211 = (uint64_t)(x213 - t210); bool o212 = r211 > x213;
                                        if (o212) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 181, 18);
                                        uint64_t t214 = r211;
                                        uint64_t t215 = gm_l20;
                                        uint64_t x218 = t214;
                                        uint64_t r216 = (uint64_t)(x218 - t215); bool o217 = r216 > x218;
                                        if (o217) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 181, 18);
                                        uint64_t t219 = r216;
                                        gm_l25 = t219;
                                        void * t220 = GM_LD(void *, ((uint8_t *)&F.l10));
                                        uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                        uint64_t t222 = gm_l23;
                                        uint64_t t223 = gm_l15;
                                        uint64_t r224; bool o225 = __builtin_add_overflow(t222, t223, &r224);
                                        if (o225) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 182, 15);
                                        uint64_t t226 = r224;
                                        if ((uintptr_t)t226 >= (uintptr_t)(t221)) gm_trap_index((uintptr_t)t226, t221, gm_srclv3pj5es0f8o, 182, 13);
                                        uint64_t t227 = gm_l25;
                                        uint32_t t228 = (uint32_t)t227;
                                        GM_ST(uint32_t, (((uint8_t *)t220) + (uintptr_t)t226 * 4), t228);
                                        uint64_t t229 = gm_l25;
                                        unsigned __int128 n230 = (unsigned __int128)((uint64_t)32ULL);
                                        if (n230 >= 64) gm_trap_shift((uint64_t)n230, "u64", gm_srclv3pj5es0f8o, 183, 27);
                                        uint64_t t231 = (uint64_t)(t229 >> (int)n230);
                                        uint64_t x234 = ((uint64_t)1ULL);
                                        uint64_t r232 = (uint64_t)(x234 - t231); bool o233 = r232 > x234;
                                        if (o233) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 183, 22);
                                        uint64_t t235 = r232;
                                        gm_l20 = t235;
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 178, 9);
                                }
gm_lb10:;
                            }
gm_lb9:;
                            uint64_t t236 = gm_l22;
                            uint64_t t237 = (uint64_t)((uint64_t)t236 + (uint64_t)((uint64_t)1ULL));
                            gm_l22 = t237;
                        }
                    }
gm_lb7:;
                    void * t238 = GM_LD(void *, ((uint8_t *)&F.l10));
                    uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                    uint64_t t240 = gm_l15;
                    uint64_t t241 = gm_l6;
                    uint64_t r242; bool o243 = __builtin_add_overflow(t240, t241, &r242);
                    if (o243) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 185, 20);
                    uint64_t t244 = r242;
                    if ((uintptr_t)t244 >= (uintptr_t)(t239)) gm_trap_index((uintptr_t)t244, t239, gm_srclv3pj5es0f8o, 185, 18);
                    uint32_t t245 = GM_LD(uint32_t, (((uint8_t *)t238) + (uintptr_t)t244 * 4));
                    uint64_t t246 = (uint64_t)t245;
                    uint64_t t247 = gm_l12;
                    uint64_t r248; bool o249 = __builtin_add_overflow(t246, t247, &r248);
                    if (o249) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 185, 14);
                    uint64_t t250 = r248;
                    uint64_t t251 = gm_l19;
                    uint64_t x254 = t250;
                    uint64_t r252 = (uint64_t)(x254 - t251); bool o253 = r252 > x254;
                    if (o253) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 185, 14);
                    uint64_t t255 = r252;
                    uint64_t t256 = gm_l20;
                    uint64_t x259 = t255;
                    uint64_t r257 = (uint64_t)(x259 - t256); bool o258 = r257 > x259;
                    if (o258) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 185, 14);
                    uint64_t t260 = r257;
                    gm_l26 = t260;
                    void * t261 = GM_LD(void *, ((uint8_t *)&F.l10));
                    uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                    uint64_t t263 = gm_l15;
                    uint64_t t264 = gm_l6;
                    uint64_t r265; bool o266 = __builtin_add_overflow(t263, t264, &r265);
                    if (o266) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 186, 11);
                    uint64_t t267 = r265;
                    if ((uintptr_t)t267 >= (uintptr_t)(t262)) gm_trap_index((uintptr_t)t267, t262, gm_srclv3pj5es0f8o, 186, 9);
                    uint64_t t268 = gm_l26;
                    uint32_t t269 = (uint32_t)t268;
                    GM_ST(uint32_t, (((uint8_t *)t261) + (uintptr_t)t267 * 4), t269);
                    uint64_t t270 = gm_l26;
                    unsigned __int128 n271 = (unsigned __int128)((uint64_t)32ULL);
                    if (n271 >= 64) gm_trap_shift((uint64_t)n271, "u64", gm_srclv3pj5es0f8o, 187, 23);
                    uint64_t t272 = (uint64_t)(t270 >> (int)n271);
                    uint64_t x275 = ((uint64_t)1ULL);
                    uint64_t r273 = (uint64_t)(x275 - t272); bool o274 = r273 > x275;
                    if (o274) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 187, 18);
                    uint64_t t276 = r273;
                    gm_l20 = t276;
                    uint64_t t277 = gm_l20;
                    uint8_t t278 = (t277 > ((uint64_t)0ULL));
                    if (t278) {
                        uint64_t t279 = gm_l17;
                        uint64_t x282 = t279;
                        uint64_t r280 = (uint64_t)(x282 - ((uint64_t)1ULL)); bool o281 = r280 > x282;
                        if (o281) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 190, 13);
                        uint64_t t283 = r280;
                        gm_l17 = t283;
                        gm_l27 = ((uint64_t)0ULL);
                        gm_l29 = ((uint64_t)0ULL);
                        uint64_t t284 = gm_l6;
                        gm_l28 = t284;
                        {
                            for (;;) {
                                uint64_t t285 = gm_l29;
                                uint64_t t286 = gm_l28;
                                uint8_t t287 = (t285 < t286);
                                if (!t287) {
                                    goto gm_lb12;
                                }
                                {
                                    {
                                        {
                                            uint64_t t288 = gm_l29;
                                            gm_l30 = t288;
                                            void * t289 = GM_LD(void *, ((uint8_t *)&F.l10));
                                            uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                            uint64_t t291 = gm_l30;
                                            uint64_t t292 = gm_l15;
                                            uint64_t r293; bool o294 = __builtin_add_overflow(t291, t292, &r293);
                                            if (o294) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 193, 30);
                                            uint64_t t295 = r293;
                                            if ((uintptr_t)t295 >= (uintptr_t)(t290)) gm_trap_index((uintptr_t)t295, t290, gm_srclv3pj5es0f8o, 193, 28);
                                            uint32_t t296 = GM_LD(uint32_t, (((uint8_t *)t289) + (uintptr_t)t295 * 4));
                                            uint64_t t297 = (uint64_t)t296;
                                            void * t298 = GM_LD(void *, ((uint8_t *)&F.l9));
                                            uint64_t t299 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                            uint64_t t300 = gm_l30;
                                            if ((uintptr_t)t300 >= (uintptr_t)(t299)) gm_trap_index((uintptr_t)t300, t299, gm_srclv3pj5es0f8o, 193, 44);
                                            uint32_t t301 = GM_LD(uint32_t, (((uint8_t *)t298) + (uintptr_t)t300 * 4));
                                            uint64_t t302 = (uint64_t)t301;
                                            uint64_t r303; bool o304 = __builtin_add_overflow(t297, t302, &r303);
                                            if (o304) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 193, 24);
                                            uint64_t t305 = r303;
                                            uint64_t t306 = gm_l27;
                                            uint64_t r307; bool o308 = __builtin_add_overflow(t305, t306, &r307);
                                            if (o308) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 193, 24);
                                            uint64_t t309 = r307;
                                            gm_l31 = t309;
                                            void * t310 = GM_LD(void *, ((uint8_t *)&F.l10));
                                            uint64_t t311 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                            uint64_t t312 = gm_l30;
                                            uint64_t t313 = gm_l15;
                                            uint64_t r314; bool o315 = __builtin_add_overflow(t312, t313, &r314);
                                            if (o315) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 194, 19);
                                            uint64_t t316 = r314;
                                            if ((uintptr_t)t316 >= (uintptr_t)(t311)) gm_trap_index((uintptr_t)t316, t311, gm_srclv3pj5es0f8o, 194, 17);
                                            uint64_t t317 = gm_l31;
                                            uint32_t t318 = (uint32_t)t317;
                                            GM_ST(uint32_t, (((uint8_t *)t310) + (uintptr_t)t316 * 4), t318);
                                            uint64_t t319 = gm_l31;
                                            unsigned __int128 n320 = (unsigned __int128)((uint64_t)32ULL);
                                            if (n320 >= 64) gm_trap_shift((uint64_t)n320, "u64", gm_srclv3pj5es0f8o, 195, 21);
                                            uint64_t t321 = (uint64_t)(t319 >> (int)n320);
                                            gm_l27 = t321;
                                            goto gm_lb15;
                                        }
gm_lb16:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 192, 13);
                                    }
gm_lb15:;
                                }
gm_lb14:;
                                uint64_t t322 = gm_l29;
                                uint64_t t323 = (uint64_t)((uint64_t)t322 + (uint64_t)((uint64_t)1ULL));
                                gm_l29 = t323;
                            }
                        }
gm_lb12:;
                        void * t324 = GM_LD(void *, ((uint8_t *)&F.l10));
                        uint64_t t325 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                        uint64_t t326 = gm_l15;
                        uint64_t t327 = gm_l6;
                        uint64_t r328; bool o329 = __builtin_add_overflow(t326, t327, &r328);
                        if (o329) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 197, 15);
                        uint64_t t330 = r328;
                        if ((uintptr_t)t330 >= (uintptr_t)(t325)) gm_trap_index((uintptr_t)t330, t325, gm_srclv3pj5es0f8o, 197, 13);
                        void * t331 = GM_LD(void *, ((uint8_t *)&F.l10));
                        uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                        uint64_t t333 = gm_l15;
                        uint64_t t334 = gm_l6;
                        uint64_t r335; bool o336 = __builtin_add_overflow(t333, t334, &r335);
                        if (o336) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 197, 26);
                        uint64_t t337 = r335;
                        if ((uintptr_t)t337 >= (uintptr_t)(t332)) gm_trap_index((uintptr_t)t337, t332, gm_srclv3pj5es0f8o, 197, 24);
                        uint32_t t338 = GM_LD(uint32_t, (((uint8_t *)t331) + (uintptr_t)t337 * 4));
                        uint64_t t339 = gm_l27;
                        uint32_t t340 = (uint32_t)t339;
                        uint32_t t341 = (uint32_t)((uint32_t)t338 + (uint32_t)t340);
                        GM_ST(uint32_t, (((uint8_t *)t324) + (uintptr_t)t330 * 4), t341);
                    }
                    void * t342 = GM_LD(void *, ((uint8_t *)&F.l11));
                    uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                    uint64_t t344 = gm_l15;
                    if ((uintptr_t)t344 >= (uintptr_t)(t343)) gm_trap_index((uintptr_t)t344, t343, gm_srclv3pj5es0f8o, 199, 9);
                    uint64_t t345 = gm_l17;
                    uint32_t t346 = (uint32_t)t345;
                    GM_ST(uint32_t, (((uint8_t *)t342) + (uintptr_t)t344 * 4), t346);
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    {
        void * t347 = (void *)((uint8_t *)&F.l11);
        gm_f_trim_8rdppmk(t347);
        gm_trqfvmjtt4sij t348;
        gm_f_list_go2qg0b_sso7d0d((void *)&t348, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l32 = t348;
        void * t349 = (void *)((uint8_t *)&F.l32);
        uint64_t t350 = gm_l6;
        gm_b0_1 t351 = gm_f_reserve_8hbo1q9_sso7d0d((void *)NULL, cx, NULL, t349, t350);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l34 = ((uint64_t)0ULL);
        uint64_t t352 = gm_l6;
        gm_l33 = t352;
        {
            for (;;) {
                uint64_t t353 = gm_l34;
                uint64_t t354 = gm_l33;
                uint8_t t355 = (t353 < t354);
                if (!t355) {
                    goto gm_lb17;
                }
                {
                    {
                        {
                            uint64_t t356 = gm_l34;
                            gm_l35 = t356;
                            void * t357 = GM_LD(void *, ((uint8_t *)&F.l10));
                            uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                            uint64_t t359 = gm_l35;
                            if ((uintptr_t)t359 >= (uintptr_t)(t358)) gm_trap_index((uintptr_t)t359, t358, gm_srclv3pj5es0f8o, 206, 14);
                            uint32_t t360 = GM_LD(uint32_t, (((uint8_t *)t357) + (uintptr_t)t359 * 4));
                            gm_l36 = t360;
                            uint32_t t361 = gm_l8;
                            uint8_t t362 = (t361 > ((uint32_t)0ULL));
                            if (t362) {
                                void * t363 = GM_LD(void *, ((uint8_t *)&F.l10));
                                uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                uint64_t t365 = gm_l35;
                                uint64_t r366; bool o367 = __builtin_add_overflow(t365, ((uint64_t)1ULL), &r366);
                                if (o367) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 208, 21);
                                uint64_t t368 = r366;
                                if ((uintptr_t)t368 >= (uintptr_t)(t364)) gm_trap_index((uintptr_t)t368, t364, gm_srclv3pj5es0f8o, 208, 19);
                                uint32_t t369 = GM_LD(uint32_t, (((uint8_t *)t363) + (uintptr_t)t368 * 4));
                                gm_l37 = t369;
                                uint64_t t370 = gm_l35;
                                uint64_t r371; bool o372 = __builtin_add_overflow(t370, ((uint64_t)1ULL), &r371);
                                if (o372) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 209, 16);
                                uint64_t t373 = r371;
                                uint64_t t374 = gm_l6;
                                uint8_t t375 = ((t373 == t374));
                                if (t375) {
                                    gm_l37 = ((uint32_t)0ULL);
                                }
                                uint32_t t376 = gm_l36;
                                uint32_t t377 = gm_l8;
                                unsigned __int128 n378 = (unsigned __int128)t377;
                                if (n378 >= 32) gm_trap_shift((uint64_t)n378, "u32", gm_srclv3pj5es0f8o, 210, 18);
                                uint32_t t379 = (uint32_t)(t376 >> (int)n378);
                                uint32_t t380 = gm_l37;
                                uint32_t t381 = gm_l8;
                                uint32_t x384 = ((uint32_t)32ULL);
                                uint32_t r382 = (uint32_t)(x384 - t381); bool o383 = r382 > x384;
                                if (o383) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 210, 37);
                                uint32_t t385 = r382;
                                unsigned __int128 n386 = (unsigned __int128)t385;
                                if (n386 >= 32) gm_trap_shift((uint64_t)n386, "u32", gm_srclv3pj5es0f8o, 210, 29);
                                uint32_t t387 = (uint32_t)((uint32_t)t380 << (int)n386);
                                uint32_t t388 = (uint32_t)(t379 | t387);
                                gm_l36 = t388;
                            }
                            void * t389 = (void *)((uint8_t *)&F.l32);
                            uint32_t t390 = gm_l36;
                            gm_b0_1 t391 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t389, t390);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb20;
                        }
gm_lb21:;
                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 205, 5);
                    }
gm_lb20:;
                }
gm_lb19:;
                uint64_t t392 = gm_l34;
                uint64_t t393 = (uint64_t)((uint64_t)t392 + (uint64_t)((uint64_t)1ULL));
                gm_l34 = t393;
            }
        }
gm_lb17:;
        void * t394 = (void *)((uint8_t *)&F.l32);
        gm_f_trim_8rdppmk(t394);
        gm_trqfvmjtt4sij t395 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l11));
        gm_trqfvmjtt4sij t396 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l32));
        gm_td7pkamr64l0c t397;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t397 + 0), t395);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t397 + 40), t396);
        memmove(gm_out, (((uint8_t *)&t397) + 0), 80);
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
inline __attribute__((aligned(4))) void gm_f_mag_divrem_small_1qs5pmr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1) {
    struct gm_fr_mag_divrem_small_1qs5pmr F;
    gm_b16_8 gm_l0; /* a */
    uint32_t gm_l1; /* d */
    uint64_t gm_l3; /* rem */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* cur */
    GM_STACK_CHECK(&F, 377u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        gm_trqfvmjtt4sij t6;
        gm_f_zeros_h0vjgnm((void *)&t6, (void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t6;
    }
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l4 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l4;
            uint8_t t9 = (t8 > ((uint64_t)0ULL));
            if (!t9) {
                goto gm_lb1;
            }
            {
                uint64_t t10 = gm_l4;
                uint64_t x13 = t10;
                uint64_t r11 = (uint64_t)(x13 - ((uint64_t)1ULL)); bool o12 = r11 > x13;
                if (o12) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 115, 9);
                uint64_t t14 = r11;
                gm_l4 = t14;
                uint64_t t15 = gm_l3;
                unsigned __int128 n16 = (unsigned __int128)((uint64_t)32ULL);
                if (n16 >= 64) gm_trap_shift((uint64_t)n16, "u64", gm_srclv3pj5es0f8o, 116, 17);
                uint64_t t17 = (uint64_t)((uint64_t)t15 << (int)n16);
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t20 = gm_l4;
                if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srclv3pj5es0f8o, 116, 35);
                uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t18) + (uintptr_t)t20 * 4));
                uint64_t t22 = (uint64_t)t21;
                uint64_t t23 = (uint64_t)(t17 | t22);
                gm_l5 = t23;
                void * t24 = GM_LD(void *, ((uint8_t *)&F.l2));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                uint64_t t26 = gm_l4;
                if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srclv3pj5es0f8o, 117, 9);
                uint64_t t27 = gm_l5;
                uint32_t t28 = gm_l1;
                uint64_t t29 = (uint64_t)t28;
                if (t29 == 0) gm_trap("division by zero", gm_srclv3pj5es0f8o, 117, 17);
                uint64_t t30 = (uint64_t)(t27 / t29);
                uint32_t t31 = (uint32_t)t30;
                GM_ST(uint32_t, (((uint8_t *)t24) + (uintptr_t)t26 * 4), t31);
                uint64_t t32 = gm_l5;
                uint32_t t33 = gm_l1;
                uint64_t t34 = (uint64_t)t33;
                if (t34 == 0) gm_trap("division by zero", gm_srclv3pj5es0f8o, 118, 15);
                uint64_t t35 = (uint64_t)(t32 % t34);
                gm_l3 = t35;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t36 = (void *)((uint8_t *)&F.l2);
    gm_f_trim_8rdppmk(t36);
    {
        uint64_t t37 = gm_l3;
        gm_trqfvmjtt4sij t38 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        uint32_t t39 = (uint32_t)t37;
        gm_tfqiukge1b9q0 t40;
        GM_ST(uint32_t, (uint8_t *)&t40 + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t40 + 0), t38);
        GM_ST(uint32_t, ((uint8_t *)&t40 + 40), t39);
        memmove(gm_out, (((uint8_t *)&t40) + 0), 48);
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
inline __attribute__((aligned(4))) void gm_f_mag_divrem_small_1qs5pmr_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1) {
    struct gm_fr_mag_divrem_small_1qs5pmr F;
    gm_b16_8 gm_l0; /* a */
    uint32_t gm_l1; /* d */
    uint64_t gm_l3; /* rem */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* cur */
    GM_STACK_CHECK(&F, 377u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        gm_trqfvmjtt4sij t6;
        gm_f_zeros_h0vjgnm_s3ehn79((void *)&t6, (void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t6;
    }
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l4 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l4;
            uint8_t t9 = (t8 > ((uint64_t)0ULL));
            if (!t9) {
                goto gm_lb1;
            }
            {
                uint64_t t10 = gm_l4;
                uint64_t x13 = t10;
                uint64_t r11 = (uint64_t)(x13 - ((uint64_t)1ULL)); bool o12 = r11 > x13;
                if (o12) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 115, 9);
                uint64_t t14 = r11;
                gm_l4 = t14;
                uint64_t t15 = gm_l3;
                unsigned __int128 n16 = (unsigned __int128)((uint64_t)32ULL);
                if (n16 >= 64) gm_trap_shift((uint64_t)n16, "u64", gm_srclv3pj5es0f8o, 116, 17);
                uint64_t t17 = (uint64_t)((uint64_t)t15 << (int)n16);
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t20 = gm_l4;
                if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srclv3pj5es0f8o, 116, 35);
                uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t18) + (uintptr_t)t20 * 4));
                uint64_t t22 = (uint64_t)t21;
                uint64_t t23 = (uint64_t)(t17 | t22);
                gm_l5 = t23;
                void * t24 = GM_LD(void *, ((uint8_t *)&F.l2));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                uint64_t t26 = gm_l4;
                if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srclv3pj5es0f8o, 117, 9);
                uint64_t t27 = gm_l5;
                uint32_t t28 = gm_l1;
                uint64_t t29 = (uint64_t)t28;
                if (t29 == 0) gm_trap("division by zero", gm_srclv3pj5es0f8o, 117, 17);
                uint64_t t30 = (uint64_t)(t27 / t29);
                uint32_t t31 = (uint32_t)t30;
                GM_ST(uint32_t, (((uint8_t *)t24) + (uintptr_t)t26 * 4), t31);
                uint64_t t32 = gm_l5;
                uint32_t t33 = gm_l1;
                uint64_t t34 = (uint64_t)t33;
                if (t34 == 0) gm_trap("division by zero", gm_srclv3pj5es0f8o, 118, 15);
                uint64_t t35 = (uint64_t)(t32 % t34);
                gm_l3 = t35;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t36 = (void *)((uint8_t *)&F.l2);
    gm_f_trim_8rdppmk(t36);
    {
        uint64_t t37 = gm_l3;
        gm_trqfvmjtt4sij t38 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        uint32_t t39 = (uint32_t)t37;
        gm_tfqiukge1b9q0 t40;
        GM_ST(uint32_t, (uint8_t *)&t40 + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t40 + 0), t38);
        GM_ST(uint32_t, ((uint8_t *)&t40 + 40), t39);
        memmove(gm_out, (((uint8_t *)&t40) + 0), 48);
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
inline __attribute__((aligned(4))) void gm_f_mag_divrem_small_1qs5pmr_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1) {
    struct gm_fr_mag_divrem_small_1qs5pmr F;
    gm_b16_8 gm_l0; /* a */
    uint32_t gm_l1; /* d */
    uint64_t gm_l3; /* rem */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* cur */
    GM_STACK_CHECK(&F, 377u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        gm_trqfvmjtt4sij t6;
        gm_f_zeros_h0vjgnm_s8bq5vr((void *)&t6, (void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t6;
    }
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l4 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l4;
            uint8_t t9 = (t8 > ((uint64_t)0ULL));
            if (!t9) {
                goto gm_lb1;
            }
            {
                uint64_t t10 = gm_l4;
                uint64_t x13 = t10;
                uint64_t r11 = (uint64_t)(x13 - ((uint64_t)1ULL)); bool o12 = r11 > x13;
                if (o12) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 115, 9);
                uint64_t t14 = r11;
                gm_l4 = t14;
                uint64_t t15 = gm_l3;
                unsigned __int128 n16 = (unsigned __int128)((uint64_t)32ULL);
                if (n16 >= 64) gm_trap_shift((uint64_t)n16, "u64", gm_srclv3pj5es0f8o, 116, 17);
                uint64_t t17 = (uint64_t)((uint64_t)t15 << (int)n16);
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t20 = gm_l4;
                if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srclv3pj5es0f8o, 116, 35);
                uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t18) + (uintptr_t)t20 * 4));
                uint64_t t22 = (uint64_t)t21;
                uint64_t t23 = (uint64_t)(t17 | t22);
                gm_l5 = t23;
                void * t24 = GM_LD(void *, ((uint8_t *)&F.l2));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                uint64_t t26 = gm_l4;
                if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srclv3pj5es0f8o, 117, 9);
                uint64_t t27 = gm_l5;
                uint32_t t28 = gm_l1;
                uint64_t t29 = (uint64_t)t28;
                if (t29 == 0) gm_trap("division by zero", gm_srclv3pj5es0f8o, 117, 17);
                uint64_t t30 = (uint64_t)(t27 / t29);
                uint32_t t31 = (uint32_t)t30;
                GM_ST(uint32_t, (((uint8_t *)t24) + (uintptr_t)t26 * 4), t31);
                uint64_t t32 = gm_l5;
                uint32_t t33 = gm_l1;
                uint64_t t34 = (uint64_t)t33;
                if (t34 == 0) gm_trap("division by zero", gm_srclv3pj5es0f8o, 118, 15);
                uint64_t t35 = (uint64_t)(t32 % t34);
                gm_l3 = t35;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t36 = (void *)((uint8_t *)&F.l2);
    gm_f_trim_8rdppmk(t36);
    {
        uint64_t t37 = gm_l3;
        gm_trqfvmjtt4sij t38 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        uint32_t t39 = (uint32_t)t37;
        gm_tfqiukge1b9q0 t40;
        GM_ST(uint32_t, (uint8_t *)&t40 + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t40 + 0), t38);
        GM_ST(uint32_t, ((uint8_t *)&t40 + 40), t39);
        memmove(gm_out, (((uint8_t *)&t40) + 0), 48);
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
inline __attribute__((aligned(4))) void gm_f_mag_divrem_small_1qs5pmr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1) {
    struct gm_fr_mag_divrem_small_1qs5pmr F;
    gm_b16_8 gm_l0; /* a */
    uint32_t gm_l1; /* d */
    uint64_t gm_l3; /* rem */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* cur */
    GM_STACK_CHECK(&F, 377u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        gm_trqfvmjtt4sij t6;
        gm_f_zeros_h0vjgnm_sso7d0d((void *)&t6, (void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t6;
    }
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l4 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l4;
            uint8_t t9 = (t8 > ((uint64_t)0ULL));
            if (!t9) {
                goto gm_lb1;
            }
            {
                uint64_t t10 = gm_l4;
                uint64_t x13 = t10;
                uint64_t r11 = (uint64_t)(x13 - ((uint64_t)1ULL)); bool o12 = r11 > x13;
                if (o12) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 115, 9);
                uint64_t t14 = r11;
                gm_l4 = t14;
                uint64_t t15 = gm_l3;
                unsigned __int128 n16 = (unsigned __int128)((uint64_t)32ULL);
                if (n16 >= 64) gm_trap_shift((uint64_t)n16, "u64", gm_srclv3pj5es0f8o, 116, 17);
                uint64_t t17 = (uint64_t)((uint64_t)t15 << (int)n16);
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t20 = gm_l4;
                if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srclv3pj5es0f8o, 116, 35);
                uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t18) + (uintptr_t)t20 * 4));
                uint64_t t22 = (uint64_t)t21;
                uint64_t t23 = (uint64_t)(t17 | t22);
                gm_l5 = t23;
                void * t24 = GM_LD(void *, ((uint8_t *)&F.l2));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                uint64_t t26 = gm_l4;
                if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srclv3pj5es0f8o, 117, 9);
                uint64_t t27 = gm_l5;
                uint32_t t28 = gm_l1;
                uint64_t t29 = (uint64_t)t28;
                if (t29 == 0) gm_trap("division by zero", gm_srclv3pj5es0f8o, 117, 17);
                uint64_t t30 = (uint64_t)(t27 / t29);
                uint32_t t31 = (uint32_t)t30;
                GM_ST(uint32_t, (((uint8_t *)t24) + (uintptr_t)t26 * 4), t31);
                uint64_t t32 = gm_l5;
                uint32_t t33 = gm_l1;
                uint64_t t34 = (uint64_t)t33;
                if (t34 == 0) gm_trap("division by zero", gm_srclv3pj5es0f8o, 118, 15);
                uint64_t t35 = (uint64_t)(t32 % t34);
                gm_l3 = t35;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t36 = (void *)((uint8_t *)&F.l2);
    gm_f_trim_8rdppmk(t36);
    {
        uint64_t t37 = gm_l3;
        gm_trqfvmjtt4sij t38 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        uint32_t t39 = (uint32_t)t37;
        gm_tfqiukge1b9q0 t40;
        GM_ST(uint32_t, (uint8_t *)&t40 + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t40 + 0), t38);
        GM_ST(uint32_t, ((uint8_t *)&t40 + 40), t39);
        memmove(gm_out, (((uint8_t *)&t40) + 0), 48);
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
extern __attribute__((aligned(4))) void gm_f_mag_inc_ku3vbu2(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) void gm_f_mag_inc_ku3vbu2_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) void gm_f_mag_inc_ku3vbu2_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) void gm_f_mag_inc_ku3vbu2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_mag_low_bits_set_mr405qt(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mag_low_bits_set_mr405qt F;
    gm_b16_8 gm_l0; /* a */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* whole */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    uint32_t gm_l6; /* bits */
    uint32_t gm_l7; /* mask */
    GM_STACK_CHECK_SHALLOW(&F, 292u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t9 = gm_l1;
    unsigned __int128 n10 = (unsigned __int128)((uint64_t)5ULL);
    if (n10 >= 64) gm_trap_shift((uint64_t)n10, "u64", gm_srclv3pj5es0f8o, 261, 14);
    uint64_t t11 = (uint64_t)(t9 >> (int)n10);
    gm_l2 = t11;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l3 = t12;
    {
        for (;;) {
            uint64_t t13 = gm_l4;
            uint64_t t14 = gm_l3;
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t16 = gm_l4;
                        gm_l5 = t16;
                        uint64_t t17 = gm_l5;
                        uint64_t t18 = (uint64_t)t17;
                        uint64_t t19 = gm_l2;
                        uint8_t t20 = (t18 >= t19);
                        if (t20) {
                            goto gm_lb1;
                        }
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t23 = gm_l5;
                        uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)t21) + (uintptr_t)t23 * 4));
                        uint8_t t25 = (!(t24 == ((uint32_t)0ULL)));
                        if (t25) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 262, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t26 = gm_l4;
            uint64_t t27 = (uint64_t)((uint64_t)t26 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t27;
        }
    }
gm_lb1:;
    uint64_t t28 = gm_l1;
    uint64_t t29 = (uint64_t)(t28 & ((uint64_t)31ULL));
    uint32_t t30 = (uint32_t)t29;
    gm_l6 = t30;
    {
        {
            uint32_t t31 = gm_l6;
            uint8_t t32 = (t31 > ((uint32_t)0ULL));
            if (!t32) {
                goto gm_lb7;
            }
            uint64_t t33 = gm_l2;
            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t35 = (uint64_t)t34;
            uint8_t t36 = (t33 < t35);
            if (!t36) {
                goto gm_lb7;
            }
            uint32_t t37 = gm_l6;
            unsigned __int128 n38 = (unsigned __int128)t37;
            if (n38 >= 32) gm_trap_shift((uint64_t)n38, "u32", gm_srclv3pj5es0f8o, 268, 18);
            uint32_t t39 = (uint32_t)((uint32_t)((uint32_t)1ULL) << (int)n38);
            uint32_t x42 = t39;
            uint32_t r40 = (uint32_t)(x42 - ((uint32_t)1ULL)); bool o41 = r40 > x42;
            if (o41) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 268, 17);
            uint32_t t43 = r40;
            gm_l7 = t43;
            void * t44 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t46 = gm_l2;
            uint64_t t47 = (uint64_t)t46;
            if ((uintptr_t)t47 >= (uintptr_t)(t45)) gm_trap_index((uintptr_t)t47, t45, gm_srclv3pj5es0f8o, 269, 13);
            uint32_t t48 = GM_LD(uint32_t, (((uint8_t *)t44) + (uintptr_t)t47 * 4));
            uint32_t t49 = gm_l7;
            uint32_t t50 = (uint32_t)(t48 & t49);
            uint8_t t51 = (!(t50 == ((uint32_t)0ULL)));
            if (t51) {
                F.ret = ((uint8_t)1);
                goto gm_fret;
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_mag_mul_if5s38k(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_mag_mul_if5s38k F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    uint64_t gm_l6; /* ai */
    uint64_t gm_l7; /* carry */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* j */
    uint64_t gm_l11; /* t */
    GM_STACK_CHECK(&F, 587u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l12;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t13 = ((t12 == ((uint64_t)0ULL)));
    if (t13) {
        gm_l12 = ((uint8_t)1);
    } else {
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t15 = ((t14 == ((uint64_t)0ULL)));
        gm_l12 = t15;
    }
    uint8_t t16 = gm_l12;
    if (t16) {
        gm_f_list_go2qg0b((void *)&(*(gm_trqfvmjtt4sij *)gm_out), (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    {
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r19; bool o20 = __builtin_add_overflow(t17, t18, &r19);
        if (o20) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 93, 16);
        uint64_t t21 = r19;
        gm_trqfvmjtt4sij t22;
        gm_f_zeros_h0vjgnm((void *)&t22, (void *)NULL, cx, NULL, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t22;
    }
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l3 = t23;
    {
        for (;;) {
            uint64_t t24 = gm_l4;
            uint64_t t25 = gm_l3;
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t27 = gm_l4;
                        gm_l5 = t27;
                        void * t28 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t30 = gm_l5;
                        uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
                        uint64_t t32 = (uint64_t)t31;
                        gm_l6 = t32;
                        uint64_t t33 = gm_l6;
                        uint8_t t34 = ((t33 == ((uint64_t)0ULL)));
                        if (t34) {
                            goto gm_lb3;
                        }
                        gm_l7 = ((uint64_t)0ULL);
                        gm_l9 = ((uint64_t)0ULL);
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        gm_l8 = t35;
                        {
                            for (;;) {
                                uint64_t t36 = gm_l9;
                                uint64_t t37 = gm_l8;
                                uint8_t t38 = (t36 < t37);
                                if (!t38) {
                                    goto gm_lb6;
                                }
                                {
                                    {
                                        {
                                            uint64_t t39 = gm_l9;
                                            gm_l10 = t39;
                                            uint64_t t40 = gm_l6;
                                            void * t41 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                            uint64_t t43 = gm_l10;
                                            uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t41) + (uintptr_t)t43 * 4));
                                            uint64_t t45 = (uint64_t)t44;
                                            uint64_t r46; bool o47 = __builtin_mul_overflow(t40, t45, &r46);
                                            if (o47) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 99, 18);
                                            uint64_t t48 = r46;
                                            void * t49 = GM_LD(void *, ((uint8_t *)&F.l2));
                                            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                            uint64_t t51 = gm_l5;
                                            uint64_t t52 = gm_l10;
                                            uint64_t r53; bool o54 = __builtin_add_overflow(t51, t52, &r53);
                                            if (o54) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 99, 41);
                                            uint64_t t55 = r53;
                                            if ((uintptr_t)t55 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t55, t50, gm_srclv3pj5es0f8o, 99, 39);
                                            uint32_t t56 = GM_LD(uint32_t, (((uint8_t *)t49) + (uintptr_t)t55 * 4));
                                            uint64_t t57 = (uint64_t)t56;
                                            uint64_t r58; bool o59 = __builtin_add_overflow(t48, t57, &r58);
                                            if (o59) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 99, 18);
                                            uint64_t t60 = r58;
                                            uint64_t t61 = gm_l7;
                                            uint64_t r62; bool o63 = __builtin_add_overflow(t60, t61, &r62);
                                            if (o63) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 99, 18);
                                            uint64_t t64 = r62;
                                            gm_l11 = t64;
                                            void * t65 = GM_LD(void *, ((uint8_t *)&F.l2));
                                            uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                            uint64_t t67 = gm_l5;
                                            uint64_t t68 = gm_l10;
                                            uint64_t r69; bool o70 = __builtin_add_overflow(t67, t68, &r69);
                                            if (o70) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 100, 15);
                                            uint64_t t71 = r69;
                                            if ((uintptr_t)t71 >= (uintptr_t)(t66)) gm_trap_index((uintptr_t)t71, t66, gm_srclv3pj5es0f8o, 100, 13);
                                            uint64_t t72 = gm_l11;
                                            uint32_t t73 = (uint32_t)t72;
                                            GM_ST(uint32_t, (((uint8_t *)t65) + (uintptr_t)t71 * 4), t73);
                                            uint64_t t74 = gm_l11;
                                            unsigned __int128 n75 = (unsigned __int128)((uint64_t)32ULL);
                                            if (n75 >= 64) gm_trap_shift((uint64_t)n75, "u64", gm_srclv3pj5es0f8o, 101, 21);
                                            uint64_t t76 = (uint64_t)(t74 >> (int)n75);
                                            gm_l7 = t76;
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 98, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t77 = gm_l9;
                                uint64_t t78 = (uint64_t)((uint64_t)t77 + (uint64_t)((uint64_t)1ULL));
                                gm_l9 = t78;
                            }
                        }
gm_lb6:;
                        void * t79 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        uint64_t t81 = gm_l5;
                        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r83; bool o84 = __builtin_add_overflow(t81, t82, &r83);
                        if (o84) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 103, 11);
                        uint64_t t85 = r83;
                        if ((uintptr_t)t85 >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)t85, t80, gm_srclv3pj5es0f8o, 103, 9);
                        uint64_t t86 = gm_l7;
                        uint32_t t87 = (uint32_t)t86;
                        GM_ST(uint32_t, (((uint8_t *)t79) + (uintptr_t)t85 * 4), t87);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 94, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t88 = gm_l4;
            uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t89;
        }
    }
gm_lb1:;
    void * t90 = (void *)((uint8_t *)&F.l2);
    gm_f_trim_8rdppmk(t90);
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
__attribute__((aligned(4))) void gm_f_mag_mul_if5s38k_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_mag_mul_if5s38k F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    uint64_t gm_l6; /* ai */
    uint64_t gm_l7; /* carry */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* j */
    uint64_t gm_l11; /* t */
    GM_STACK_CHECK(&F, 587u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l12;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t13 = ((t12 == ((uint64_t)0ULL)));
    if (t13) {
        gm_l12 = ((uint8_t)1);
    } else {
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t15 = ((t14 == ((uint64_t)0ULL)));
        gm_l12 = t15;
    }
    uint8_t t16 = gm_l12;
    if (t16) {
        gm_f_list_go2qg0b_s3ehn79((void *)&(*(gm_trqfvmjtt4sij *)gm_out), (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    {
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r19; bool o20 = __builtin_add_overflow(t17, t18, &r19);
        if (o20) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 93, 16);
        uint64_t t21 = r19;
        gm_trqfvmjtt4sij t22;
        gm_f_zeros_h0vjgnm_s3ehn79((void *)&t22, (void *)NULL, cx, NULL, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t22;
    }
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l3 = t23;
    {
        for (;;) {
            uint64_t t24 = gm_l4;
            uint64_t t25 = gm_l3;
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t27 = gm_l4;
                        gm_l5 = t27;
                        void * t28 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t30 = gm_l5;
                        uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
                        uint64_t t32 = (uint64_t)t31;
                        gm_l6 = t32;
                        uint64_t t33 = gm_l6;
                        uint8_t t34 = ((t33 == ((uint64_t)0ULL)));
                        if (t34) {
                            goto gm_lb3;
                        }
                        gm_l7 = ((uint64_t)0ULL);
                        gm_l9 = ((uint64_t)0ULL);
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        gm_l8 = t35;
                        {
                            for (;;) {
                                uint64_t t36 = gm_l9;
                                uint64_t t37 = gm_l8;
                                uint8_t t38 = (t36 < t37);
                                if (!t38) {
                                    goto gm_lb6;
                                }
                                {
                                    {
                                        {
                                            uint64_t t39 = gm_l9;
                                            gm_l10 = t39;
                                            uint64_t t40 = gm_l6;
                                            void * t41 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                            uint64_t t43 = gm_l10;
                                            uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t41) + (uintptr_t)t43 * 4));
                                            uint64_t t45 = (uint64_t)t44;
                                            uint64_t r46; bool o47 = __builtin_mul_overflow(t40, t45, &r46);
                                            if (o47) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 99, 18);
                                            uint64_t t48 = r46;
                                            void * t49 = GM_LD(void *, ((uint8_t *)&F.l2));
                                            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                            uint64_t t51 = gm_l5;
                                            uint64_t t52 = gm_l10;
                                            uint64_t r53; bool o54 = __builtin_add_overflow(t51, t52, &r53);
                                            if (o54) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 99, 41);
                                            uint64_t t55 = r53;
                                            if ((uintptr_t)t55 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t55, t50, gm_srclv3pj5es0f8o, 99, 39);
                                            uint32_t t56 = GM_LD(uint32_t, (((uint8_t *)t49) + (uintptr_t)t55 * 4));
                                            uint64_t t57 = (uint64_t)t56;
                                            uint64_t r58; bool o59 = __builtin_add_overflow(t48, t57, &r58);
                                            if (o59) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 99, 18);
                                            uint64_t t60 = r58;
                                            uint64_t t61 = gm_l7;
                                            uint64_t r62; bool o63 = __builtin_add_overflow(t60, t61, &r62);
                                            if (o63) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 99, 18);
                                            uint64_t t64 = r62;
                                            gm_l11 = t64;
                                            void * t65 = GM_LD(void *, ((uint8_t *)&F.l2));
                                            uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                            uint64_t t67 = gm_l5;
                                            uint64_t t68 = gm_l10;
                                            uint64_t r69; bool o70 = __builtin_add_overflow(t67, t68, &r69);
                                            if (o70) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 100, 15);
                                            uint64_t t71 = r69;
                                            if ((uintptr_t)t71 >= (uintptr_t)(t66)) gm_trap_index((uintptr_t)t71, t66, gm_srclv3pj5es0f8o, 100, 13);
                                            uint64_t t72 = gm_l11;
                                            uint32_t t73 = (uint32_t)t72;
                                            GM_ST(uint32_t, (((uint8_t *)t65) + (uintptr_t)t71 * 4), t73);
                                            uint64_t t74 = gm_l11;
                                            unsigned __int128 n75 = (unsigned __int128)((uint64_t)32ULL);
                                            if (n75 >= 64) gm_trap_shift((uint64_t)n75, "u64", gm_srclv3pj5es0f8o, 101, 21);
                                            uint64_t t76 = (uint64_t)(t74 >> (int)n75);
                                            gm_l7 = t76;
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 98, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t77 = gm_l9;
                                uint64_t t78 = (uint64_t)((uint64_t)t77 + (uint64_t)((uint64_t)1ULL));
                                gm_l9 = t78;
                            }
                        }
gm_lb6:;
                        void * t79 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        uint64_t t81 = gm_l5;
                        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r83; bool o84 = __builtin_add_overflow(t81, t82, &r83);
                        if (o84) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 103, 11);
                        uint64_t t85 = r83;
                        if ((uintptr_t)t85 >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)t85, t80, gm_srclv3pj5es0f8o, 103, 9);
                        uint64_t t86 = gm_l7;
                        uint32_t t87 = (uint32_t)t86;
                        GM_ST(uint32_t, (((uint8_t *)t79) + (uintptr_t)t85 * 4), t87);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 94, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t88 = gm_l4;
            uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t89;
        }
    }
gm_lb1:;
    void * t90 = (void *)((uint8_t *)&F.l2);
    gm_f_trim_8rdppmk(t90);
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
__attribute__((aligned(4))) void gm_f_mag_mul_if5s38k_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_mag_mul_if5s38k F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    uint64_t gm_l6; /* ai */
    uint64_t gm_l7; /* carry */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* j */
    uint64_t gm_l11; /* t */
    GM_STACK_CHECK(&F, 587u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l12;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t13 = ((t12 == ((uint64_t)0ULL)));
    if (t13) {
        gm_l12 = ((uint8_t)1);
    } else {
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t15 = ((t14 == ((uint64_t)0ULL)));
        gm_l12 = t15;
    }
    uint8_t t16 = gm_l12;
    if (t16) {
        gm_f_list_go2qg0b_s8bq5vr((void *)&(*(gm_trqfvmjtt4sij *)gm_out), (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    {
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r19; bool o20 = __builtin_add_overflow(t17, t18, &r19);
        if (o20) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 93, 16);
        uint64_t t21 = r19;
        gm_trqfvmjtt4sij t22;
        gm_f_zeros_h0vjgnm_s8bq5vr((void *)&t22, (void *)NULL, cx, NULL, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t22;
    }
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l3 = t23;
    {
        for (;;) {
            uint64_t t24 = gm_l4;
            uint64_t t25 = gm_l3;
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t27 = gm_l4;
                        gm_l5 = t27;
                        void * t28 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t30 = gm_l5;
                        uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
                        uint64_t t32 = (uint64_t)t31;
                        gm_l6 = t32;
                        uint64_t t33 = gm_l6;
                        uint8_t t34 = ((t33 == ((uint64_t)0ULL)));
                        if (t34) {
                            goto gm_lb3;
                        }
                        gm_l7 = ((uint64_t)0ULL);
                        gm_l9 = ((uint64_t)0ULL);
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        gm_l8 = t35;
                        {
                            for (;;) {
                                uint64_t t36 = gm_l9;
                                uint64_t t37 = gm_l8;
                                uint8_t t38 = (t36 < t37);
                                if (!t38) {
                                    goto gm_lb6;
                                }
                                {
                                    {
                                        {
                                            uint64_t t39 = gm_l9;
                                            gm_l10 = t39;
                                            uint64_t t40 = gm_l6;
                                            void * t41 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                            uint64_t t43 = gm_l10;
                                            uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t41) + (uintptr_t)t43 * 4));
                                            uint64_t t45 = (uint64_t)t44;
                                            uint64_t r46; bool o47 = __builtin_mul_overflow(t40, t45, &r46);
                                            if (o47) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 99, 18);
                                            uint64_t t48 = r46;
                                            void * t49 = GM_LD(void *, ((uint8_t *)&F.l2));
                                            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                            uint64_t t51 = gm_l5;
                                            uint64_t t52 = gm_l10;
                                            uint64_t r53; bool o54 = __builtin_add_overflow(t51, t52, &r53);
                                            if (o54) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 99, 41);
                                            uint64_t t55 = r53;
                                            if ((uintptr_t)t55 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t55, t50, gm_srclv3pj5es0f8o, 99, 39);
                                            uint32_t t56 = GM_LD(uint32_t, (((uint8_t *)t49) + (uintptr_t)t55 * 4));
                                            uint64_t t57 = (uint64_t)t56;
                                            uint64_t r58; bool o59 = __builtin_add_overflow(t48, t57, &r58);
                                            if (o59) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 99, 18);
                                            uint64_t t60 = r58;
                                            uint64_t t61 = gm_l7;
                                            uint64_t r62; bool o63 = __builtin_add_overflow(t60, t61, &r62);
                                            if (o63) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 99, 18);
                                            uint64_t t64 = r62;
                                            gm_l11 = t64;
                                            void * t65 = GM_LD(void *, ((uint8_t *)&F.l2));
                                            uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                            uint64_t t67 = gm_l5;
                                            uint64_t t68 = gm_l10;
                                            uint64_t r69; bool o70 = __builtin_add_overflow(t67, t68, &r69);
                                            if (o70) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 100, 15);
                                            uint64_t t71 = r69;
                                            if ((uintptr_t)t71 >= (uintptr_t)(t66)) gm_trap_index((uintptr_t)t71, t66, gm_srclv3pj5es0f8o, 100, 13);
                                            uint64_t t72 = gm_l11;
                                            uint32_t t73 = (uint32_t)t72;
                                            GM_ST(uint32_t, (((uint8_t *)t65) + (uintptr_t)t71 * 4), t73);
                                            uint64_t t74 = gm_l11;
                                            unsigned __int128 n75 = (unsigned __int128)((uint64_t)32ULL);
                                            if (n75 >= 64) gm_trap_shift((uint64_t)n75, "u64", gm_srclv3pj5es0f8o, 101, 21);
                                            uint64_t t76 = (uint64_t)(t74 >> (int)n75);
                                            gm_l7 = t76;
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 98, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t77 = gm_l9;
                                uint64_t t78 = (uint64_t)((uint64_t)t77 + (uint64_t)((uint64_t)1ULL));
                                gm_l9 = t78;
                            }
                        }
gm_lb6:;
                        void * t79 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        uint64_t t81 = gm_l5;
                        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r83; bool o84 = __builtin_add_overflow(t81, t82, &r83);
                        if (o84) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 103, 11);
                        uint64_t t85 = r83;
                        if ((uintptr_t)t85 >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)t85, t80, gm_srclv3pj5es0f8o, 103, 9);
                        uint64_t t86 = gm_l7;
                        uint32_t t87 = (uint32_t)t86;
                        GM_ST(uint32_t, (((uint8_t *)t79) + (uintptr_t)t85 * 4), t87);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 94, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t88 = gm_l4;
            uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t89;
        }
    }
gm_lb1:;
    void * t90 = (void *)((uint8_t *)&F.l2);
    gm_f_trim_8rdppmk(t90);
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
__attribute__((aligned(4))) void gm_f_mag_mul_if5s38k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_mag_mul_if5s38k F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    uint64_t gm_l6; /* ai */
    uint64_t gm_l7; /* carry */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* j */
    uint64_t gm_l11; /* t */
    GM_STACK_CHECK(&F, 587u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l12;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t13 = ((t12 == ((uint64_t)0ULL)));
    if (t13) {
        gm_l12 = ((uint8_t)1);
    } else {
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t15 = ((t14 == ((uint64_t)0ULL)));
        gm_l12 = t15;
    }
    uint8_t t16 = gm_l12;
    if (t16) {
        gm_f_list_go2qg0b_sso7d0d((void *)&(*(gm_trqfvmjtt4sij *)gm_out), (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    {
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t r19; bool o20 = __builtin_add_overflow(t17, t18, &r19);
        if (o20) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 93, 16);
        uint64_t t21 = r19;
        gm_trqfvmjtt4sij t22;
        gm_f_zeros_h0vjgnm_sso7d0d((void *)&t22, (void *)NULL, cx, NULL, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t22;
    }
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l3 = t23;
    {
        for (;;) {
            uint64_t t24 = gm_l4;
            uint64_t t25 = gm_l3;
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t27 = gm_l4;
                        gm_l5 = t27;
                        void * t28 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t30 = gm_l5;
                        uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
                        uint64_t t32 = (uint64_t)t31;
                        gm_l6 = t32;
                        uint64_t t33 = gm_l6;
                        uint8_t t34 = ((t33 == ((uint64_t)0ULL)));
                        if (t34) {
                            goto gm_lb3;
                        }
                        gm_l7 = ((uint64_t)0ULL);
                        gm_l9 = ((uint64_t)0ULL);
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        gm_l8 = t35;
                        {
                            for (;;) {
                                uint64_t t36 = gm_l9;
                                uint64_t t37 = gm_l8;
                                uint8_t t38 = (t36 < t37);
                                if (!t38) {
                                    goto gm_lb6;
                                }
                                {
                                    {
                                        {
                                            uint64_t t39 = gm_l9;
                                            gm_l10 = t39;
                                            uint64_t t40 = gm_l6;
                                            void * t41 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                            uint64_t t43 = gm_l10;
                                            uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t41) + (uintptr_t)t43 * 4));
                                            uint64_t t45 = (uint64_t)t44;
                                            uint64_t r46; bool o47 = __builtin_mul_overflow(t40, t45, &r46);
                                            if (o47) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 99, 18);
                                            uint64_t t48 = r46;
                                            void * t49 = GM_LD(void *, ((uint8_t *)&F.l2));
                                            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                            uint64_t t51 = gm_l5;
                                            uint64_t t52 = gm_l10;
                                            uint64_t r53; bool o54 = __builtin_add_overflow(t51, t52, &r53);
                                            if (o54) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 99, 41);
                                            uint64_t t55 = r53;
                                            if ((uintptr_t)t55 >= (uintptr_t)(t50)) gm_trap_index((uintptr_t)t55, t50, gm_srclv3pj5es0f8o, 99, 39);
                                            uint32_t t56 = GM_LD(uint32_t, (((uint8_t *)t49) + (uintptr_t)t55 * 4));
                                            uint64_t t57 = (uint64_t)t56;
                                            uint64_t r58; bool o59 = __builtin_add_overflow(t48, t57, &r58);
                                            if (o59) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 99, 18);
                                            uint64_t t60 = r58;
                                            uint64_t t61 = gm_l7;
                                            uint64_t r62; bool o63 = __builtin_add_overflow(t60, t61, &r62);
                                            if (o63) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 99, 18);
                                            uint64_t t64 = r62;
                                            gm_l11 = t64;
                                            void * t65 = GM_LD(void *, ((uint8_t *)&F.l2));
                                            uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                            uint64_t t67 = gm_l5;
                                            uint64_t t68 = gm_l10;
                                            uint64_t r69; bool o70 = __builtin_add_overflow(t67, t68, &r69);
                                            if (o70) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 100, 15);
                                            uint64_t t71 = r69;
                                            if ((uintptr_t)t71 >= (uintptr_t)(t66)) gm_trap_index((uintptr_t)t71, t66, gm_srclv3pj5es0f8o, 100, 13);
                                            uint64_t t72 = gm_l11;
                                            uint32_t t73 = (uint32_t)t72;
                                            GM_ST(uint32_t, (((uint8_t *)t65) + (uintptr_t)t71 * 4), t73);
                                            uint64_t t74 = gm_l11;
                                            unsigned __int128 n75 = (unsigned __int128)((uint64_t)32ULL);
                                            if (n75 >= 64) gm_trap_shift((uint64_t)n75, "u64", gm_srclv3pj5es0f8o, 101, 21);
                                            uint64_t t76 = (uint64_t)(t74 >> (int)n75);
                                            gm_l7 = t76;
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 98, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t77 = gm_l9;
                                uint64_t t78 = (uint64_t)((uint64_t)t77 + (uint64_t)((uint64_t)1ULL));
                                gm_l9 = t78;
                            }
                        }
gm_lb6:;
                        void * t79 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        uint64_t t81 = gm_l5;
                        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t r83; bool o84 = __builtin_add_overflow(t81, t82, &r83);
                        if (o84) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 103, 11);
                        uint64_t t85 = r83;
                        if ((uintptr_t)t85 >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)t85, t80, gm_srclv3pj5es0f8o, 103, 9);
                        uint64_t t86 = gm_l7;
                        uint32_t t87 = (uint32_t)t86;
                        GM_ST(uint32_t, (((uint8_t *)t79) + (uintptr_t)t85 * 4), t87);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 94, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t88 = gm_l4;
            uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t89;
        }
    }
gm_lb1:;
    void * t90 = (void *)((uint8_t *)&F.l2);
    gm_f_trim_8rdppmk(t90);
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
inline __attribute__((aligned(4))) void gm_f_mag_shl_5df643p(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_mag_shl_5df643p F;
    gm_b16_8 gm_l0; /* a */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* limbs */
    uint32_t gm_l3; /* bits */
    uint32_t gm_l5; /* carry */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* x */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_f_list_go2qg0b((void *)&(*(gm_trqfvmjtt4sij *)gm_out), (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    uint64_t t9 = gm_l1;
    unsigned __int128 n10 = (unsigned __int128)((uint64_t)5ULL);
    if (n10 >= 64) gm_trap_shift((uint64_t)n10, "u64", gm_srclv3pj5es0f8o, 221, 15);
    uint64_t t11 = (uint64_t)(t9 >> (int)n10);
    uint64_t t12 = (uint64_t)t11;
    gm_l2 = t12;
    uint64_t t13 = gm_l1;
    uint64_t t14 = (uint64_t)(t13 & ((uint64_t)31ULL));
    uint32_t t15 = (uint32_t)t14;
    gm_l3 = t15;
    {
        uint64_t t16 = gm_l2;
        gm_trqfvmjtt4sij t17;
        gm_f_zeros_h0vjgnm((void *)&t17, (void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t17;
    }
    void * t18 = (void *)((uint8_t *)&F.l4);
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
    if (o21) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 224, 15);
    uint64_t t22 = r20;
    gm_b0_1 t23 = gm_f_reserve_8hbo1q9((void *)NULL, cx, NULL, t18, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t24 = gm_l3;
    uint8_t t25 = ((t24 == ((uint32_t)0ULL)));
    if (t25) {
        void * t26 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t27 = gm_l0;
        gm_b0_1 t28 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t26, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memmove(gm_out, ((uint8_t *)&F.l4), 40);
        goto gm_fdone;
    }
    gm_l5 = ((uint32_t)0ULL);
    gm_b16_8 t29 = gm_l0;
    gm_l6 = t29;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l7;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t35 = gm_l7;
                {
                    {
                        uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)t33) + (uintptr_t)t35 * 4));
                        gm_l8 = t36;
                        void * t37 = (void *)((uint8_t *)&F.l4);
                        uint32_t t38 = gm_l8;
                        uint32_t t39 = gm_l3;
                        unsigned __int128 n40 = (unsigned __int128)t39;
                        if (n40 >= 32) gm_trap_shift((uint64_t)n40, "u32", gm_srclv3pj5es0f8o, 231, 17);
                        uint32_t t41 = (uint32_t)((uint32_t)t38 << (int)n40);
                        uint32_t t42 = gm_l5;
                        uint32_t t43 = (uint32_t)(t41 | t42);
                        gm_b0_1 t44 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t37, t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t45 = gm_l8;
                        uint32_t t46 = gm_l3;
                        uint32_t x49 = ((uint32_t)32ULL);
                        uint32_t r47 = (uint32_t)(x49 - t46); bool o48 = r47 > x49;
                        if (o48) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 232, 23);
                        uint32_t t50 = r47;
                        unsigned __int128 n51 = (unsigned __int128)t50;
                        if (n51 >= 32) gm_trap_shift((uint64_t)n51, "u32", gm_srclv3pj5es0f8o, 232, 17);
                        uint32_t t52 = (uint32_t)(t45 >> (int)n51);
                        gm_l5 = t52;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 230, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t53 = gm_l7;
            uint64_t t54 = (uint64_t)((uint64_t)t53 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t54;
        }
    }
gm_lb1:;
    uint32_t t55 = gm_l5;
    uint8_t t56 = (t55 > ((uint32_t)0ULL));
    if (t56) {
        void * t57 = (void *)((uint8_t *)&F.l4);
        uint32_t t58 = gm_l5;
        gm_b0_1 t59 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t57, t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l4), 40);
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
inline __attribute__((aligned(4))) void gm_f_mag_shl_5df643p_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_mag_shl_5df643p F;
    gm_b16_8 gm_l0; /* a */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* limbs */
    uint32_t gm_l3; /* bits */
    uint32_t gm_l5; /* carry */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* x */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_f_list_go2qg0b_s3ehn79((void *)&(*(gm_trqfvmjtt4sij *)gm_out), (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    uint64_t t9 = gm_l1;
    unsigned __int128 n10 = (unsigned __int128)((uint64_t)5ULL);
    if (n10 >= 64) gm_trap_shift((uint64_t)n10, "u64", gm_srclv3pj5es0f8o, 221, 15);
    uint64_t t11 = (uint64_t)(t9 >> (int)n10);
    uint64_t t12 = (uint64_t)t11;
    gm_l2 = t12;
    uint64_t t13 = gm_l1;
    uint64_t t14 = (uint64_t)(t13 & ((uint64_t)31ULL));
    uint32_t t15 = (uint32_t)t14;
    gm_l3 = t15;
    {
        uint64_t t16 = gm_l2;
        gm_trqfvmjtt4sij t17;
        gm_f_zeros_h0vjgnm_s3ehn79((void *)&t17, (void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t17;
    }
    void * t18 = (void *)((uint8_t *)&F.l4);
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
    if (o21) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 224, 15);
    uint64_t t22 = r20;
    gm_b0_1 t23 = gm_f_reserve_8hbo1q9_s3ehn79((void *)NULL, cx, NULL, t18, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t24 = gm_l3;
    uint8_t t25 = ((t24 == ((uint32_t)0ULL)));
    if (t25) {
        void * t26 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t27 = gm_l0;
        gm_b0_1 t28 = gm_f_extend_7hs67uj_s3ehn79((void *)NULL, cx, NULL, t26, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memmove(gm_out, ((uint8_t *)&F.l4), 40);
        goto gm_fdone;
    }
    gm_l5 = ((uint32_t)0ULL);
    gm_b16_8 t29 = gm_l0;
    gm_l6 = t29;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l7;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t35 = gm_l7;
                {
                    {
                        uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)t33) + (uintptr_t)t35 * 4));
                        gm_l8 = t36;
                        void * t37 = (void *)((uint8_t *)&F.l4);
                        uint32_t t38 = gm_l8;
                        uint32_t t39 = gm_l3;
                        unsigned __int128 n40 = (unsigned __int128)t39;
                        if (n40 >= 32) gm_trap_shift((uint64_t)n40, "u32", gm_srclv3pj5es0f8o, 231, 17);
                        uint32_t t41 = (uint32_t)((uint32_t)t38 << (int)n40);
                        uint32_t t42 = gm_l5;
                        uint32_t t43 = (uint32_t)(t41 | t42);
                        gm_b0_1 t44 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t37, t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t45 = gm_l8;
                        uint32_t t46 = gm_l3;
                        uint32_t x49 = ((uint32_t)32ULL);
                        uint32_t r47 = (uint32_t)(x49 - t46); bool o48 = r47 > x49;
                        if (o48) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 232, 23);
                        uint32_t t50 = r47;
                        unsigned __int128 n51 = (unsigned __int128)t50;
                        if (n51 >= 32) gm_trap_shift((uint64_t)n51, "u32", gm_srclv3pj5es0f8o, 232, 17);
                        uint32_t t52 = (uint32_t)(t45 >> (int)n51);
                        gm_l5 = t52;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 230, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t53 = gm_l7;
            uint64_t t54 = (uint64_t)((uint64_t)t53 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t54;
        }
    }
gm_lb1:;
    uint32_t t55 = gm_l5;
    uint8_t t56 = (t55 > ((uint32_t)0ULL));
    if (t56) {
        void * t57 = (void *)((uint8_t *)&F.l4);
        uint32_t t58 = gm_l5;
        gm_b0_1 t59 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t57, t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l4), 40);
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
inline __attribute__((aligned(4))) void gm_f_mag_shl_5df643p_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_mag_shl_5df643p F;
    gm_b16_8 gm_l0; /* a */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* limbs */
    uint32_t gm_l3; /* bits */
    uint32_t gm_l5; /* carry */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* x */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_f_list_go2qg0b_s8bq5vr((void *)&(*(gm_trqfvmjtt4sij *)gm_out), (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    uint64_t t9 = gm_l1;
    unsigned __int128 n10 = (unsigned __int128)((uint64_t)5ULL);
    if (n10 >= 64) gm_trap_shift((uint64_t)n10, "u64", gm_srclv3pj5es0f8o, 221, 15);
    uint64_t t11 = (uint64_t)(t9 >> (int)n10);
    uint64_t t12 = (uint64_t)t11;
    gm_l2 = t12;
    uint64_t t13 = gm_l1;
    uint64_t t14 = (uint64_t)(t13 & ((uint64_t)31ULL));
    uint32_t t15 = (uint32_t)t14;
    gm_l3 = t15;
    {
        uint64_t t16 = gm_l2;
        gm_trqfvmjtt4sij t17;
        gm_f_zeros_h0vjgnm_s8bq5vr((void *)&t17, (void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t17;
    }
    void * t18 = (void *)((uint8_t *)&F.l4);
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
    if (o21) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 224, 15);
    uint64_t t22 = r20;
    gm_b0_1 t23 = gm_f_reserve_8hbo1q9_s8bq5vr((void *)NULL, cx, NULL, t18, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t24 = gm_l3;
    uint8_t t25 = ((t24 == ((uint32_t)0ULL)));
    if (t25) {
        void * t26 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t27 = gm_l0;
        gm_b0_1 t28 = gm_f_extend_7hs67uj_s8bq5vr((void *)NULL, cx, NULL, t26, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memmove(gm_out, ((uint8_t *)&F.l4), 40);
        goto gm_fdone;
    }
    gm_l5 = ((uint32_t)0ULL);
    gm_b16_8 t29 = gm_l0;
    gm_l6 = t29;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l7;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t35 = gm_l7;
                {
                    {
                        uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)t33) + (uintptr_t)t35 * 4));
                        gm_l8 = t36;
                        void * t37 = (void *)((uint8_t *)&F.l4);
                        uint32_t t38 = gm_l8;
                        uint32_t t39 = gm_l3;
                        unsigned __int128 n40 = (unsigned __int128)t39;
                        if (n40 >= 32) gm_trap_shift((uint64_t)n40, "u32", gm_srclv3pj5es0f8o, 231, 17);
                        uint32_t t41 = (uint32_t)((uint32_t)t38 << (int)n40);
                        uint32_t t42 = gm_l5;
                        uint32_t t43 = (uint32_t)(t41 | t42);
                        gm_b0_1 t44 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t37, t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t45 = gm_l8;
                        uint32_t t46 = gm_l3;
                        uint32_t x49 = ((uint32_t)32ULL);
                        uint32_t r47 = (uint32_t)(x49 - t46); bool o48 = r47 > x49;
                        if (o48) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 232, 23);
                        uint32_t t50 = r47;
                        unsigned __int128 n51 = (unsigned __int128)t50;
                        if (n51 >= 32) gm_trap_shift((uint64_t)n51, "u32", gm_srclv3pj5es0f8o, 232, 17);
                        uint32_t t52 = (uint32_t)(t45 >> (int)n51);
                        gm_l5 = t52;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 230, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t53 = gm_l7;
            uint64_t t54 = (uint64_t)((uint64_t)t53 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t54;
        }
    }
gm_lb1:;
    uint32_t t55 = gm_l5;
    uint8_t t56 = (t55 > ((uint32_t)0ULL));
    if (t56) {
        void * t57 = (void *)((uint8_t *)&F.l4);
        uint32_t t58 = gm_l5;
        gm_b0_1 t59 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t57, t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l4), 40);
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
inline __attribute__((aligned(4))) void gm_f_mag_shl_5df643p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_mag_shl_5df643p F;
    gm_b16_8 gm_l0; /* a */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* limbs */
    uint32_t gm_l3; /* bits */
    uint32_t gm_l5; /* carry */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* x */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        gm_f_list_go2qg0b_sso7d0d((void *)&(*(gm_trqfvmjtt4sij *)gm_out), (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    uint64_t t9 = gm_l1;
    unsigned __int128 n10 = (unsigned __int128)((uint64_t)5ULL);
    if (n10 >= 64) gm_trap_shift((uint64_t)n10, "u64", gm_srclv3pj5es0f8o, 221, 15);
    uint64_t t11 = (uint64_t)(t9 >> (int)n10);
    uint64_t t12 = (uint64_t)t11;
    gm_l2 = t12;
    uint64_t t13 = gm_l1;
    uint64_t t14 = (uint64_t)(t13 & ((uint64_t)31ULL));
    uint32_t t15 = (uint32_t)t14;
    gm_l3 = t15;
    {
        uint64_t t16 = gm_l2;
        gm_trqfvmjtt4sij t17;
        gm_f_zeros_h0vjgnm_sso7d0d((void *)&t17, (void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t17;
    }
    void * t18 = (void *)((uint8_t *)&F.l4);
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
    if (o21) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 224, 15);
    uint64_t t22 = r20;
    gm_b0_1 t23 = gm_f_reserve_8hbo1q9_sso7d0d((void *)NULL, cx, NULL, t18, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t24 = gm_l3;
    uint8_t t25 = ((t24 == ((uint32_t)0ULL)));
    if (t25) {
        void * t26 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t27 = gm_l0;
        gm_b0_1 t28 = gm_f_extend_7hs67uj_sso7d0d((void *)NULL, cx, NULL, t26, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memmove(gm_out, ((uint8_t *)&F.l4), 40);
        goto gm_fdone;
    }
    gm_l5 = ((uint32_t)0ULL);
    gm_b16_8 t29 = gm_l0;
    gm_l6 = t29;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l7;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t35 = gm_l7;
                {
                    {
                        uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)t33) + (uintptr_t)t35 * 4));
                        gm_l8 = t36;
                        void * t37 = (void *)((uint8_t *)&F.l4);
                        uint32_t t38 = gm_l8;
                        uint32_t t39 = gm_l3;
                        unsigned __int128 n40 = (unsigned __int128)t39;
                        if (n40 >= 32) gm_trap_shift((uint64_t)n40, "u32", gm_srclv3pj5es0f8o, 231, 17);
                        uint32_t t41 = (uint32_t)((uint32_t)t38 << (int)n40);
                        uint32_t t42 = gm_l5;
                        uint32_t t43 = (uint32_t)(t41 | t42);
                        gm_b0_1 t44 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t37, t43);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t45 = gm_l8;
                        uint32_t t46 = gm_l3;
                        uint32_t x49 = ((uint32_t)32ULL);
                        uint32_t r47 = (uint32_t)(x49 - t46); bool o48 = r47 > x49;
                        if (o48) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 232, 23);
                        uint32_t t50 = r47;
                        unsigned __int128 n51 = (unsigned __int128)t50;
                        if (n51 >= 32) gm_trap_shift((uint64_t)n51, "u32", gm_srclv3pj5es0f8o, 232, 17);
                        uint32_t t52 = (uint32_t)(t45 >> (int)n51);
                        gm_l5 = t52;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 230, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t53 = gm_l7;
            uint64_t t54 = (uint64_t)((uint64_t)t53 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t54;
        }
    }
gm_lb1:;
    uint32_t t55 = gm_l5;
    uint8_t t56 = (t55 > ((uint32_t)0ULL));
    if (t56) {
        void * t57 = (void *)((uint8_t *)&F.l4);
        uint32_t t58 = gm_l5;
        gm_b0_1 t59 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t57, t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l4), 40);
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
__attribute__((aligned(4))) void gm_f_mag_shr_lfje1ah(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_mag_shr_lfje1ah F;
    gm_b16_8 gm_l0; /* a */
    uint64_t gm_l1; /* n */
    uint64_t gm_l3; /* skip */
    uint64_t gm_l4; /* limbs */
    uint32_t gm_l5; /* bits */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint32_t gm_l9; /* x */
    uint32_t gm_l10; /* hi */
    GM_STACK_CHECK(&F, 428u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_go2qg0b((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    uint64_t t8 = gm_l1;
    unsigned __int128 n9 = (unsigned __int128)((uint64_t)5ULL);
    if (n9 >= 64) gm_trap_shift((uint64_t)n9, "u64", gm_srclv3pj5es0f8o, 241, 13);
    uint64_t t10 = (uint64_t)(t8 >> (int)n9);
    gm_l3 = t10;
    uint64_t t11 = gm_l3;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t13 = (uint64_t)t12;
    uint8_t t14 = (t11 >= t13);
    if (t14) {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
        goto gm_fdone;
    }
    uint64_t t15 = gm_l3;
    uint64_t t16 = (uint64_t)t15;
    gm_l4 = t16;
    uint64_t t17 = gm_l1;
    uint64_t t18 = (uint64_t)(t17 & ((uint64_t)31ULL));
    uint32_t t19 = (uint32_t)t18;
    gm_l5 = t19;
    void * t20 = (void *)((uint8_t *)&F.l2);
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t22 = gm_l4;
    uint64_t x25 = t21;
    uint64_t r23 = (uint64_t)(x25 - t22); bool o24 = r23 > x25;
    if (o24) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 245, 15);
    uint64_t t26 = r23;
    gm_b0_1 t27 = gm_f_reserve_8hbo1q9((void *)NULL, cx, NULL, t20, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t28 = gm_l4;
    gm_l7 = t28;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l6 = t29;
    {
        for (;;) {
            uint64_t t30 = gm_l7;
            uint64_t t31 = gm_l6;
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t33 = gm_l7;
                        gm_l8 = t33;
                        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t36 = gm_l8;
                        uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)t34) + (uintptr_t)t36 * 4));
                        gm_l9 = t37;
                        uint32_t t38 = gm_l5;
                        uint8_t t39 = (t38 > ((uint32_t)0ULL));
                        if (t39) {
                            gm_l10 = ((uint32_t)0ULL);
                            uint64_t t40 = gm_l8;
                            uint64_t r41; bool o42 = __builtin_add_overflow(t40, ((uint64_t)1ULL), &r41);
                            if (o42) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 250, 16);
                            uint64_t t43 = r41;
                            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint8_t t45 = (t43 < t44);
                            if (t45) {
                                void * t46 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t48 = gm_l8;
                                uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
                                if (o50) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 250, 39);
                                uint64_t t51 = r49;
                                if ((uintptr_t)t51 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t51, t47, gm_srclv3pj5es0f8o, 250, 37);
                                uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)t46) + (uintptr_t)t51 * 4));
                                gm_l10 = t52;
                            }
                            uint32_t t53 = gm_l9;
                            uint32_t t54 = gm_l5;
                            unsigned __int128 n55 = (unsigned __int128)t54;
                            if (n55 >= 32) gm_trap_shift((uint64_t)n55, "u32", gm_srclv3pj5es0f8o, 251, 18);
                            uint32_t t56 = (uint32_t)(t53 >> (int)n55);
                            uint32_t t57 = gm_l10;
                            uint32_t t58 = gm_l5;
                            uint32_t x61 = ((uint32_t)32ULL);
                            uint32_t r59 = (uint32_t)(x61 - t58); bool o60 = r59 > x61;
                            if (o60) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 251, 40);
                            uint32_t t62 = r59;
                            unsigned __int128 n63 = (unsigned __int128)t62;
                            if (n63 >= 32) gm_trap_shift((uint64_t)n63, "u32", gm_srclv3pj5es0f8o, 251, 32);
                            uint32_t t64 = (uint32_t)((uint32_t)t57 << (int)n63);
                            uint32_t t65 = (uint32_t)(t56 | t64);
                            gm_l9 = t65;
                        }
                        void * t66 = (void *)((uint8_t *)&F.l2);
                        uint32_t t67 = gm_l9;
                        gm_b0_1 t68 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t66, t67);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 246, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t69 = gm_l7;
            uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t70;
        }
    }
gm_lb1:;
    void * t71 = (void *)((uint8_t *)&F.l2);
    gm_f_trim_8rdppmk(t71);
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
__attribute__((aligned(4))) void gm_f_mag_shr_lfje1ah_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_mag_shr_lfje1ah F;
    gm_b16_8 gm_l0; /* a */
    uint64_t gm_l1; /* n */
    uint64_t gm_l3; /* skip */
    uint64_t gm_l4; /* limbs */
    uint32_t gm_l5; /* bits */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint32_t gm_l9; /* x */
    uint32_t gm_l10; /* hi */
    GM_STACK_CHECK(&F, 428u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_go2qg0b_s3ehn79((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    uint64_t t8 = gm_l1;
    unsigned __int128 n9 = (unsigned __int128)((uint64_t)5ULL);
    if (n9 >= 64) gm_trap_shift((uint64_t)n9, "u64", gm_srclv3pj5es0f8o, 241, 13);
    uint64_t t10 = (uint64_t)(t8 >> (int)n9);
    gm_l3 = t10;
    uint64_t t11 = gm_l3;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t13 = (uint64_t)t12;
    uint8_t t14 = (t11 >= t13);
    if (t14) {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
        goto gm_fdone;
    }
    uint64_t t15 = gm_l3;
    uint64_t t16 = (uint64_t)t15;
    gm_l4 = t16;
    uint64_t t17 = gm_l1;
    uint64_t t18 = (uint64_t)(t17 & ((uint64_t)31ULL));
    uint32_t t19 = (uint32_t)t18;
    gm_l5 = t19;
    void * t20 = (void *)((uint8_t *)&F.l2);
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t22 = gm_l4;
    uint64_t x25 = t21;
    uint64_t r23 = (uint64_t)(x25 - t22); bool o24 = r23 > x25;
    if (o24) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 245, 15);
    uint64_t t26 = r23;
    gm_b0_1 t27 = gm_f_reserve_8hbo1q9_s3ehn79((void *)NULL, cx, NULL, t20, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t28 = gm_l4;
    gm_l7 = t28;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l6 = t29;
    {
        for (;;) {
            uint64_t t30 = gm_l7;
            uint64_t t31 = gm_l6;
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t33 = gm_l7;
                        gm_l8 = t33;
                        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t36 = gm_l8;
                        uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)t34) + (uintptr_t)t36 * 4));
                        gm_l9 = t37;
                        uint32_t t38 = gm_l5;
                        uint8_t t39 = (t38 > ((uint32_t)0ULL));
                        if (t39) {
                            gm_l10 = ((uint32_t)0ULL);
                            uint64_t t40 = gm_l8;
                            uint64_t r41; bool o42 = __builtin_add_overflow(t40, ((uint64_t)1ULL), &r41);
                            if (o42) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 250, 16);
                            uint64_t t43 = r41;
                            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint8_t t45 = (t43 < t44);
                            if (t45) {
                                void * t46 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t48 = gm_l8;
                                uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
                                if (o50) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 250, 39);
                                uint64_t t51 = r49;
                                if ((uintptr_t)t51 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t51, t47, gm_srclv3pj5es0f8o, 250, 37);
                                uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)t46) + (uintptr_t)t51 * 4));
                                gm_l10 = t52;
                            }
                            uint32_t t53 = gm_l9;
                            uint32_t t54 = gm_l5;
                            unsigned __int128 n55 = (unsigned __int128)t54;
                            if (n55 >= 32) gm_trap_shift((uint64_t)n55, "u32", gm_srclv3pj5es0f8o, 251, 18);
                            uint32_t t56 = (uint32_t)(t53 >> (int)n55);
                            uint32_t t57 = gm_l10;
                            uint32_t t58 = gm_l5;
                            uint32_t x61 = ((uint32_t)32ULL);
                            uint32_t r59 = (uint32_t)(x61 - t58); bool o60 = r59 > x61;
                            if (o60) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 251, 40);
                            uint32_t t62 = r59;
                            unsigned __int128 n63 = (unsigned __int128)t62;
                            if (n63 >= 32) gm_trap_shift((uint64_t)n63, "u32", gm_srclv3pj5es0f8o, 251, 32);
                            uint32_t t64 = (uint32_t)((uint32_t)t57 << (int)n63);
                            uint32_t t65 = (uint32_t)(t56 | t64);
                            gm_l9 = t65;
                        }
                        void * t66 = (void *)((uint8_t *)&F.l2);
                        uint32_t t67 = gm_l9;
                        gm_b0_1 t68 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t66, t67);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 246, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t69 = gm_l7;
            uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t70;
        }
    }
gm_lb1:;
    void * t71 = (void *)((uint8_t *)&F.l2);
    gm_f_trim_8rdppmk(t71);
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
__attribute__((aligned(4))) void gm_f_mag_shr_lfje1ah_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_mag_shr_lfje1ah F;
    gm_b16_8 gm_l0; /* a */
    uint64_t gm_l1; /* n */
    uint64_t gm_l3; /* skip */
    uint64_t gm_l4; /* limbs */
    uint32_t gm_l5; /* bits */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint32_t gm_l9; /* x */
    uint32_t gm_l10; /* hi */
    GM_STACK_CHECK(&F, 428u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    uint64_t t8 = gm_l1;
    unsigned __int128 n9 = (unsigned __int128)((uint64_t)5ULL);
    if (n9 >= 64) gm_trap_shift((uint64_t)n9, "u64", gm_srclv3pj5es0f8o, 241, 13);
    uint64_t t10 = (uint64_t)(t8 >> (int)n9);
    gm_l3 = t10;
    uint64_t t11 = gm_l3;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t13 = (uint64_t)t12;
    uint8_t t14 = (t11 >= t13);
    if (t14) {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
        goto gm_fdone;
    }
    uint64_t t15 = gm_l3;
    uint64_t t16 = (uint64_t)t15;
    gm_l4 = t16;
    uint64_t t17 = gm_l1;
    uint64_t t18 = (uint64_t)(t17 & ((uint64_t)31ULL));
    uint32_t t19 = (uint32_t)t18;
    gm_l5 = t19;
    void * t20 = (void *)((uint8_t *)&F.l2);
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t22 = gm_l4;
    uint64_t x25 = t21;
    uint64_t r23 = (uint64_t)(x25 - t22); bool o24 = r23 > x25;
    if (o24) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 245, 15);
    uint64_t t26 = r23;
    gm_b0_1 t27 = gm_f_reserve_8hbo1q9_s8bq5vr((void *)NULL, cx, NULL, t20, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t28 = gm_l4;
    gm_l7 = t28;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l6 = t29;
    {
        for (;;) {
            uint64_t t30 = gm_l7;
            uint64_t t31 = gm_l6;
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t33 = gm_l7;
                        gm_l8 = t33;
                        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t36 = gm_l8;
                        uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)t34) + (uintptr_t)t36 * 4));
                        gm_l9 = t37;
                        uint32_t t38 = gm_l5;
                        uint8_t t39 = (t38 > ((uint32_t)0ULL));
                        if (t39) {
                            gm_l10 = ((uint32_t)0ULL);
                            uint64_t t40 = gm_l8;
                            uint64_t r41; bool o42 = __builtin_add_overflow(t40, ((uint64_t)1ULL), &r41);
                            if (o42) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 250, 16);
                            uint64_t t43 = r41;
                            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint8_t t45 = (t43 < t44);
                            if (t45) {
                                void * t46 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t48 = gm_l8;
                                uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
                                if (o50) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 250, 39);
                                uint64_t t51 = r49;
                                if ((uintptr_t)t51 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t51, t47, gm_srclv3pj5es0f8o, 250, 37);
                                uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)t46) + (uintptr_t)t51 * 4));
                                gm_l10 = t52;
                            }
                            uint32_t t53 = gm_l9;
                            uint32_t t54 = gm_l5;
                            unsigned __int128 n55 = (unsigned __int128)t54;
                            if (n55 >= 32) gm_trap_shift((uint64_t)n55, "u32", gm_srclv3pj5es0f8o, 251, 18);
                            uint32_t t56 = (uint32_t)(t53 >> (int)n55);
                            uint32_t t57 = gm_l10;
                            uint32_t t58 = gm_l5;
                            uint32_t x61 = ((uint32_t)32ULL);
                            uint32_t r59 = (uint32_t)(x61 - t58); bool o60 = r59 > x61;
                            if (o60) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 251, 40);
                            uint32_t t62 = r59;
                            unsigned __int128 n63 = (unsigned __int128)t62;
                            if (n63 >= 32) gm_trap_shift((uint64_t)n63, "u32", gm_srclv3pj5es0f8o, 251, 32);
                            uint32_t t64 = (uint32_t)((uint32_t)t57 << (int)n63);
                            uint32_t t65 = (uint32_t)(t56 | t64);
                            gm_l9 = t65;
                        }
                        void * t66 = (void *)((uint8_t *)&F.l2);
                        uint32_t t67 = gm_l9;
                        gm_b0_1 t68 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t66, t67);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 246, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t69 = gm_l7;
            uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t70;
        }
    }
gm_lb1:;
    void * t71 = (void *)((uint8_t *)&F.l2);
    gm_f_trim_8rdppmk(t71);
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
__attribute__((aligned(4))) void gm_f_mag_shr_lfje1ah_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_mag_shr_lfje1ah F;
    gm_b16_8 gm_l0; /* a */
    uint64_t gm_l1; /* n */
    uint64_t gm_l3; /* skip */
    uint64_t gm_l4; /* limbs */
    uint32_t gm_l5; /* bits */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    uint32_t gm_l9; /* x */
    uint32_t gm_l10; /* hi */
    GM_STACK_CHECK(&F, 428u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_go2qg0b_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    uint64_t t8 = gm_l1;
    unsigned __int128 n9 = (unsigned __int128)((uint64_t)5ULL);
    if (n9 >= 64) gm_trap_shift((uint64_t)n9, "u64", gm_srclv3pj5es0f8o, 241, 13);
    uint64_t t10 = (uint64_t)(t8 >> (int)n9);
    gm_l3 = t10;
    uint64_t t11 = gm_l3;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t13 = (uint64_t)t12;
    uint8_t t14 = (t11 >= t13);
    if (t14) {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
        goto gm_fdone;
    }
    uint64_t t15 = gm_l3;
    uint64_t t16 = (uint64_t)t15;
    gm_l4 = t16;
    uint64_t t17 = gm_l1;
    uint64_t t18 = (uint64_t)(t17 & ((uint64_t)31ULL));
    uint32_t t19 = (uint32_t)t18;
    gm_l5 = t19;
    void * t20 = (void *)((uint8_t *)&F.l2);
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t22 = gm_l4;
    uint64_t x25 = t21;
    uint64_t r23 = (uint64_t)(x25 - t22); bool o24 = r23 > x25;
    if (o24) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 245, 15);
    uint64_t t26 = r23;
    gm_b0_1 t27 = gm_f_reserve_8hbo1q9_sso7d0d((void *)NULL, cx, NULL, t20, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t28 = gm_l4;
    gm_l7 = t28;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l6 = t29;
    {
        for (;;) {
            uint64_t t30 = gm_l7;
            uint64_t t31 = gm_l6;
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t33 = gm_l7;
                        gm_l8 = t33;
                        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t36 = gm_l8;
                        uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)t34) + (uintptr_t)t36 * 4));
                        gm_l9 = t37;
                        uint32_t t38 = gm_l5;
                        uint8_t t39 = (t38 > ((uint32_t)0ULL));
                        if (t39) {
                            gm_l10 = ((uint32_t)0ULL);
                            uint64_t t40 = gm_l8;
                            uint64_t r41; bool o42 = __builtin_add_overflow(t40, ((uint64_t)1ULL), &r41);
                            if (o42) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 250, 16);
                            uint64_t t43 = r41;
                            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint8_t t45 = (t43 < t44);
                            if (t45) {
                                void * t46 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t48 = gm_l8;
                                uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
                                if (o50) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 250, 39);
                                uint64_t t51 = r49;
                                if ((uintptr_t)t51 >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)t51, t47, gm_srclv3pj5es0f8o, 250, 37);
                                uint32_t t52 = GM_LD(uint32_t, (((uint8_t *)t46) + (uintptr_t)t51 * 4));
                                gm_l10 = t52;
                            }
                            uint32_t t53 = gm_l9;
                            uint32_t t54 = gm_l5;
                            unsigned __int128 n55 = (unsigned __int128)t54;
                            if (n55 >= 32) gm_trap_shift((uint64_t)n55, "u32", gm_srclv3pj5es0f8o, 251, 18);
                            uint32_t t56 = (uint32_t)(t53 >> (int)n55);
                            uint32_t t57 = gm_l10;
                            uint32_t t58 = gm_l5;
                            uint32_t x61 = ((uint32_t)32ULL);
                            uint32_t r59 = (uint32_t)(x61 - t58); bool o60 = r59 > x61;
                            if (o60) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 251, 40);
                            uint32_t t62 = r59;
                            unsigned __int128 n63 = (unsigned __int128)t62;
                            if (n63 >= 32) gm_trap_shift((uint64_t)n63, "u32", gm_srclv3pj5es0f8o, 251, 32);
                            uint32_t t64 = (uint32_t)((uint32_t)t57 << (int)n63);
                            uint32_t t65 = (uint32_t)(t56 | t64);
                            gm_l9 = t65;
                        }
                        void * t66 = (void *)((uint8_t *)&F.l2);
                        uint32_t t67 = gm_l9;
                        gm_b0_1 t68 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t66, t67);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 246, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t69 = gm_l7;
            uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t70;
        }
    }
gm_lb1:;
    void * t71 = (void *)((uint8_t *)&F.l2);
    gm_f_trim_8rdppmk(t71);
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
inline __attribute__((aligned(4))) void gm_f_mag_sub_ro7ahl7(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_mag_sub_ro7ahl7 F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l3; /* borrow */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    uint64_t gm_l7; /* s */
    uint64_t gm_l8; /* t */
    GM_STACK_CHECK(&F, 366u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_go2qg0b((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    void * t8 = (void *)((uint8_t *)&F.l2);
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b0_1 t10 = gm_f_reserve_8hbo1q9((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = ((uint64_t)0ULL);
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l4 = t11;
    {
        for (;;) {
            uint64_t t12 = gm_l5;
            uint64_t t13 = gm_l4;
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t15 = gm_l5;
                        gm_l6 = t15;
                        gm_l7 = ((uint64_t)0ULL);
                        uint64_t t16 = gm_l6;
                        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint8_t t18 = (t16 < t17);
                        if (t18) {
                            void * t19 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t21 = gm_l6;
                            uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)t19) + (uintptr_t)t21 * 4));
                            uint64_t t23 = (uint64_t)t22;
                            gm_l7 = t23;
                        }
                        void * t24 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t26 = gm_l6;
                        uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)t24) + (uintptr_t)t26 * 4));
                        uint64_t t28 = (uint64_t)t27;
                        uint64_t r29; bool o30 = __builtin_add_overflow(t28, ((uint64_t)4294967296ULL), &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 83, 14);
                        uint64_t t31 = r29;
                        uint64_t t32 = gm_l7;
                        uint64_t x35 = t31;
                        uint64_t r33 = (uint64_t)(x35 - t32); bool o34 = r33 > x35;
                        if (o34) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 83, 14);
                        uint64_t t36 = r33;
                        uint64_t t37 = gm_l3;
                        uint64_t x40 = t36;
                        uint64_t r38 = (uint64_t)(x40 - t37); bool o39 = r38 > x40;
                        if (o39) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 83, 14);
                        uint64_t t41 = r38;
                        gm_l8 = t41;
                        void * t42 = (void *)((uint8_t *)&F.l2);
                        uint64_t t43 = gm_l8;
                        uint32_t t44 = (uint32_t)t43;
                        gm_b0_1 t45 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t42, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t46 = gm_l8;
                        unsigned __int128 n47 = (unsigned __int128)((uint64_t)32ULL);
                        if (n47 >= 64) gm_trap_shift((uint64_t)n47, "u64", gm_srclv3pj5es0f8o, 85, 23);
                        uint64_t t48 = (uint64_t)(t46 >> (int)n47);
                        uint64_t x51 = ((uint64_t)1ULL);
                        uint64_t r49 = (uint64_t)(x51 - t48); bool o50 = r49 > x51;
                        if (o50) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 85, 18);
                        uint64_t t52 = r49;
                        gm_l3 = t52;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 80, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t53 = gm_l5;
            uint64_t t54 = (uint64_t)((uint64_t)t53 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t54;
        }
    }
gm_lb1:;
    void * t55 = (void *)((uint8_t *)&F.l2);
    gm_f_trim_8rdppmk(t55);
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
inline __attribute__((aligned(4))) void gm_f_mag_sub_ro7ahl7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_mag_sub_ro7ahl7 F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l3; /* borrow */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    uint64_t gm_l7; /* s */
    uint64_t gm_l8; /* t */
    GM_STACK_CHECK(&F, 366u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_go2qg0b_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    void * t8 = (void *)((uint8_t *)&F.l2);
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b0_1 t10 = gm_f_reserve_8hbo1q9_sso7d0d((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = ((uint64_t)0ULL);
    gm_l5 = ((uint64_t)0ULL);
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l4 = t11;
    {
        for (;;) {
            uint64_t t12 = gm_l5;
            uint64_t t13 = gm_l4;
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t15 = gm_l5;
                        gm_l6 = t15;
                        gm_l7 = ((uint64_t)0ULL);
                        uint64_t t16 = gm_l6;
                        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint8_t t18 = (t16 < t17);
                        if (t18) {
                            void * t19 = GM_LD(void *, ((uint8_t *)&gm_l1));
                            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                            uint64_t t21 = gm_l6;
                            uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)t19) + (uintptr_t)t21 * 4));
                            uint64_t t23 = (uint64_t)t22;
                            gm_l7 = t23;
                        }
                        void * t24 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t26 = gm_l6;
                        uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)t24) + (uintptr_t)t26 * 4));
                        uint64_t t28 = (uint64_t)t27;
                        uint64_t r29; bool o30 = __builtin_add_overflow(t28, ((uint64_t)4294967296ULL), &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 83, 14);
                        uint64_t t31 = r29;
                        uint64_t t32 = gm_l7;
                        uint64_t x35 = t31;
                        uint64_t r33 = (uint64_t)(x35 - t32); bool o34 = r33 > x35;
                        if (o34) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 83, 14);
                        uint64_t t36 = r33;
                        uint64_t t37 = gm_l3;
                        uint64_t x40 = t36;
                        uint64_t r38 = (uint64_t)(x40 - t37); bool o39 = r38 > x40;
                        if (o39) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 83, 14);
                        uint64_t t41 = r38;
                        gm_l8 = t41;
                        void * t42 = (void *)((uint8_t *)&F.l2);
                        uint64_t t43 = gm_l8;
                        uint32_t t44 = (uint32_t)t43;
                        gm_b0_1 t45 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t42, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t46 = gm_l8;
                        unsigned __int128 n47 = (unsigned __int128)((uint64_t)32ULL);
                        if (n47 >= 64) gm_trap_shift((uint64_t)n47, "u64", gm_srclv3pj5es0f8o, 85, 23);
                        uint64_t t48 = (uint64_t)(t46 >> (int)n47);
                        uint64_t x51 = ((uint64_t)1ULL);
                        uint64_t r49 = (uint64_t)(x51 - t48); bool o50 = r49 > x51;
                        if (o50) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 85, 18);
                        uint64_t t52 = r49;
                        gm_l3 = t52;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 80, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t53 = gm_l5;
            uint64_t t54 = (uint64_t)((uint64_t)t53 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t54;
        }
    }
gm_lb1:;
    void * t55 = (void *)((uint8_t *)&F.l2);
    gm_f_trim_8rdppmk(t55);
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
inline __attribute__((aligned(4))) void gm_f_mag_to_u128_f843dal(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mag_to_u128_f843dal F;
    unsigned __int128 gm_l1; /* r */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 174u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    uint8_t t6 = (t5 > ((uint64_t)4ULL));
    if (t6) {
        memset(&(*(gm_t9p38b040grms *)gm_out), 0, sizeof (*(gm_t9p38b040grms *)gm_out));
        goto gm_fdone;
    }
    gm_l1 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    gm_l2 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l2;
            uint8_t t9 = (t8 > ((uint64_t)0ULL));
            if (!t9) {
                goto gm_lb1;
            }
            {
                uint64_t t10 = gm_l2;
                uint64_t x13 = t10;
                uint64_t r11 = (uint64_t)(x13 - ((uint64_t)1ULL)); bool o12 = r11 > x13;
                if (o12) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 379, 9);
                uint64_t t14 = r11;
                gm_l2 = t14;
                unsigned __int128 t15 = gm_l1;
                unsigned __int128 n16 = (unsigned __int128)((uint64_t)32ULL);
                if (n16 >= 128) gm_trap_shift((uint64_t)n16, "u128", gm_srclv3pj5es0f8o, 380, 14);
                unsigned __int128 t17 = (unsigned __int128)((unsigned __int128)t15 << (int)n16);
                void * t18 = GM_LD(void *, (((uint8_t *)a0) + 8));
                uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
                uint64_t t20 = gm_l2;
                if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srclv3pj5es0f8o, 380, 31);
                uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t18) + (uintptr_t)t20 * 4));
                unsigned __int128 t22 = (unsigned __int128)t21;
                unsigned __int128 t23 = (unsigned __int128)(t17 | t22);
                gm_l1 = t23;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    unsigned __int128 t24 = gm_l1;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_t9p38b040grms *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_t9p38b040grms *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t9p38b040grms *)gm_out) + 20, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_t9p38b040grms *)gm_out) + 24, 0);
    GM_ST(unsigned __int128, ((uint8_t *)&(*(gm_t9p38b040grms *)gm_out)), t24);
    ((uint8_t *)&(*(gm_t9p38b040grms *)gm_out))[16] = 1;
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_t9p38b040grms gm_f_mag_to_u128_f843dal_c(gm_tbci5ospk5nnn a0) { gm_t9p38b040grms gm_r; gm_f_mag_to_u128_f843dal(&gm_r, &a0); return gm_r; }
extern __attribute__((aligned(4))) void gm_f_make_r4pbu77(void *gm_out, uint8_t a0, const void * a1);
__attribute__((aligned(4))) gm_tbci5ospk5nnn gm_f_make_r4pbu77_c(uint8_t a0, gm_trqfvmjtt4sij a1) { gm_tbci5ospk5nnn gm_r; gm_f_make_r4pbu77(&gm_r, a0, &a1); return gm_r; }
extern __attribute__((aligned(4))) void gm_f_mul_nfj5rjv(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_mul_nfj5rjv_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_mul_nfj5rjv_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_mul_nfj5rjv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_neg_agd5c5k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) void gm_f_neg_agd5c5k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_one_08qg1op_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_one_08qg1op_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_parse_fbta82r(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1) {
    struct gm_fr_parse_fbta82r F;
    gm_b16_8 gm_l0; /* text */
    uint32_t gm_l1; /* radix */
    gm_b16_8 gm_l2; /* digits */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint8_t gm_l6; /* c */
    uint32_t gm_l7; /* group */
    uint64_t gm_l8; /* per */
    uint64_t gm_l10; /* start */
    uint64_t gm_l11; /* end */
    uint32_t gm_l12; /* chunk */
    uint32_t gm_l13; /* weight */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    uint64_t gm_l17; /* carry */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    uint64_t gm_l21; /* t */
    GM_STACK_CHECK(&F, 896u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t23 = gm_l0;
    gm_l2 = t23;
    gm_b16_8 t24 = gm_l0;
    uint8_t t25 = 0;
    uint8_t t26 = ((uint8_t)95ULL);
    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t24) + 8)); i++) if (gm_eqjmccqdb90f(((uint8_t *)GM_LD(void *, ((uint8_t *)&t24))) + i * 1, ((uint8_t *)&t26))) { t25 = 1; break; }
    uint8_t t27 = (uint8_t)(t25);
    if (t27) {
        gm_trqfvmjtt4sij t28;
        gm_f_list_uvfu1k1((void *)&t28, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t28;
        gm_b16_8 t29 = gm_l0;
        gm_l4 = t29;
        gm_l5 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t30 = gm_l5;
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t32 = (t30 < t31);
                if (!t32) {
                    goto gm_lb1;
                }
                {
                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t35 = gm_l5;
                    {
                        {
                            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t35 * 1));
                            gm_l6 = t36;
                            uint8_t t37 = gm_l6;
                            uint8_t t38 = (!(t37 == ((uint8_t)95ULL)));
                            if (t38) {
                                void * t39 = (void *)((uint8_t *)&F.l3);
                                uint8_t t40 = gm_l6;
                                gm_b0_1 t41 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t39, t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 641, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t42 = gm_l5;
                uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t43;
            }
        }
gm_lb1:;
        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
        gm_l2 = t45;
    }
    gm_l7 = ((uint32_t)1ULL);
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint32_t t46 = gm_l7;
            uint64_t t47 = (uint64_t)t46;
            uint32_t t48 = gm_l1;
            uint64_t t49 = (uint64_t)t48;
            uint64_t r50; bool o51 = __builtin_mul_overflow(t47, t49, &r50);
            if (o51) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 649, 11);
            uint64_t t52 = r50;
            uint8_t t53 = (t52 <= ((uint64_t)4294967295ULL));
            if (!t53) {
                goto gm_lb6;
            }
            {
                uint32_t t54 = gm_l7;
                uint32_t t55 = gm_l1;
                uint32_t r56; bool o57 = __builtin_mul_overflow(t54, t55, &r56);
                if (o57) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 650, 9);
                uint32_t t58 = r56;
                gm_l7 = t58;
                uint64_t t59 = gm_l8;
                uint64_t r60; bool o61 = __builtin_add_overflow(t59, ((uint64_t)1ULL), &r60);
                if (o61) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 651, 9);
                uint64_t t62 = r60;
                gm_l8 = t62;
            }
gm_lb8:;
        }
    }
gm_lb6:;
    {
        gm_trqfvmjtt4sij t63;
        gm_f_list_go2qg0b((void *)&t63, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t63;
    }
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t64 = gm_l10;
            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t66 = (t64 < t65);
            if (!t66) {
                goto gm_lb9;
            }
            {
                uint64_t t67 = gm_l10;
                uint64_t t68 = gm_l8;
                uint64_t r69; bool o70 = __builtin_add_overflow(t67, t68, &r69);
                if (o70) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 656, 16);
                uint64_t t71 = r69;
                gm_l11 = t71;
                uint64_t t72 = gm_l11;
                uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t74 = (t72 > t73);
                if (t74) {
                    uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    gm_l11 = t75;
                }
                gm_l12 = ((uint32_t)0ULL);
                gm_l13 = ((uint32_t)1ULL);
                uint64_t t76 = gm_l10;
                gm_l15 = t76;
                uint64_t t77 = gm_l11;
                gm_l14 = t77;
                {
                    for (;;) {
                        uint64_t t78 = gm_l15;
                        uint64_t t79 = gm_l14;
                        uint8_t t80 = (t78 < t79);
                        if (!t80) {
                            goto gm_lb12;
                        }
                        {
                            {
                                {
                                    uint64_t t81 = gm_l15;
                                    gm_l16 = t81;
                                    uint32_t t82 = gm_l12;
                                    uint32_t t83 = gm_l1;
                                    uint32_t r84; bool o85 = __builtin_mul_overflow(t82, t83, &r84);
                                    if (o85) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 661, 21);
                                    uint32_t t86 = r84;
                                    void * t87 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t89 = gm_l16;
                                    if ((uintptr_t)t89 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t89, t88, gm_srclv3pj5es0f8o, 661, 49);
                                    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t87) + (uintptr_t)t89 * 1));
                                    uint32_t t91 = gm_f_digit_value_8ogbrqp(t90);
                                    uint32_t r92; bool o93 = __builtin_add_overflow(t86, t91, &r92);
                                    if (o93) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 661, 21);
                                    uint32_t t94 = r92;
                                    gm_l12 = t94;
                                    uint32_t t95 = gm_l13;
                                    uint32_t t96 = gm_l1;
                                    uint32_t r97; bool o98 = __builtin_mul_overflow(t95, t96, &r97);
                                    if (o98) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 662, 13);
                                    uint32_t t99 = r97;
                                    gm_l13 = t99;
                                    goto gm_lb15;
                                }
gm_lb16:;
                                gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 660, 9);
                            }
gm_lb15:;
                        }
gm_lb14:;
                        uint64_t t100 = gm_l15;
                        uint64_t t101 = (uint64_t)((uint64_t)t100 + (uint64_t)((uint64_t)1ULL));
                        gm_l15 = t101;
                    }
                }
gm_lb12:;
                uint32_t t102 = gm_l12;
                uint64_t t103 = (uint64_t)t102;
                gm_l17 = t103;
                gm_l19 = ((uint64_t)0ULL);
                uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                gm_l18 = t104;
                {
                    for (;;) {
                        uint64_t t105 = gm_l19;
                        uint64_t t106 = gm_l18;
                        uint8_t t107 = (t105 < t106);
                        if (!t107) {
                            goto gm_lb17;
                        }
                        {
                            {
                                {
                                    uint64_t t108 = gm_l19;
                                    gm_l20 = t108;
                                    void * t109 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    uint64_t t111 = gm_l20;
                                    if ((uintptr_t)t111 >= (uintptr_t)(t110)) gm_trap_index((uintptr_t)t111, t110, gm_srclv3pj5es0f8o, 667, 22);
                                    uint32_t t112 = GM_LD(uint32_t, (((uint8_t *)t109) + (uintptr_t)t111 * 4));
                                    uint64_t t113 = (uint64_t)t112;
                                    uint32_t t114 = gm_l13;
                                    uint64_t t115 = (uint64_t)t114;
                                    uint64_t r116; bool o117 = __builtin_mul_overflow(t113, t115, &r116);
                                    if (o117) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 667, 18);
                                    uint64_t t118 = r116;
                                    uint64_t t119 = gm_l17;
                                    uint64_t r120; bool o121 = __builtin_add_overflow(t118, t119, &r120);
                                    if (o121) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 667, 18);
                                    uint64_t t122 = r120;
                                    gm_l21 = t122;
                                    void * t123 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    uint64_t t125 = gm_l20;
                                    if ((uintptr_t)t125 >= (uintptr_t)(t124)) gm_trap_index((uintptr_t)t125, t124, gm_srclv3pj5es0f8o, 668, 13);
                                    uint64_t t126 = gm_l21;
                                    uint32_t t127 = (uint32_t)t126;
                                    GM_ST(uint32_t, (((uint8_t *)t123) + (uintptr_t)t125 * 4), t127);
                                    uint64_t t128 = gm_l21;
                                    unsigned __int128 n129 = (unsigned __int128)((uint64_t)32ULL);
                                    if (n129 >= 64) gm_trap_shift((uint64_t)n129, "u64", gm_srclv3pj5es0f8o, 669, 21);
                                    uint64_t t130 = (uint64_t)(t128 >> (int)n129);
                                    gm_l17 = t130;
                                    goto gm_lb20;
                                }
gm_lb21:;
                                gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 666, 9);
                            }
gm_lb20:;
                        }
gm_lb19:;
                        uint64_t t131 = gm_l19;
                        uint64_t t132 = (uint64_t)((uint64_t)t131 + (uint64_t)((uint64_t)1ULL));
                        gm_l19 = t132;
                    }
                }
gm_lb17:;
                uint64_t t133 = gm_l17;
                uint8_t t134 = (t133 > ((uint64_t)0ULL));
                if (t134) {
                    void * t135 = (void *)((uint8_t *)&F.l9);
                    uint64_t t136 = gm_l17;
                    uint32_t t137 = (uint32_t)t136;
                    gm_b0_1 t138 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t135, t137);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t139 = gm_l11;
                gm_l10 = t139;
            }
gm_lb11:;
        }
    }
gm_lb9:;
    {
        gm_trqfvmjtt4sij t140 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l9));
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), ((uint8_t)0), &t140);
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
__attribute__((aligned(4))) void gm_f_parse_fbta82r_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1) {
    struct gm_fr_parse_fbta82r F;
    gm_b16_8 gm_l0; /* text */
    uint32_t gm_l1; /* radix */
    gm_b16_8 gm_l2; /* digits */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint8_t gm_l6; /* c */
    uint32_t gm_l7; /* group */
    uint64_t gm_l8; /* per */
    uint64_t gm_l10; /* start */
    uint64_t gm_l11; /* end */
    uint32_t gm_l12; /* chunk */
    uint32_t gm_l13; /* weight */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    uint64_t gm_l17; /* carry */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    uint64_t gm_l21; /* t */
    GM_STACK_CHECK(&F, 896u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t23 = gm_l0;
    gm_l2 = t23;
    gm_b16_8 t24 = gm_l0;
    uint8_t t25 = 0;
    uint8_t t26 = ((uint8_t)95ULL);
    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t24) + 8)); i++) if (gm_eqjmccqdb90f(((uint8_t *)GM_LD(void *, ((uint8_t *)&t24))) + i * 1, ((uint8_t *)&t26))) { t25 = 1; break; }
    uint8_t t27 = (uint8_t)(t25);
    if (t27) {
        gm_trqfvmjtt4sij t28;
        gm_f_list_uvfu1k1_s3ehn79((void *)&t28, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t28;
        gm_b16_8 t29 = gm_l0;
        gm_l4 = t29;
        gm_l5 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t30 = gm_l5;
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t32 = (t30 < t31);
                if (!t32) {
                    goto gm_lb1;
                }
                {
                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t35 = gm_l5;
                    {
                        {
                            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t35 * 1));
                            gm_l6 = t36;
                            uint8_t t37 = gm_l6;
                            uint8_t t38 = (!(t37 == ((uint8_t)95ULL)));
                            if (t38) {
                                void * t39 = (void *)((uint8_t *)&F.l3);
                                uint8_t t40 = gm_l6;
                                gm_b0_1 t41 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t39, t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 641, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t42 = gm_l5;
                uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t43;
            }
        }
gm_lb1:;
        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
        gm_l2 = t45;
    }
    gm_l7 = ((uint32_t)1ULL);
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint32_t t46 = gm_l7;
            uint64_t t47 = (uint64_t)t46;
            uint32_t t48 = gm_l1;
            uint64_t t49 = (uint64_t)t48;
            uint64_t r50; bool o51 = __builtin_mul_overflow(t47, t49, &r50);
            if (o51) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 649, 11);
            uint64_t t52 = r50;
            uint8_t t53 = (t52 <= ((uint64_t)4294967295ULL));
            if (!t53) {
                goto gm_lb6;
            }
            {
                uint32_t t54 = gm_l7;
                uint32_t t55 = gm_l1;
                uint32_t r56; bool o57 = __builtin_mul_overflow(t54, t55, &r56);
                if (o57) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 650, 9);
                uint32_t t58 = r56;
                gm_l7 = t58;
                uint64_t t59 = gm_l8;
                uint64_t r60; bool o61 = __builtin_add_overflow(t59, ((uint64_t)1ULL), &r60);
                if (o61) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 651, 9);
                uint64_t t62 = r60;
                gm_l8 = t62;
            }
gm_lb8:;
        }
    }
gm_lb6:;
    {
        gm_trqfvmjtt4sij t63;
        gm_f_list_go2qg0b_s3ehn79((void *)&t63, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t63;
    }
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t64 = gm_l10;
            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t66 = (t64 < t65);
            if (!t66) {
                goto gm_lb9;
            }
            {
                uint64_t t67 = gm_l10;
                uint64_t t68 = gm_l8;
                uint64_t r69; bool o70 = __builtin_add_overflow(t67, t68, &r69);
                if (o70) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 656, 16);
                uint64_t t71 = r69;
                gm_l11 = t71;
                uint64_t t72 = gm_l11;
                uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t74 = (t72 > t73);
                if (t74) {
                    uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    gm_l11 = t75;
                }
                gm_l12 = ((uint32_t)0ULL);
                gm_l13 = ((uint32_t)1ULL);
                uint64_t t76 = gm_l10;
                gm_l15 = t76;
                uint64_t t77 = gm_l11;
                gm_l14 = t77;
                {
                    for (;;) {
                        uint64_t t78 = gm_l15;
                        uint64_t t79 = gm_l14;
                        uint8_t t80 = (t78 < t79);
                        if (!t80) {
                            goto gm_lb12;
                        }
                        {
                            {
                                {
                                    uint64_t t81 = gm_l15;
                                    gm_l16 = t81;
                                    uint32_t t82 = gm_l12;
                                    uint32_t t83 = gm_l1;
                                    uint32_t r84; bool o85 = __builtin_mul_overflow(t82, t83, &r84);
                                    if (o85) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 661, 21);
                                    uint32_t t86 = r84;
                                    void * t87 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t89 = gm_l16;
                                    if ((uintptr_t)t89 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t89, t88, gm_srclv3pj5es0f8o, 661, 49);
                                    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t87) + (uintptr_t)t89 * 1));
                                    uint32_t t91 = gm_f_digit_value_8ogbrqp(t90);
                                    uint32_t r92; bool o93 = __builtin_add_overflow(t86, t91, &r92);
                                    if (o93) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 661, 21);
                                    uint32_t t94 = r92;
                                    gm_l12 = t94;
                                    uint32_t t95 = gm_l13;
                                    uint32_t t96 = gm_l1;
                                    uint32_t r97; bool o98 = __builtin_mul_overflow(t95, t96, &r97);
                                    if (o98) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 662, 13);
                                    uint32_t t99 = r97;
                                    gm_l13 = t99;
                                    goto gm_lb15;
                                }
gm_lb16:;
                                gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 660, 9);
                            }
gm_lb15:;
                        }
gm_lb14:;
                        uint64_t t100 = gm_l15;
                        uint64_t t101 = (uint64_t)((uint64_t)t100 + (uint64_t)((uint64_t)1ULL));
                        gm_l15 = t101;
                    }
                }
gm_lb12:;
                uint32_t t102 = gm_l12;
                uint64_t t103 = (uint64_t)t102;
                gm_l17 = t103;
                gm_l19 = ((uint64_t)0ULL);
                uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                gm_l18 = t104;
                {
                    for (;;) {
                        uint64_t t105 = gm_l19;
                        uint64_t t106 = gm_l18;
                        uint8_t t107 = (t105 < t106);
                        if (!t107) {
                            goto gm_lb17;
                        }
                        {
                            {
                                {
                                    uint64_t t108 = gm_l19;
                                    gm_l20 = t108;
                                    void * t109 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    uint64_t t111 = gm_l20;
                                    if ((uintptr_t)t111 >= (uintptr_t)(t110)) gm_trap_index((uintptr_t)t111, t110, gm_srclv3pj5es0f8o, 667, 22);
                                    uint32_t t112 = GM_LD(uint32_t, (((uint8_t *)t109) + (uintptr_t)t111 * 4));
                                    uint64_t t113 = (uint64_t)t112;
                                    uint32_t t114 = gm_l13;
                                    uint64_t t115 = (uint64_t)t114;
                                    uint64_t r116; bool o117 = __builtin_mul_overflow(t113, t115, &r116);
                                    if (o117) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 667, 18);
                                    uint64_t t118 = r116;
                                    uint64_t t119 = gm_l17;
                                    uint64_t r120; bool o121 = __builtin_add_overflow(t118, t119, &r120);
                                    if (o121) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 667, 18);
                                    uint64_t t122 = r120;
                                    gm_l21 = t122;
                                    void * t123 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    uint64_t t125 = gm_l20;
                                    if ((uintptr_t)t125 >= (uintptr_t)(t124)) gm_trap_index((uintptr_t)t125, t124, gm_srclv3pj5es0f8o, 668, 13);
                                    uint64_t t126 = gm_l21;
                                    uint32_t t127 = (uint32_t)t126;
                                    GM_ST(uint32_t, (((uint8_t *)t123) + (uintptr_t)t125 * 4), t127);
                                    uint64_t t128 = gm_l21;
                                    unsigned __int128 n129 = (unsigned __int128)((uint64_t)32ULL);
                                    if (n129 >= 64) gm_trap_shift((uint64_t)n129, "u64", gm_srclv3pj5es0f8o, 669, 21);
                                    uint64_t t130 = (uint64_t)(t128 >> (int)n129);
                                    gm_l17 = t130;
                                    goto gm_lb20;
                                }
gm_lb21:;
                                gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 666, 9);
                            }
gm_lb20:;
                        }
gm_lb19:;
                        uint64_t t131 = gm_l19;
                        uint64_t t132 = (uint64_t)((uint64_t)t131 + (uint64_t)((uint64_t)1ULL));
                        gm_l19 = t132;
                    }
                }
gm_lb17:;
                uint64_t t133 = gm_l17;
                uint8_t t134 = (t133 > ((uint64_t)0ULL));
                if (t134) {
                    void * t135 = (void *)((uint8_t *)&F.l9);
                    uint64_t t136 = gm_l17;
                    uint32_t t137 = (uint32_t)t136;
                    gm_b0_1 t138 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t135, t137);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t139 = gm_l11;
                gm_l10 = t139;
            }
gm_lb11:;
        }
    }
gm_lb9:;
    {
        gm_trqfvmjtt4sij t140 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l9));
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), ((uint8_t)0), &t140);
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
__attribute__((aligned(4))) void gm_f_parse_fbta82r_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1) {
    struct gm_fr_parse_fbta82r F;
    gm_b16_8 gm_l0; /* text */
    uint32_t gm_l1; /* radix */
    gm_b16_8 gm_l2; /* digits */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint8_t gm_l6; /* c */
    uint32_t gm_l7; /* group */
    uint64_t gm_l8; /* per */
    uint64_t gm_l10; /* start */
    uint64_t gm_l11; /* end */
    uint32_t gm_l12; /* chunk */
    uint32_t gm_l13; /* weight */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    uint64_t gm_l17; /* carry */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    uint64_t gm_l21; /* t */
    GM_STACK_CHECK(&F, 896u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t23 = gm_l0;
    gm_l2 = t23;
    gm_b16_8 t24 = gm_l0;
    uint8_t t25 = 0;
    uint8_t t26 = ((uint8_t)95ULL);
    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t24) + 8)); i++) if (gm_eqjmccqdb90f(((uint8_t *)GM_LD(void *, ((uint8_t *)&t24))) + i * 1, ((uint8_t *)&t26))) { t25 = 1; break; }
    uint8_t t27 = (uint8_t)(t25);
    if (t27) {
        gm_trqfvmjtt4sij t28;
        gm_f_list_uvfu1k1_s8bq5vr((void *)&t28, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t28;
        gm_b16_8 t29 = gm_l0;
        gm_l4 = t29;
        gm_l5 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t30 = gm_l5;
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t32 = (t30 < t31);
                if (!t32) {
                    goto gm_lb1;
                }
                {
                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t35 = gm_l5;
                    {
                        {
                            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t35 * 1));
                            gm_l6 = t36;
                            uint8_t t37 = gm_l6;
                            uint8_t t38 = (!(t37 == ((uint8_t)95ULL)));
                            if (t38) {
                                void * t39 = (void *)((uint8_t *)&F.l3);
                                uint8_t t40 = gm_l6;
                                gm_b0_1 t41 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t39, t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 641, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t42 = gm_l5;
                uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t43;
            }
        }
gm_lb1:;
        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
        gm_l2 = t45;
    }
    gm_l7 = ((uint32_t)1ULL);
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint32_t t46 = gm_l7;
            uint64_t t47 = (uint64_t)t46;
            uint32_t t48 = gm_l1;
            uint64_t t49 = (uint64_t)t48;
            uint64_t r50; bool o51 = __builtin_mul_overflow(t47, t49, &r50);
            if (o51) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 649, 11);
            uint64_t t52 = r50;
            uint8_t t53 = (t52 <= ((uint64_t)4294967295ULL));
            if (!t53) {
                goto gm_lb6;
            }
            {
                uint32_t t54 = gm_l7;
                uint32_t t55 = gm_l1;
                uint32_t r56; bool o57 = __builtin_mul_overflow(t54, t55, &r56);
                if (o57) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 650, 9);
                uint32_t t58 = r56;
                gm_l7 = t58;
                uint64_t t59 = gm_l8;
                uint64_t r60; bool o61 = __builtin_add_overflow(t59, ((uint64_t)1ULL), &r60);
                if (o61) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 651, 9);
                uint64_t t62 = r60;
                gm_l8 = t62;
            }
gm_lb8:;
        }
    }
gm_lb6:;
    {
        gm_trqfvmjtt4sij t63;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t63, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t63;
    }
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t64 = gm_l10;
            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t66 = (t64 < t65);
            if (!t66) {
                goto gm_lb9;
            }
            {
                uint64_t t67 = gm_l10;
                uint64_t t68 = gm_l8;
                uint64_t r69; bool o70 = __builtin_add_overflow(t67, t68, &r69);
                if (o70) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 656, 16);
                uint64_t t71 = r69;
                gm_l11 = t71;
                uint64_t t72 = gm_l11;
                uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t74 = (t72 > t73);
                if (t74) {
                    uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    gm_l11 = t75;
                }
                gm_l12 = ((uint32_t)0ULL);
                gm_l13 = ((uint32_t)1ULL);
                uint64_t t76 = gm_l10;
                gm_l15 = t76;
                uint64_t t77 = gm_l11;
                gm_l14 = t77;
                {
                    for (;;) {
                        uint64_t t78 = gm_l15;
                        uint64_t t79 = gm_l14;
                        uint8_t t80 = (t78 < t79);
                        if (!t80) {
                            goto gm_lb12;
                        }
                        {
                            {
                                {
                                    uint64_t t81 = gm_l15;
                                    gm_l16 = t81;
                                    uint32_t t82 = gm_l12;
                                    uint32_t t83 = gm_l1;
                                    uint32_t r84; bool o85 = __builtin_mul_overflow(t82, t83, &r84);
                                    if (o85) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 661, 21);
                                    uint32_t t86 = r84;
                                    void * t87 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t89 = gm_l16;
                                    if ((uintptr_t)t89 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t89, t88, gm_srclv3pj5es0f8o, 661, 49);
                                    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t87) + (uintptr_t)t89 * 1));
                                    uint32_t t91 = gm_f_digit_value_8ogbrqp(t90);
                                    uint32_t r92; bool o93 = __builtin_add_overflow(t86, t91, &r92);
                                    if (o93) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 661, 21);
                                    uint32_t t94 = r92;
                                    gm_l12 = t94;
                                    uint32_t t95 = gm_l13;
                                    uint32_t t96 = gm_l1;
                                    uint32_t r97; bool o98 = __builtin_mul_overflow(t95, t96, &r97);
                                    if (o98) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 662, 13);
                                    uint32_t t99 = r97;
                                    gm_l13 = t99;
                                    goto gm_lb15;
                                }
gm_lb16:;
                                gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 660, 9);
                            }
gm_lb15:;
                        }
gm_lb14:;
                        uint64_t t100 = gm_l15;
                        uint64_t t101 = (uint64_t)((uint64_t)t100 + (uint64_t)((uint64_t)1ULL));
                        gm_l15 = t101;
                    }
                }
gm_lb12:;
                uint32_t t102 = gm_l12;
                uint64_t t103 = (uint64_t)t102;
                gm_l17 = t103;
                gm_l19 = ((uint64_t)0ULL);
                uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                gm_l18 = t104;
                {
                    for (;;) {
                        uint64_t t105 = gm_l19;
                        uint64_t t106 = gm_l18;
                        uint8_t t107 = (t105 < t106);
                        if (!t107) {
                            goto gm_lb17;
                        }
                        {
                            {
                                {
                                    uint64_t t108 = gm_l19;
                                    gm_l20 = t108;
                                    void * t109 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    uint64_t t111 = gm_l20;
                                    if ((uintptr_t)t111 >= (uintptr_t)(t110)) gm_trap_index((uintptr_t)t111, t110, gm_srclv3pj5es0f8o, 667, 22);
                                    uint32_t t112 = GM_LD(uint32_t, (((uint8_t *)t109) + (uintptr_t)t111 * 4));
                                    uint64_t t113 = (uint64_t)t112;
                                    uint32_t t114 = gm_l13;
                                    uint64_t t115 = (uint64_t)t114;
                                    uint64_t r116; bool o117 = __builtin_mul_overflow(t113, t115, &r116);
                                    if (o117) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 667, 18);
                                    uint64_t t118 = r116;
                                    uint64_t t119 = gm_l17;
                                    uint64_t r120; bool o121 = __builtin_add_overflow(t118, t119, &r120);
                                    if (o121) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 667, 18);
                                    uint64_t t122 = r120;
                                    gm_l21 = t122;
                                    void * t123 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    uint64_t t125 = gm_l20;
                                    if ((uintptr_t)t125 >= (uintptr_t)(t124)) gm_trap_index((uintptr_t)t125, t124, gm_srclv3pj5es0f8o, 668, 13);
                                    uint64_t t126 = gm_l21;
                                    uint32_t t127 = (uint32_t)t126;
                                    GM_ST(uint32_t, (((uint8_t *)t123) + (uintptr_t)t125 * 4), t127);
                                    uint64_t t128 = gm_l21;
                                    unsigned __int128 n129 = (unsigned __int128)((uint64_t)32ULL);
                                    if (n129 >= 64) gm_trap_shift((uint64_t)n129, "u64", gm_srclv3pj5es0f8o, 669, 21);
                                    uint64_t t130 = (uint64_t)(t128 >> (int)n129);
                                    gm_l17 = t130;
                                    goto gm_lb20;
                                }
gm_lb21:;
                                gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 666, 9);
                            }
gm_lb20:;
                        }
gm_lb19:;
                        uint64_t t131 = gm_l19;
                        uint64_t t132 = (uint64_t)((uint64_t)t131 + (uint64_t)((uint64_t)1ULL));
                        gm_l19 = t132;
                    }
                }
gm_lb17:;
                uint64_t t133 = gm_l17;
                uint8_t t134 = (t133 > ((uint64_t)0ULL));
                if (t134) {
                    void * t135 = (void *)((uint8_t *)&F.l9);
                    uint64_t t136 = gm_l17;
                    uint32_t t137 = (uint32_t)t136;
                    gm_b0_1 t138 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t135, t137);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t139 = gm_l11;
                gm_l10 = t139;
            }
gm_lb11:;
        }
    }
gm_lb9:;
    {
        gm_trqfvmjtt4sij t140 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l9));
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), ((uint8_t)0), &t140);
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
__attribute__((aligned(4))) void gm_f_parse_fbta82r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1) {
    struct gm_fr_parse_fbta82r F;
    gm_b16_8 gm_l0; /* text */
    uint32_t gm_l1; /* radix */
    gm_b16_8 gm_l2; /* digits */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint8_t gm_l6; /* c */
    uint32_t gm_l7; /* group */
    uint64_t gm_l8; /* per */
    uint64_t gm_l10; /* start */
    uint64_t gm_l11; /* end */
    uint32_t gm_l12; /* chunk */
    uint32_t gm_l13; /* weight */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    uint64_t gm_l17; /* carry */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* i */
    uint64_t gm_l21; /* t */
    GM_STACK_CHECK(&F, 896u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t23 = gm_l0;
    gm_l2 = t23;
    gm_b16_8 t24 = gm_l0;
    uint8_t t25 = 0;
    uint8_t t26 = ((uint8_t)95ULL);
    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t24) + 8)); i++) if (gm_eqjmccqdb90f(((uint8_t *)GM_LD(void *, ((uint8_t *)&t24))) + i * 1, ((uint8_t *)&t26))) { t25 = 1; break; }
    uint8_t t27 = (uint8_t)(t25);
    if (t27) {
        gm_trqfvmjtt4sij t28;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t28, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t28;
        gm_b16_8 t29 = gm_l0;
        gm_l4 = t29;
        gm_l5 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t30 = gm_l5;
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t32 = (t30 < t31);
                if (!t32) {
                    goto gm_lb1;
                }
                {
                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t35 = gm_l5;
                    {
                        {
                            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t35 * 1));
                            gm_l6 = t36;
                            uint8_t t37 = gm_l6;
                            uint8_t t38 = (!(t37 == ((uint8_t)95ULL)));
                            if (t38) {
                                void * t39 = (void *)((uint8_t *)&F.l3);
                                uint8_t t40 = gm_l6;
                                gm_b0_1 t41 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t39, t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 641, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t42 = gm_l5;
                uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t43;
            }
        }
gm_lb1:;
        gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
        gm_l2 = t45;
    }
    gm_l7 = ((uint32_t)1ULL);
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint32_t t46 = gm_l7;
            uint64_t t47 = (uint64_t)t46;
            uint32_t t48 = gm_l1;
            uint64_t t49 = (uint64_t)t48;
            uint64_t r50; bool o51 = __builtin_mul_overflow(t47, t49, &r50);
            if (o51) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 649, 11);
            uint64_t t52 = r50;
            uint8_t t53 = (t52 <= ((uint64_t)4294967295ULL));
            if (!t53) {
                goto gm_lb6;
            }
            {
                uint32_t t54 = gm_l7;
                uint32_t t55 = gm_l1;
                uint32_t r56; bool o57 = __builtin_mul_overflow(t54, t55, &r56);
                if (o57) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 650, 9);
                uint32_t t58 = r56;
                gm_l7 = t58;
                uint64_t t59 = gm_l8;
                uint64_t r60; bool o61 = __builtin_add_overflow(t59, ((uint64_t)1ULL), &r60);
                if (o61) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 651, 9);
                uint64_t t62 = r60;
                gm_l8 = t62;
            }
gm_lb8:;
        }
    }
gm_lb6:;
    {
        gm_trqfvmjtt4sij t63;
        gm_f_list_go2qg0b_sso7d0d((void *)&t63, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t63;
    }
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t64 = gm_l10;
            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t66 = (t64 < t65);
            if (!t66) {
                goto gm_lb9;
            }
            {
                uint64_t t67 = gm_l10;
                uint64_t t68 = gm_l8;
                uint64_t r69; bool o70 = __builtin_add_overflow(t67, t68, &r69);
                if (o70) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 656, 16);
                uint64_t t71 = r69;
                gm_l11 = t71;
                uint64_t t72 = gm_l11;
                uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t74 = (t72 > t73);
                if (t74) {
                    uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    gm_l11 = t75;
                }
                gm_l12 = ((uint32_t)0ULL);
                gm_l13 = ((uint32_t)1ULL);
                uint64_t t76 = gm_l10;
                gm_l15 = t76;
                uint64_t t77 = gm_l11;
                gm_l14 = t77;
                {
                    for (;;) {
                        uint64_t t78 = gm_l15;
                        uint64_t t79 = gm_l14;
                        uint8_t t80 = (t78 < t79);
                        if (!t80) {
                            goto gm_lb12;
                        }
                        {
                            {
                                {
                                    uint64_t t81 = gm_l15;
                                    gm_l16 = t81;
                                    uint32_t t82 = gm_l12;
                                    uint32_t t83 = gm_l1;
                                    uint32_t r84; bool o85 = __builtin_mul_overflow(t82, t83, &r84);
                                    if (o85) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 661, 21);
                                    uint32_t t86 = r84;
                                    void * t87 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                    uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                    uint64_t t89 = gm_l16;
                                    if ((uintptr_t)t89 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t89, t88, gm_srclv3pj5es0f8o, 661, 49);
                                    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t87) + (uintptr_t)t89 * 1));
                                    uint32_t t91 = gm_f_digit_value_8ogbrqp(t90);
                                    uint32_t r92; bool o93 = __builtin_add_overflow(t86, t91, &r92);
                                    if (o93) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 661, 21);
                                    uint32_t t94 = r92;
                                    gm_l12 = t94;
                                    uint32_t t95 = gm_l13;
                                    uint32_t t96 = gm_l1;
                                    uint32_t r97; bool o98 = __builtin_mul_overflow(t95, t96, &r97);
                                    if (o98) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 662, 13);
                                    uint32_t t99 = r97;
                                    gm_l13 = t99;
                                    goto gm_lb15;
                                }
gm_lb16:;
                                gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 660, 9);
                            }
gm_lb15:;
                        }
gm_lb14:;
                        uint64_t t100 = gm_l15;
                        uint64_t t101 = (uint64_t)((uint64_t)t100 + (uint64_t)((uint64_t)1ULL));
                        gm_l15 = t101;
                    }
                }
gm_lb12:;
                uint32_t t102 = gm_l12;
                uint64_t t103 = (uint64_t)t102;
                gm_l17 = t103;
                gm_l19 = ((uint64_t)0ULL);
                uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                gm_l18 = t104;
                {
                    for (;;) {
                        uint64_t t105 = gm_l19;
                        uint64_t t106 = gm_l18;
                        uint8_t t107 = (t105 < t106);
                        if (!t107) {
                            goto gm_lb17;
                        }
                        {
                            {
                                {
                                    uint64_t t108 = gm_l19;
                                    gm_l20 = t108;
                                    void * t109 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    uint64_t t111 = gm_l20;
                                    if ((uintptr_t)t111 >= (uintptr_t)(t110)) gm_trap_index((uintptr_t)t111, t110, gm_srclv3pj5es0f8o, 667, 22);
                                    uint32_t t112 = GM_LD(uint32_t, (((uint8_t *)t109) + (uintptr_t)t111 * 4));
                                    uint64_t t113 = (uint64_t)t112;
                                    uint32_t t114 = gm_l13;
                                    uint64_t t115 = (uint64_t)t114;
                                    uint64_t r116; bool o117 = __builtin_mul_overflow(t113, t115, &r116);
                                    if (o117) gm_trap("integer overflow in `*`", gm_srclv3pj5es0f8o, 667, 18);
                                    uint64_t t118 = r116;
                                    uint64_t t119 = gm_l17;
                                    uint64_t r120; bool o121 = __builtin_add_overflow(t118, t119, &r120);
                                    if (o121) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 667, 18);
                                    uint64_t t122 = r120;
                                    gm_l21 = t122;
                                    void * t123 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    uint64_t t125 = gm_l20;
                                    if ((uintptr_t)t125 >= (uintptr_t)(t124)) gm_trap_index((uintptr_t)t125, t124, gm_srclv3pj5es0f8o, 668, 13);
                                    uint64_t t126 = gm_l21;
                                    uint32_t t127 = (uint32_t)t126;
                                    GM_ST(uint32_t, (((uint8_t *)t123) + (uintptr_t)t125 * 4), t127);
                                    uint64_t t128 = gm_l21;
                                    unsigned __int128 n129 = (unsigned __int128)((uint64_t)32ULL);
                                    if (n129 >= 64) gm_trap_shift((uint64_t)n129, "u64", gm_srclv3pj5es0f8o, 669, 21);
                                    uint64_t t130 = (uint64_t)(t128 >> (int)n129);
                                    gm_l17 = t130;
                                    goto gm_lb20;
                                }
gm_lb21:;
                                gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 666, 9);
                            }
gm_lb20:;
                        }
gm_lb19:;
                        uint64_t t131 = gm_l19;
                        uint64_t t132 = (uint64_t)((uint64_t)t131 + (uint64_t)((uint64_t)1ULL));
                        gm_l19 = t132;
                    }
                }
gm_lb17:;
                uint64_t t133 = gm_l17;
                uint8_t t134 = (t133 > ((uint64_t)0ULL));
                if (t134) {
                    void * t135 = (void *)((uint8_t *)&F.l9);
                    uint64_t t136 = gm_l17;
                    uint32_t t137 = (uint32_t)t136;
                    gm_b0_1 t138 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t135, t137);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t139 = gm_l11;
                gm_l10 = t139;
            }
gm_lb11:;
        }
    }
gm_lb9:;
    {
        gm_trqfvmjtt4sij t140 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l9));
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), ((uint8_t)0), &t140);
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
inline __attribute__((aligned(4))) void gm_f_pow_mhlb5fr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1) {
    struct gm_fr_pow_mhlb5fr F;
    uint32_t gm_l1; /* exp */
    uint32_t gm_l4; /* e */
    GM_STACK_CHECK(&F, 231u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    {
        gm_f_one_08qg1op((void *)&F.l2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)a0), 48);
    }
    uint32_t t5 = gm_l1;
    gm_l4 = t5;
    {
        for (;;) {
            uint32_t t6 = gm_l4;
            uint8_t t7 = (t6 > ((uint32_t)0ULL));
            if (!t7) {
                goto gm_lb1;
            }
            {
                uint32_t t8 = gm_l4;
                uint32_t t9 = (uint32_t)(t8 & ((uint32_t)1ULL));
                uint8_t t10 = ((t9 == ((uint32_t)1ULL)));
                if (t10) {
                    gm_tbci5ospk5nnn t11 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l2));
                    gm_tbci5ospk5nnn t12 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l3));
                    gm_f_mul_nfj5rjv((void *)&F.l2, (void *)NULL, cx, NULL, &t11, &t12);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint32_t t13 = gm_l4;
                unsigned __int128 n14 = (unsigned __int128)((uint64_t)1ULL);
                if (n14 >= 32) gm_trap_shift((uint64_t)n14, "u32", gm_srclv3pj5es0f8o, 503, 9);
                uint32_t t15 = (uint32_t)(t13 >> (int)n14);
                gm_l4 = t15;
                uint32_t t16 = gm_l4;
                uint8_t t17 = (t16 > ((uint32_t)0ULL));
                if (t17) {
                    gm_tbci5ospk5nnn t18 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l3));
                    gm_tbci5ospk5nnn t19 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l3));
                    gm_f_mul_nfj5rjv((void *)&F.l3, (void *)NULL, cx, NULL, &t18, &t19);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_pow_mhlb5fr_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1) {
    struct gm_fr_pow_mhlb5fr F;
    uint32_t gm_l1; /* exp */
    uint32_t gm_l4; /* e */
    GM_STACK_CHECK(&F, 231u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    {
        gm_f_one_08qg1op_s3ehn79((void *)&F.l2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)a0), 48);
    }
    uint32_t t5 = gm_l1;
    gm_l4 = t5;
    {
        for (;;) {
            uint32_t t6 = gm_l4;
            uint8_t t7 = (t6 > ((uint32_t)0ULL));
            if (!t7) {
                goto gm_lb1;
            }
            {
                uint32_t t8 = gm_l4;
                uint32_t t9 = (uint32_t)(t8 & ((uint32_t)1ULL));
                uint8_t t10 = ((t9 == ((uint32_t)1ULL)));
                if (t10) {
                    gm_tbci5ospk5nnn t11 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l2));
                    gm_tbci5ospk5nnn t12 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l3));
                    gm_f_mul_nfj5rjv_s3ehn79((void *)&F.l2, (void *)NULL, cx, NULL, &t11, &t12);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint32_t t13 = gm_l4;
                unsigned __int128 n14 = (unsigned __int128)((uint64_t)1ULL);
                if (n14 >= 32) gm_trap_shift((uint64_t)n14, "u32", gm_srclv3pj5es0f8o, 503, 9);
                uint32_t t15 = (uint32_t)(t13 >> (int)n14);
                gm_l4 = t15;
                uint32_t t16 = gm_l4;
                uint8_t t17 = (t16 > ((uint32_t)0ULL));
                if (t17) {
                    gm_tbci5ospk5nnn t18 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l3));
                    gm_tbci5ospk5nnn t19 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l3));
                    gm_f_mul_nfj5rjv_s3ehn79((void *)&F.l3, (void *)NULL, cx, NULL, &t18, &t19);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_pow_mhlb5fr_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1) {
    struct gm_fr_pow_mhlb5fr F;
    uint32_t gm_l1; /* exp */
    uint32_t gm_l4; /* e */
    GM_STACK_CHECK(&F, 231u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    {
        gm_f_one_08qg1op_s8bq5vr((void *)&F.l2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)a0), 48);
    }
    uint32_t t5 = gm_l1;
    gm_l4 = t5;
    {
        for (;;) {
            uint32_t t6 = gm_l4;
            uint8_t t7 = (t6 > ((uint32_t)0ULL));
            if (!t7) {
                goto gm_lb1;
            }
            {
                uint32_t t8 = gm_l4;
                uint32_t t9 = (uint32_t)(t8 & ((uint32_t)1ULL));
                uint8_t t10 = ((t9 == ((uint32_t)1ULL)));
                if (t10) {
                    gm_tbci5ospk5nnn t11 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l2));
                    gm_tbci5ospk5nnn t12 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l3));
                    gm_f_mul_nfj5rjv_s8bq5vr((void *)&F.l2, (void *)NULL, cx, NULL, &t11, &t12);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint32_t t13 = gm_l4;
                unsigned __int128 n14 = (unsigned __int128)((uint64_t)1ULL);
                if (n14 >= 32) gm_trap_shift((uint64_t)n14, "u32", gm_srclv3pj5es0f8o, 503, 9);
                uint32_t t15 = (uint32_t)(t13 >> (int)n14);
                gm_l4 = t15;
                uint32_t t16 = gm_l4;
                uint8_t t17 = (t16 > ((uint32_t)0ULL));
                if (t17) {
                    gm_tbci5ospk5nnn t18 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l3));
                    gm_tbci5ospk5nnn t19 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l3));
                    gm_f_mul_nfj5rjv_s8bq5vr((void *)&F.l3, (void *)NULL, cx, NULL, &t18, &t19);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_pow_mhlb5fr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1) {
    struct gm_fr_pow_mhlb5fr F;
    uint32_t gm_l1; /* exp */
    uint32_t gm_l4; /* e */
    GM_STACK_CHECK(&F, 231u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    {
        gm_f_one_08qg1op_sso7d0d((void *)&F.l2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)a0), 48);
    }
    uint32_t t5 = gm_l1;
    gm_l4 = t5;
    {
        for (;;) {
            uint32_t t6 = gm_l4;
            uint8_t t7 = (t6 > ((uint32_t)0ULL));
            if (!t7) {
                goto gm_lb1;
            }
            {
                uint32_t t8 = gm_l4;
                uint32_t t9 = (uint32_t)(t8 & ((uint32_t)1ULL));
                uint8_t t10 = ((t9 == ((uint32_t)1ULL)));
                if (t10) {
                    gm_tbci5ospk5nnn t11 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l2));
                    gm_tbci5ospk5nnn t12 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l3));
                    gm_f_mul_nfj5rjv_sso7d0d((void *)&F.l2, (void *)NULL, cx, NULL, &t11, &t12);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint32_t t13 = gm_l4;
                unsigned __int128 n14 = (unsigned __int128)((uint64_t)1ULL);
                if (n14 >= 32) gm_trap_shift((uint64_t)n14, "u32", gm_srclv3pj5es0f8o, 503, 9);
                uint32_t t15 = (uint32_t)(t13 >> (int)n14);
                gm_l4 = t15;
                uint32_t t16 = gm_l4;
                uint8_t t17 = (t16 > ((uint32_t)0ULL));
                if (t17) {
                    gm_tbci5ospk5nnn t18 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l3));
                    gm_tbci5ospk5nnn t19 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l3));
                    gm_f_mul_nfj5rjv_sso7d0d((void *)&F.l3, (void *)NULL, cx, NULL, &t18, &t19);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
extern __attribute__((aligned(4))) void gm_f_rem_ib4l1vl(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_rem_ib4l1vl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_shl_qqecl81(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
extern __attribute__((aligned(4))) void gm_f_shl_qqecl81_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
extern __attribute__((aligned(4))) void gm_f_shl_qqecl81_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
extern __attribute__((aligned(4))) void gm_f_shl_qqecl81_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_shl_small_pijgvpq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1, uint8_t a2) {
    struct gm_fr_shl_small_pijgvpq F;
    gm_b16_8 gm_l0; /* a */
    uint32_t gm_l1; /* s */
    uint8_t gm_l2; /* extra */
    uint32_t gm_l4; /* carry */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* x */
    GM_STACK_CHECK(&F, 306u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_go2qg0b((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t7;
    }
    void * t8 = (void *)((uint8_t *)&F.l3);
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r10; bool o11 = __builtin_add_overflow(t9, ((uint64_t)1ULL), &r10);
    if (o11) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 127, 15);
    uint64_t t12 = r10;
    gm_b0_1 t13 = gm_f_reserve_8hbo1q9((void *)NULL, cx, NULL, t8, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t14 = gm_l1;
    uint8_t t15 = ((t14 == ((uint32_t)0ULL)));
    if (t15) {
        void * t16 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t17 = gm_l0;
        gm_b0_1 t18 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t19 = gm_l2;
        if (t19) {
            void * t20 = (void *)((uint8_t *)&F.l3);
            gm_b0_1 t21 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t20, ((uint32_t)0ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        memmove(gm_out, ((uint8_t *)&F.l3), 40);
        goto gm_fdone;
    }
    gm_l4 = ((uint32_t)0ULL);
    gm_b16_8 t22 = gm_l0;
    gm_l5 = t22;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t23 = gm_l6;
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t28 = gm_l6;
                {
                    {
                        uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)t26) + (uintptr_t)t28 * 4));
                        gm_l7 = t29;
                        void * t30 = (void *)((uint8_t *)&F.l3);
                        uint32_t t31 = gm_l7;
                        uint32_t t32 = gm_l1;
                        unsigned __int128 n33 = (unsigned __int128)t32;
                        if (n33 >= 32) gm_trap_shift((uint64_t)n33, "u32", gm_srclv3pj5es0f8o, 135, 17);
                        uint32_t t34 = (uint32_t)((uint32_t)t31 << (int)n33);
                        uint32_t t35 = gm_l4;
                        uint32_t t36 = (uint32_t)(t34 | t35);
                        gm_b0_1 t37 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t30, t36);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t38 = gm_l7;
                        uint32_t t39 = gm_l1;
                        uint32_t x42 = ((uint32_t)32ULL);
                        uint32_t r40 = (uint32_t)(x42 - t39); bool o41 = r40 > x42;
                        if (o41) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 136, 23);
                        uint32_t t43 = r40;
                        unsigned __int128 n44 = (unsigned __int128)t43;
                        if (n44 >= 32) gm_trap_shift((uint64_t)n44, "u32", gm_srclv3pj5es0f8o, 136, 17);
                        uint32_t t45 = (uint32_t)(t38 >> (int)n44);
                        gm_l4 = t45;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 134, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t46 = gm_l6;
            uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t47;
        }
    }
gm_lb1:;
    uint8_t t48 = gm_l2;
    if (t48) {
        void * t49 = (void *)((uint8_t *)&F.l3);
        uint32_t t50 = gm_l4;
        gm_b0_1 t51 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t49, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        uint32_t t52 = gm_l4;
        uint8_t t53 = (t52 > ((uint32_t)0ULL));
        if (t53) {
            void * t54 = (void *)((uint8_t *)&F.l3);
            uint32_t t55 = gm_l4;
            gm_b0_1 t56 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t54, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l3), 40);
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
inline __attribute__((aligned(4))) void gm_f_shl_small_pijgvpq_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1, uint8_t a2) {
    struct gm_fr_shl_small_pijgvpq F;
    gm_b16_8 gm_l0; /* a */
    uint32_t gm_l1; /* s */
    uint8_t gm_l2; /* extra */
    uint32_t gm_l4; /* carry */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* x */
    GM_STACK_CHECK(&F, 306u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_go2qg0b_s3ehn79((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t7;
    }
    void * t8 = (void *)((uint8_t *)&F.l3);
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r10; bool o11 = __builtin_add_overflow(t9, ((uint64_t)1ULL), &r10);
    if (o11) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 127, 15);
    uint64_t t12 = r10;
    gm_b0_1 t13 = gm_f_reserve_8hbo1q9_s3ehn79((void *)NULL, cx, NULL, t8, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t14 = gm_l1;
    uint8_t t15 = ((t14 == ((uint32_t)0ULL)));
    if (t15) {
        void * t16 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t17 = gm_l0;
        gm_b0_1 t18 = gm_f_extend_7hs67uj_s3ehn79((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t19 = gm_l2;
        if (t19) {
            void * t20 = (void *)((uint8_t *)&F.l3);
            gm_b0_1 t21 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t20, ((uint32_t)0ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        memmove(gm_out, ((uint8_t *)&F.l3), 40);
        goto gm_fdone;
    }
    gm_l4 = ((uint32_t)0ULL);
    gm_b16_8 t22 = gm_l0;
    gm_l5 = t22;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t23 = gm_l6;
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t28 = gm_l6;
                {
                    {
                        uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)t26) + (uintptr_t)t28 * 4));
                        gm_l7 = t29;
                        void * t30 = (void *)((uint8_t *)&F.l3);
                        uint32_t t31 = gm_l7;
                        uint32_t t32 = gm_l1;
                        unsigned __int128 n33 = (unsigned __int128)t32;
                        if (n33 >= 32) gm_trap_shift((uint64_t)n33, "u32", gm_srclv3pj5es0f8o, 135, 17);
                        uint32_t t34 = (uint32_t)((uint32_t)t31 << (int)n33);
                        uint32_t t35 = gm_l4;
                        uint32_t t36 = (uint32_t)(t34 | t35);
                        gm_b0_1 t37 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t30, t36);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t38 = gm_l7;
                        uint32_t t39 = gm_l1;
                        uint32_t x42 = ((uint32_t)32ULL);
                        uint32_t r40 = (uint32_t)(x42 - t39); bool o41 = r40 > x42;
                        if (o41) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 136, 23);
                        uint32_t t43 = r40;
                        unsigned __int128 n44 = (unsigned __int128)t43;
                        if (n44 >= 32) gm_trap_shift((uint64_t)n44, "u32", gm_srclv3pj5es0f8o, 136, 17);
                        uint32_t t45 = (uint32_t)(t38 >> (int)n44);
                        gm_l4 = t45;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 134, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t46 = gm_l6;
            uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t47;
        }
    }
gm_lb1:;
    uint8_t t48 = gm_l2;
    if (t48) {
        void * t49 = (void *)((uint8_t *)&F.l3);
        uint32_t t50 = gm_l4;
        gm_b0_1 t51 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t49, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        uint32_t t52 = gm_l4;
        uint8_t t53 = (t52 > ((uint32_t)0ULL));
        if (t53) {
            void * t54 = (void *)((uint8_t *)&F.l3);
            uint32_t t55 = gm_l4;
            gm_b0_1 t56 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t54, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l3), 40);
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
inline __attribute__((aligned(4))) void gm_f_shl_small_pijgvpq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1, uint8_t a2) {
    struct gm_fr_shl_small_pijgvpq F;
    gm_b16_8 gm_l0; /* a */
    uint32_t gm_l1; /* s */
    uint8_t gm_l2; /* extra */
    uint32_t gm_l4; /* carry */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* x */
    GM_STACK_CHECK(&F, 306u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t7;
    }
    void * t8 = (void *)((uint8_t *)&F.l3);
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r10; bool o11 = __builtin_add_overflow(t9, ((uint64_t)1ULL), &r10);
    if (o11) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 127, 15);
    uint64_t t12 = r10;
    gm_b0_1 t13 = gm_f_reserve_8hbo1q9_s8bq5vr((void *)NULL, cx, NULL, t8, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t14 = gm_l1;
    uint8_t t15 = ((t14 == ((uint32_t)0ULL)));
    if (t15) {
        void * t16 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t17 = gm_l0;
        gm_b0_1 t18 = gm_f_extend_7hs67uj_s8bq5vr((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t19 = gm_l2;
        if (t19) {
            void * t20 = (void *)((uint8_t *)&F.l3);
            gm_b0_1 t21 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t20, ((uint32_t)0ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        memmove(gm_out, ((uint8_t *)&F.l3), 40);
        goto gm_fdone;
    }
    gm_l4 = ((uint32_t)0ULL);
    gm_b16_8 t22 = gm_l0;
    gm_l5 = t22;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t23 = gm_l6;
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t28 = gm_l6;
                {
                    {
                        uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)t26) + (uintptr_t)t28 * 4));
                        gm_l7 = t29;
                        void * t30 = (void *)((uint8_t *)&F.l3);
                        uint32_t t31 = gm_l7;
                        uint32_t t32 = gm_l1;
                        unsigned __int128 n33 = (unsigned __int128)t32;
                        if (n33 >= 32) gm_trap_shift((uint64_t)n33, "u32", gm_srclv3pj5es0f8o, 135, 17);
                        uint32_t t34 = (uint32_t)((uint32_t)t31 << (int)n33);
                        uint32_t t35 = gm_l4;
                        uint32_t t36 = (uint32_t)(t34 | t35);
                        gm_b0_1 t37 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t30, t36);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t38 = gm_l7;
                        uint32_t t39 = gm_l1;
                        uint32_t x42 = ((uint32_t)32ULL);
                        uint32_t r40 = (uint32_t)(x42 - t39); bool o41 = r40 > x42;
                        if (o41) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 136, 23);
                        uint32_t t43 = r40;
                        unsigned __int128 n44 = (unsigned __int128)t43;
                        if (n44 >= 32) gm_trap_shift((uint64_t)n44, "u32", gm_srclv3pj5es0f8o, 136, 17);
                        uint32_t t45 = (uint32_t)(t38 >> (int)n44);
                        gm_l4 = t45;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 134, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t46 = gm_l6;
            uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t47;
        }
    }
gm_lb1:;
    uint8_t t48 = gm_l2;
    if (t48) {
        void * t49 = (void *)((uint8_t *)&F.l3);
        uint32_t t50 = gm_l4;
        gm_b0_1 t51 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t49, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        uint32_t t52 = gm_l4;
        uint8_t t53 = (t52 > ((uint32_t)0ULL));
        if (t53) {
            void * t54 = (void *)((uint8_t *)&F.l3);
            uint32_t t55 = gm_l4;
            gm_b0_1 t56 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t54, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l3), 40);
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
inline __attribute__((aligned(4))) void gm_f_shl_small_pijgvpq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1, uint8_t a2) {
    struct gm_fr_shl_small_pijgvpq F;
    gm_b16_8 gm_l0; /* a */
    uint32_t gm_l1; /* s */
    uint8_t gm_l2; /* extra */
    uint32_t gm_l4; /* carry */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* x */
    GM_STACK_CHECK(&F, 306u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_go2qg0b_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t7;
    }
    void * t8 = (void *)((uint8_t *)&F.l3);
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r10; bool o11 = __builtin_add_overflow(t9, ((uint64_t)1ULL), &r10);
    if (o11) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 127, 15);
    uint64_t t12 = r10;
    gm_b0_1 t13 = gm_f_reserve_8hbo1q9_sso7d0d((void *)NULL, cx, NULL, t8, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t14 = gm_l1;
    uint8_t t15 = ((t14 == ((uint32_t)0ULL)));
    if (t15) {
        void * t16 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t17 = gm_l0;
        gm_b0_1 t18 = gm_f_extend_7hs67uj_sso7d0d((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t19 = gm_l2;
        if (t19) {
            void * t20 = (void *)((uint8_t *)&F.l3);
            gm_b0_1 t21 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t20, ((uint32_t)0ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        memmove(gm_out, ((uint8_t *)&F.l3), 40);
        goto gm_fdone;
    }
    gm_l4 = ((uint32_t)0ULL);
    gm_b16_8 t22 = gm_l0;
    gm_l5 = t22;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t23 = gm_l6;
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t28 = gm_l6;
                {
                    {
                        uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)t26) + (uintptr_t)t28 * 4));
                        gm_l7 = t29;
                        void * t30 = (void *)((uint8_t *)&F.l3);
                        uint32_t t31 = gm_l7;
                        uint32_t t32 = gm_l1;
                        unsigned __int128 n33 = (unsigned __int128)t32;
                        if (n33 >= 32) gm_trap_shift((uint64_t)n33, "u32", gm_srclv3pj5es0f8o, 135, 17);
                        uint32_t t34 = (uint32_t)((uint32_t)t31 << (int)n33);
                        uint32_t t35 = gm_l4;
                        uint32_t t36 = (uint32_t)(t34 | t35);
                        gm_b0_1 t37 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t30, t36);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t38 = gm_l7;
                        uint32_t t39 = gm_l1;
                        uint32_t x42 = ((uint32_t)32ULL);
                        uint32_t r40 = (uint32_t)(x42 - t39); bool o41 = r40 > x42;
                        if (o41) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 136, 23);
                        uint32_t t43 = r40;
                        unsigned __int128 n44 = (unsigned __int128)t43;
                        if (n44 >= 32) gm_trap_shift((uint64_t)n44, "u32", gm_srclv3pj5es0f8o, 136, 17);
                        uint32_t t45 = (uint32_t)(t38 >> (int)n44);
                        gm_l4 = t45;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 134, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t46 = gm_l6;
            uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t47;
        }
    }
gm_lb1:;
    uint8_t t48 = gm_l2;
    if (t48) {
        void * t49 = (void *)((uint8_t *)&F.l3);
        uint32_t t50 = gm_l4;
        gm_b0_1 t51 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t49, t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        uint32_t t52 = gm_l4;
        uint8_t t53 = (t52 > ((uint32_t)0ULL));
        if (t53) {
            void * t54 = (void *)((uint8_t *)&F.l3);
            uint32_t t55 = gm_l4;
            gm_b0_1 t56 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t54, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l3), 40);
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
inline __attribute__((aligned(4))) void gm_f_shr_4jp99a9(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_shr_4jp99a9 F;
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 163u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    {
        gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
        uint64_t t6 = gm_l1;
        gm_f_mag_shr_lfje1ah((void *)&F.l2, (void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t7 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
            gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
            uint64_t t10 = gm_l1;
            uint8_t t11 = gm_f_mag_low_bits_set_mr405qt(t9, t10);
            if (!t11) {
                goto gm_lb2;
            }
            gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
            gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
            gm_f_mag_inc_ku3vbu2((void *)&F.l2, (void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        uint8_t t14 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
        gm_trqfvmjtt4sij t15 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t14, &t15);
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
inline __attribute__((aligned(4))) void gm_f_shr_4jp99a9_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_shr_4jp99a9 F;
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 163u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    {
        gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
        uint64_t t6 = gm_l1;
        gm_f_mag_shr_lfje1ah_s3ehn79((void *)&F.l2, (void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t7 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
            gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
            uint64_t t10 = gm_l1;
            uint8_t t11 = gm_f_mag_low_bits_set_mr405qt(t9, t10);
            if (!t11) {
                goto gm_lb2;
            }
            gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
            gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
            gm_f_mag_inc_ku3vbu2_s3ehn79((void *)&F.l2, (void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        uint8_t t14 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
        gm_trqfvmjtt4sij t15 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t14, &t15);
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
inline __attribute__((aligned(4))) void gm_f_shr_4jp99a9_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_shr_4jp99a9 F;
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 163u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    {
        gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
        uint64_t t6 = gm_l1;
        gm_f_mag_shr_lfje1ah_s8bq5vr((void *)&F.l2, (void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t7 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
            gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
            uint64_t t10 = gm_l1;
            uint8_t t11 = gm_f_mag_low_bits_set_mr405qt(t9, t10);
            if (!t11) {
                goto gm_lb2;
            }
            gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
            gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
            gm_f_mag_inc_ku3vbu2_s8bq5vr((void *)&F.l2, (void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        uint8_t t14 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
        gm_trqfvmjtt4sij t15 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t14, &t15);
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
inline __attribute__((aligned(4))) void gm_f_shr_4jp99a9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_shr_4jp99a9 F;
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 163u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    {
        gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
        uint64_t t6 = gm_l1;
        gm_f_mag_shr_lfje1ah_sso7d0d((void *)&F.l2, (void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t7 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
            gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
            uint64_t t10 = gm_l1;
            uint8_t t11 = gm_f_mag_low_bits_set_mr405qt(t9, t10);
            if (!t11) {
                goto gm_lb2;
            }
            gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
            gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
            gm_f_mag_inc_ku3vbu2_sso7d0d((void *)&F.l2, (void *)NULL, cx, NULL, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        uint8_t t14 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
        gm_trqfvmjtt4sij t15 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t14, &t15);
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
inline __attribute__((aligned(4))) void gm_f_signed_add_ek0dpmo(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint8_t a0, gm_b16_8 a1, uint8_t a2, gm_b16_8 a3) {
    struct gm_fr_signed_add_ek0dpmo F;
    uint8_t gm_l0; /* an */
    gm_b16_8 gm_l1; /* a */
    uint8_t gm_l2; /* bn */
    gm_b16_8 gm_l3; /* b */
    int32_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 306u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_l2;
    uint8_t t4 = ((t2 == t3));
    if (t4) {
        uint8_t t5 = gm_l0;
        gm_b16_8 t6 = gm_l1;
        gm_b16_8 t7 = gm_l3;
        gm_trqfvmjtt4sij t8;
        gm_f_mag_add_eq1gkek((void *)&t8, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t5, &t8);
        goto gm_fdone;
    }
    gm_b16_8 t9 = gm_l1;
    gm_b16_8 t10 = gm_l3;
    int32_t t11 = gm_f_mag_cmp_s39veq6(t9, t10);
    gm_l4 = t11;
    int32_t t12 = gm_l4;
    uint8_t t13 = ((t12 == ((int32_t)0LL)));
    if (t13) {
        gm_f_zero_s25l990((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    int32_t t14 = gm_l4;
    uint8_t t15 = (t14 > ((int32_t)0LL));
    if (t15) {
        uint8_t t16 = gm_l0;
        gm_b16_8 t17 = gm_l1;
        gm_b16_8 t18 = gm_l3;
        gm_trqfvmjtt4sij t19;
        gm_f_mag_sub_ro7ahl7((void *)&t19, (void *)NULL, cx, NULL, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t16, &t19);
        goto gm_fdone;
    }
    {
        uint8_t t20 = gm_l2;
        gm_b16_8 t21 = gm_l3;
        gm_b16_8 t22 = gm_l1;
        gm_trqfvmjtt4sij t23;
        gm_f_mag_sub_ro7ahl7((void *)&t23, (void *)NULL, cx, NULL, t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t20, &t23);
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
inline __attribute__((aligned(4))) void gm_f_signed_add_ek0dpmo_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint8_t a0, gm_b16_8 a1, uint8_t a2, gm_b16_8 a3) {
    struct gm_fr_signed_add_ek0dpmo F;
    uint8_t gm_l0; /* an */
    gm_b16_8 gm_l1; /* a */
    uint8_t gm_l2; /* bn */
    gm_b16_8 gm_l3; /* b */
    int32_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 306u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_l2;
    uint8_t t4 = ((t2 == t3));
    if (t4) {
        uint8_t t5 = gm_l0;
        gm_b16_8 t6 = gm_l1;
        gm_b16_8 t7 = gm_l3;
        gm_trqfvmjtt4sij t8;
        gm_f_mag_add_eq1gkek_sso7d0d((void *)&t8, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t5, &t8);
        goto gm_fdone;
    }
    gm_b16_8 t9 = gm_l1;
    gm_b16_8 t10 = gm_l3;
    int32_t t11 = gm_f_mag_cmp_s39veq6(t9, t10);
    gm_l4 = t11;
    int32_t t12 = gm_l4;
    uint8_t t13 = ((t12 == ((int32_t)0LL)));
    if (t13) {
        gm_f_zero_s25l990_sso7d0d((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    int32_t t14 = gm_l4;
    uint8_t t15 = (t14 > ((int32_t)0LL));
    if (t15) {
        uint8_t t16 = gm_l0;
        gm_b16_8 t17 = gm_l1;
        gm_b16_8 t18 = gm_l3;
        gm_trqfvmjtt4sij t19;
        gm_f_mag_sub_ro7ahl7_sso7d0d((void *)&t19, (void *)NULL, cx, NULL, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t16, &t19);
        goto gm_fdone;
    }
    {
        uint8_t t20 = gm_l2;
        gm_b16_8 t21 = gm_l3;
        gm_b16_8 t22 = gm_l1;
        gm_trqfvmjtt4sij t23;
        gm_f_mag_sub_ro7ahl7_sso7d0d((void *)&t23, (void *)NULL, cx, NULL, t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_make_r4pbu77((void *)&(*(gm_tbci5ospk5nnn *)gm_out), t20, &t23);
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
extern __attribute__((aligned(4))) void gm_f_sub_pktm5cr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) void gm_f_sub_pktm5cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_to_i128_o7ud1ue(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_i128_o7ud1ue F;
    unsigned __int128 gm_l1; /* m */
    GM_STACK_CHECK_SHALLOW(&F, 307u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t9p38b040grms gm_l2;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_mag_to_u128_f843dal((void *)&gm_l2, &t2);
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t3) {
        unsigned __int128 t4 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l2));
        gm_l1 = t4;
    } else {
        memset(&(*(gm_ta24rd13gupia *)gm_out), 0, sizeof (*(gm_ta24rd13gupia *)gm_out));
        goto gm_fdone;
    }
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t5) {
        unsigned __int128 t6 = gm_l1;
        uint8_t t7 = (t6 > ((unsigned __int128)(((unsigned __int128)9223372036854775808ULL << 64) | 0ULL)));
        if (t7) {
            memset(&(*(gm_ta24rd13gupia *)gm_out), 0, sizeof (*(gm_ta24rd13gupia *)gm_out));
            goto gm_fdone;
        }
        unsigned __int128 t8 = gm_l1;
        unsigned __int128 t9 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)) - (unsigned __int128)t8);
        __int128 t10;
        memset(&t10, 0, sizeof t10); memcpy(&t10, ((uint8_t *)&t9), sizeof t10 < 16 ? sizeof t10 : 16);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ta24rd13gupia *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ta24rd13gupia *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ta24rd13gupia *)gm_out) + 20, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_ta24rd13gupia *)gm_out) + 24, 0);
        GM_ST(__int128, ((uint8_t *)&(*(gm_ta24rd13gupia *)gm_out)), t10);
        ((uint8_t *)&(*(gm_ta24rd13gupia *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    {
        unsigned __int128 t11 = gm_l1;
        gm_ta24rd13gupia t12;
        __int128 t13 = (__int128)t11;
        gm_ta24rd13gupia t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t14 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t14 + 20, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 24, 0);
        GM_ST(__int128, ((uint8_t *)&t14), t13);
        ((uint8_t *)&t14)[16] = 1;
        gm_ta24rd13gupia t15;
        memset(&t15, 0, sizeof t15);
        t12 = ((unsigned __int128)(t11) <= (((unsigned __int128)9223372036854775807ULL << 64) | 18446744073709551615ULL)) ? t14 : t15;
        memmove(gm_out, ((uint8_t *)&t12), 32);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_ta24rd13gupia gm_f_to_i128_o7ud1ue_c(gm_tbci5ospk5nnn a0) { gm_ta24rd13gupia gm_r; gm_f_to_i128_o7ud1ue(&gm_r, &a0); return gm_r; }
extern __attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_to_i64_4cgpvak(const void * a0);
__attribute__((aligned(4))) gm_t913bb735pvt5 gm_f_to_i64_4cgpvak_c(gm_tbci5ospk5nnn a0) { return gm_f_to_i64_4cgpvak(&a0); }
inline __attribute__((aligned(4))) void gm_f_to_twos_475ok28(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_to_twos_475ok28 F;
    uint64_t gm_l1; /* len */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    uint64_t gm_l6; /* carry */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    uint64_t gm_l10; /* t */
    GM_STACK_CHECK(&F, 339u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    {
        uint64_t t12 = gm_l1;
        gm_f_zeros_h0vjgnm((void *)&F.l2, (void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    gm_l3 = t13;
    {
        for (;;) {
            uint64_t t14 = gm_l4;
            uint64_t t15 = gm_l3;
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t17 = gm_l4;
                        gm_l5 = t17;
                        void * t18 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        uint64_t t20 = gm_l5;
                        if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srclv3pj5es0f8o, 538, 29);
                        void * t21 = GM_LD(void *, (((uint8_t *)a0) + 8));
                        uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
                        uint64_t t23 = gm_l5;
                        uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)t21) + (uintptr_t)t23 * 4));
                        GM_ST(uint32_t, (((uint8_t *)t18) + (uintptr_t)t20 * 4), t24);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 538, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t25 = gm_l4;
            uint64_t t26 = (uint64_t)((uint64_t)t25 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t26;
        }
    }
gm_lb1:;
    uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t27) {
        gm_l6 = ((uint64_t)1ULL);
        gm_l8 = ((uint64_t)0ULL);
        uint64_t t28 = gm_l1;
        gm_l7 = t28;
        {
            for (;;) {
                uint64_t t29 = gm_l8;
                uint64_t t30 = gm_l7;
                uint8_t t31 = (t29 < t30);
                if (!t31) {
                    goto gm_lb6;
                }
                {
                    {
                        {
                            uint64_t t32 = gm_l8;
                            gm_l9 = t32;
                            void * t33 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            uint64_t t35 = gm_l9;
                            if ((uintptr_t)t35 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t35, t34, gm_srclv3pj5es0f8o, 542, 23);
                            uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)t33) + (uintptr_t)t35 * 4));
                            uint32_t t37 = (uint32_t)~t36;
                            uint64_t t38 = (uint64_t)t37;
                            uint64_t t39 = gm_l6;
                            uint64_t r40; bool o41 = __builtin_add_overflow(t38, t39, &r40);
                            if (o41) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 542, 18);
                            uint64_t t42 = r40;
                            gm_l10 = t42;
                            void * t43 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            uint64_t t45 = gm_l9;
                            if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_srclv3pj5es0f8o, 543, 13);
                            uint64_t t46 = gm_l10;
                            uint32_t t47 = (uint32_t)t46;
                            GM_ST(uint32_t, (((uint8_t *)t43) + (uintptr_t)t45 * 4), t47);
                            uint64_t t48 = gm_l10;
                            unsigned __int128 n49 = (unsigned __int128)((uint64_t)32ULL);
                            if (n49 >= 64) gm_trap_shift((uint64_t)n49, "u64", gm_srclv3pj5es0f8o, 544, 21);
                            uint64_t t50 = (uint64_t)(t48 >> (int)n49);
                            gm_l6 = t50;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 541, 9);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t51 = gm_l8;
                uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t52;
            }
        }
gm_lb6:;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
inline __attribute__((aligned(4))) void gm_f_to_twos_475ok28_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_to_twos_475ok28 F;
    uint64_t gm_l1; /* len */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    uint64_t gm_l6; /* carry */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    uint64_t gm_l10; /* t */
    GM_STACK_CHECK(&F, 339u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    {
        uint64_t t12 = gm_l1;
        gm_f_zeros_h0vjgnm_sso7d0d((void *)&F.l2, (void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    gm_l3 = t13;
    {
        for (;;) {
            uint64_t t14 = gm_l4;
            uint64_t t15 = gm_l3;
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t17 = gm_l4;
                        gm_l5 = t17;
                        void * t18 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        uint64_t t20 = gm_l5;
                        if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srclv3pj5es0f8o, 538, 29);
                        void * t21 = GM_LD(void *, (((uint8_t *)a0) + 8));
                        uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
                        uint64_t t23 = gm_l5;
                        uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)t21) + (uintptr_t)t23 * 4));
                        GM_ST(uint32_t, (((uint8_t *)t18) + (uintptr_t)t20 * 4), t24);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 538, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t25 = gm_l4;
            uint64_t t26 = (uint64_t)((uint64_t)t25 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t26;
        }
    }
gm_lb1:;
    uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t27) {
        gm_l6 = ((uint64_t)1ULL);
        gm_l8 = ((uint64_t)0ULL);
        uint64_t t28 = gm_l1;
        gm_l7 = t28;
        {
            for (;;) {
                uint64_t t29 = gm_l8;
                uint64_t t30 = gm_l7;
                uint8_t t31 = (t29 < t30);
                if (!t31) {
                    goto gm_lb6;
                }
                {
                    {
                        {
                            uint64_t t32 = gm_l8;
                            gm_l9 = t32;
                            void * t33 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            uint64_t t35 = gm_l9;
                            if ((uintptr_t)t35 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t35, t34, gm_srclv3pj5es0f8o, 542, 23);
                            uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)t33) + (uintptr_t)t35 * 4));
                            uint32_t t37 = (uint32_t)~t36;
                            uint64_t t38 = (uint64_t)t37;
                            uint64_t t39 = gm_l6;
                            uint64_t r40; bool o41 = __builtin_add_overflow(t38, t39, &r40);
                            if (o41) gm_trap("integer overflow in `+`", gm_srclv3pj5es0f8o, 542, 18);
                            uint64_t t42 = r40;
                            gm_l10 = t42;
                            void * t43 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            uint64_t t45 = gm_l9;
                            if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_srclv3pj5es0f8o, 543, 13);
                            uint64_t t46 = gm_l10;
                            uint32_t t47 = (uint32_t)t46;
                            GM_ST(uint32_t, (((uint8_t *)t43) + (uintptr_t)t45 * 4), t47);
                            uint64_t t48 = gm_l10;
                            unsigned __int128 n49 = (unsigned __int128)((uint64_t)32ULL);
                            if (n49 >= 64) gm_trap_shift((uint64_t)n49, "u64", gm_srclv3pj5es0f8o, 544, 21);
                            uint64_t t50 = (uint64_t)(t48 >> (int)n49);
                            gm_l6 = t50;
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 541, 9);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t51 = gm_l8;
                uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t52;
            }
        }
gm_lb6:;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 40);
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
extern __attribute__((aligned(4))) void gm_f_to_u128_haka99r(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_t9p38b040grms gm_f_to_u128_haka99r_c(gm_tbci5ospk5nnn a0) { gm_t9p38b040grms gm_r; gm_f_to_u128_haka99r(&gm_r, &a0); return gm_r; }
extern __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_m01t1da(const void * a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_m01t1da_c(gm_tbci5ospk5nnn a0) { return gm_f_to_u64_m01t1da(&a0); }
inline __attribute__((aligned(4))) void gm_f_trim_8rdppmk(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trim_8rdppmk F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 118u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 8));
    gm_l1 = t6;
    {
        for (;;) {
            uint64_t t7 = gm_l1;
            uint8_t t8 = (t7 > ((uint64_t)0ULL));
            if (!t8) {
                goto gm_lb1;
            }
            void * t9 = gm_l0;
            void * t10 = GM_LD(void *, ((uint8_t *)t9));
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)t9) + 8));
            uint64_t t12 = gm_l1;
            uint64_t x15 = t12;
            uint64_t r13 = (uint64_t)(x15 - ((uint64_t)1ULL)); bool o14 = r13 > x15;
            if (o14) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 26, 23);
            uint64_t t16 = r13;
            if ((uintptr_t)t16 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t16, t11, gm_srclv3pj5es0f8o, 26, 21);
            uint32_t t17 = GM_LD(uint32_t, (((uint8_t *)t10) + (uintptr_t)t16 * 4));
            uint8_t t18 = ((t17 == ((uint32_t)0ULL)));
            if (!t18) {
                goto gm_lb1;
            }
            {
                uint64_t t19 = gm_l1;
                uint64_t x22 = t19;
                uint64_t r20 = (uint64_t)(x22 - ((uint64_t)1ULL)); bool o21 = r20 > x22;
                if (o21) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 26, 37);
                uint64_t t23 = r20;
                gm_l1 = t23;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t24 = gm_l0;
    uint64_t t25 = gm_l1;
    gm_f_truncate_eoppkeo(t24, t25);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1) {
    struct gm_fr_write_decimal_ke367ab F;
    void * gm_l1; /* out */
    gm_b16_8 gm_l3; /* m */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 296u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    uint8_t t8 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    if (t8) {
        void * t9 = gm_l1;
        gm_b0_1 t10 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t9, ((uint8_t)45ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint8_t t11 = gm_f_is_zero_8tcct9o(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)));
        if (t11) {
            void * t12 = gm_l1;
            gm_b0_1 t13 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t12, ((uint8_t)48ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_go2qg0b((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t14;
    }
    gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
    gm_l3 = t15;
    {
        for (;;) {
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t17 = (t16 > ((uint64_t)0ULL));
            if (!t17) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t18 = gm_l3;
                gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
                gm_f_mag_divrem_small_1qs5pmr((void *)&F.l4, (void *)NULL, cx, NULL, t19, ((uint32_t)1000000000ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t20 = (void *)((uint8_t *)&F.l2);
                uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 40));
                gm_b0_1 t22 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t20, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                gm_l3 = t23;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint64_t x27 = t24;
    uint64_t r25 = (uint64_t)(x27 - ((uint64_t)1ULL)); bool o26 = r25 > x27;
    if (o26) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 612, 10);
    uint64_t t28 = r25;
    gm_l5 = t28;
    void * t29 = gm_l1;
    void * t30 = GM_LD(void *, ((uint8_t *)&F.l2));
    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint64_t t32 = gm_l5;
    if ((uintptr_t)t32 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t32, t31, gm_srclv3pj5es0f8o, 613, 21);
    uint32_t t33 = GM_LD(uint32_t, (((uint8_t *)t30) + (uintptr_t)t32 * 4));
    gm_t88rcucg1b7uk t34;
    GM_ST(uint32_t, ((uint8_t *)&t34 + 0), t33);
    gm_b0_1 t35 = gm_f_write_cfkbroh((void *)NULL, cx, NULL, t29, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            uint64_t t36 = gm_l5;
            uint8_t t37 = (t36 > ((uint64_t)0ULL));
            if (!t37) {
                goto gm_lb4;
            }
            {
                uint64_t t38 = gm_l5;
                uint64_t x41 = t38;
                uint64_t r39 = (uint64_t)(x41 - ((uint64_t)1ULL)); bool o40 = r39 > x41;
                if (o40) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 615, 9);
                uint64_t t42 = r39;
                gm_l5 = t42;
                void * t43 = gm_l1;
                void * t44 = GM_LD(void *, ((uint8_t *)&F.l2));
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                uint64_t t46 = gm_l5;
                if ((uintptr_t)t46 >= (uintptr_t)(t45)) gm_trap_index((uintptr_t)t46, t45, gm_srclv3pj5es0f8o, 616, 28);
                uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)t44) + (uintptr_t)t46 * 4));
                gm_t88rcucg1b7uk t48;
                GM_ST(uint32_t, ((uint8_t *)&t48 + 0), t47);
                gm_b0_1 t49 = gm_f_write_6r0n90c((void *)NULL, cx, NULL, t43, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb6:;
        }
    }
gm_lb4:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1) {
    struct gm_fr_write_decimal_ke367ab F;
    void * gm_l1; /* out */
    gm_b16_8 gm_l3; /* m */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 296u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    uint8_t t8 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
    if (t8) {
        void * t9 = gm_l1;
        gm_b0_1 t10 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t9, ((uint8_t)45ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint8_t t11 = gm_f_is_zero_8tcct9o(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)));
        if (t11) {
            void * t12 = gm_l1;
            gm_b0_1 t13 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t12, ((uint8_t)48ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_go2qg0b_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t14;
    }
    gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 8));
    gm_l3 = t15;
    {
        for (;;) {
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t17 = (t16 > ((uint64_t)0ULL));
            if (!t17) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t18 = gm_l3;
                gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
                gm_f_mag_divrem_small_1qs5pmr_sso7d0d((void *)&F.l4, (void *)NULL, cx, NULL, t19, ((uint32_t)1000000000ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t20 = (void *)((uint8_t *)&F.l2);
                uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 40));
                gm_b0_1 t22 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t20, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                gm_l3 = t23;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint64_t x27 = t24;
    uint64_t r25 = (uint64_t)(x27 - ((uint64_t)1ULL)); bool o26 = r25 > x27;
    if (o26) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 612, 10);
    uint64_t t28 = r25;
    gm_l5 = t28;
    void * t29 = gm_l1;
    void * t30 = GM_LD(void *, ((uint8_t *)&F.l2));
    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint64_t t32 = gm_l5;
    if ((uintptr_t)t32 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t32, t31, gm_srclv3pj5es0f8o, 613, 21);
    uint32_t t33 = GM_LD(uint32_t, (((uint8_t *)t30) + (uintptr_t)t32 * 4));
    gm_t88rcucg1b7uk t34;
    GM_ST(uint32_t, ((uint8_t *)&t34 + 0), t33);
    gm_b0_1 t35 = gm_f_write_cfkbroh_sso7d0d((void *)NULL, cx, NULL, t29, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            uint64_t t36 = gm_l5;
            uint8_t t37 = (t36 > ((uint64_t)0ULL));
            if (!t37) {
                goto gm_lb4;
            }
            {
                uint64_t t38 = gm_l5;
                uint64_t x41 = t38;
                uint64_t r39 = (uint64_t)(x41 - ((uint64_t)1ULL)); bool o40 = r39 > x41;
                if (o40) gm_trap("integer overflow in `-`", gm_srclv3pj5es0f8o, 615, 9);
                uint64_t t42 = r39;
                gm_l5 = t42;
                void * t43 = gm_l1;
                void * t44 = GM_LD(void *, ((uint8_t *)&F.l2));
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                uint64_t t46 = gm_l5;
                if ((uintptr_t)t46 >= (uintptr_t)(t45)) gm_trap_index((uintptr_t)t46, t45, gm_srclv3pj5es0f8o, 616, 28);
                uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)t44) + (uintptr_t)t46 * 4));
                gm_t88rcucg1b7uk t48;
                GM_ST(uint32_t, ((uint8_t *)&t48 + 0), t47);
                gm_b0_1 t49 = gm_f_write_6r0n90c_sso7d0d((void *)NULL, cx, NULL, t43, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb6:;
        }
    }
gm_lb4:;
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
extern __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_zero_s25l990_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_zero_s25l990_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zeros_h0vjgnm(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_zeros_h0vjgnm F;
    uint64_t gm_l0; /* n */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_go2qg0b((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    void * t8 = (void *)((uint8_t *)&F.l1);
    uint64_t t9 = gm_l0;
    gm_b0_1 t10 = gm_f_reserve_8hbo1q9((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = gm_l2;
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t15 = (void *)((uint8_t *)&F.l1);
                        gm_b0_1 t16 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t15, ((uint32_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 41, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t17 = gm_l3;
            uint64_t t18 = (uint64_t)((uint64_t)t17 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t18;
        }
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
inline __attribute__((aligned(4))) void gm_f_zeros_h0vjgnm_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_zeros_h0vjgnm F;
    uint64_t gm_l0; /* n */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_go2qg0b_s3ehn79((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    void * t8 = (void *)((uint8_t *)&F.l1);
    uint64_t t9 = gm_l0;
    gm_b0_1 t10 = gm_f_reserve_8hbo1q9_s3ehn79((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = gm_l2;
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t15 = (void *)((uint8_t *)&F.l1);
                        gm_b0_1 t16 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t15, ((uint32_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 41, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t17 = gm_l3;
            uint64_t t18 = (uint64_t)((uint64_t)t17 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t18;
        }
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
inline __attribute__((aligned(4))) void gm_f_zeros_h0vjgnm_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_zeros_h0vjgnm F;
    uint64_t gm_l0; /* n */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_go2qg0b_s8bq5vr((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    void * t8 = (void *)((uint8_t *)&F.l1);
    uint64_t t9 = gm_l0;
    gm_b0_1 t10 = gm_f_reserve_8hbo1q9_s8bq5vr((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = gm_l2;
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t15 = (void *)((uint8_t *)&F.l1);
                        gm_b0_1 t16 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t15, ((uint32_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 41, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t17 = gm_l3;
            uint64_t t18 = (uint64_t)((uint64_t)t17 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t18;
        }
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
inline __attribute__((aligned(4))) void gm_f_zeros_h0vjgnm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_zeros_h0vjgnm F;
    uint64_t gm_l0; /* n */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_go2qg0b_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t7;
    }
    void * t8 = (void *)((uint8_t *)&F.l1);
    uint64_t t9 = gm_l0;
    gm_b0_1 t10 = gm_f_reserve_8hbo1q9_sso7d0d((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = ((uint64_t)0ULL);
    uint64_t t11 = gm_l0;
    gm_l2 = t11;
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = gm_l2;
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t15 = (void *)((uint8_t *)&F.l1);
                        gm_b0_1 t16 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t15, ((uint32_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srclv3pj5es0f8o, 41, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t17 = gm_l3;
            uint64_t t18 = (uint64_t)((uint64_t)t17 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t18;
        }
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
