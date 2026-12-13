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
typedef struct { const void *f0; uint8_t f1[8]; } gm_cp0utnbgndu_t;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint8_t f2; uint8_t pe[3]; } gm_tilqfqdpj446h;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; uint64_t f2; uint8_t f3; uint8_t f4; uint8_t f5; uint8_t f6; uint8_t pe[4]; } gm_t0o0svomecjg6;
typedef struct { gm_t9805qtonbsag f0; void * f1; } gm_t12ib7gg43lh0;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_tbl8il92l97ut f0; uint8_t f1; uint8_t pe[7]; } gm_t5lf9i3n1r3co;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; } f1; } gm_t8588ma2cr9d7;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_b16_8 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_tdgfduqjheqdm;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_b16_8 f1; } gm_thervm8j23qet;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tilqfqdpj446h) == 12 && _Alignof(gm_tilqfqdpj446h) == 4 && offsetof(gm_tilqfqdpj446h, f0) == 0 && offsetof(gm_tilqfqdpj446h, f1) == 4 && offsetof(gm_tilqfqdpj446h, f2) == 8, "layout of `(dst: u32, f: u32, second: bool)`");
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[12]; unsigned __int128 f1; } gm_tl5jbgvjjt15g;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t p3[3]; gm_tl874t2atnlh3 f3; gm_t9qkh0rsooc8d f4; uint8_t pe[3]; } gm_tmb01slovb6mb;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; gm_t9805qtonbsag f3; } gm_tp4rm55bg84ue;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t88rcucg1b7uk f2; } gm_tpfol4ocdvoij;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; gm_t88rcucg1b7uk f3; uint8_t p4[4]; gm_b16_8 f4; uint32_t f5; uint8_t p6[4]; gm_b16_8 f6; uint32_t f7; uint8_t pe[4]; } gm_tqh25f25b69k5;
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_tl874t2atnlh3 f0; gm_t88rcucg1b7uk f1; } gm_trlabqsjjp0ds;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_trt0mvq732stt;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t0o0svomecjg6) == 32 && _Alignof(gm_t0o0svomecjg6) == 8 && offsetof(gm_t0o0svomecjg6, f0) == 0 && offsetof(gm_t0o0svomecjg6, f1) == 8 && offsetof(gm_t0o0svomecjg6, f2) == 16 && offsetof(gm_t0o0svomecjg6, f3) == 24 && offsetof(gm_t0o0svomecjg6, f4) == 25 && offsetof(gm_t0o0svomecjg6, f5) == 26 && offsetof(gm_t0o0svomecjg6, f6) == 27, "layout of `Local`");
_Static_assert(sizeof(gm_t12ib7gg43lh0) == 16 && _Alignof(gm_t12ib7gg43lh0) == 8 && offsetof(gm_t12ib7gg43lh0, f0) == 0 && offsetof(gm_t12ib7gg43lh0, f1) == 8, "layout of `(dst: ?u32, expr: ^Expr)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t5lf9i3n1r3co) == 24 && _Alignof(gm_t5lf9i3n1r3co) == 8 && offsetof(gm_t5lf9i3n1r3co, f0) == 0 && offsetof(gm_t5lf9i3n1r3co, f1) == 16, "layout of `?(e: ^const Expr, l: u32)`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tfbnciphf3261 v1; gm_tl5jbgvjjt15g v2; gm_t88rcucg1b7uk v3; gm_t88rcucg1b7uk v4; } f1; } gm_t7b7esi3n9r90;
typedef struct { gm_tp4rm55bg84ue f0; uint8_t f1; uint8_t pe[3]; } gm_t7isn7qnmqh8i;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_te9hrk0u35rev v0; gm_te9hrk0u35rev v1; uint32_t v2; } f1; } gm_t7pnmbsgd9mnq;
_Static_assert(sizeof(gm_t8588ma2cr9d7) == 12 && _Alignof(gm_t8588ma2cr9d7) == 4 && offsetof(gm_t8588ma2cr9d7, f0) == 0 && offsetof(gm_t8588ma2cr9d7, f1) == 4, "layout of `Builtin`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tdgfduqjheqdm) == 64 && _Alignof(gm_tdgfduqjheqdm) == 8 && offsetof(gm_tdgfduqjheqdm, f0) == 0 && offsetof(gm_tdgfduqjheqdm, f1) == 8 && offsetof(gm_tdgfduqjheqdm, f2) == 24 && offsetof(gm_tdgfduqjheqdm, f3) == 40 && offsetof(gm_tdgfduqjheqdm, f4) == 48 && offsetof(gm_tdgfduqjheqdm, f5) == 56, "layout of `FnDef`");
typedef struct { gm_tdgfduqjheqdm f0; uint8_t f1; uint8_t pe[7]; } gm_tdn4erebgflsv;
typedef struct { gm_t9805qtonbsag f0; gm_t8588ma2cr9d7 f1; uint8_t p2[4]; gm_b16_8 f2; } gm_te4bkgqfi01mk;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_thervm8j23qet) == 24 && _Alignof(gm_thervm8j23qet) == 8 && offsetof(gm_thervm8j23qet, f0) == 0 && offsetof(gm_thervm8j23qet, f1) == 8, "layout of `Slot(string, ())`");
typedef struct { void * f0; gm_trqfvmjtt4sij f1; } gm_tig4i22alq15r;
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tl5jbgvjjt15g) == 32 && _Alignof(gm_tl5jbgvjjt15g) == 16 && offsetof(gm_tl5jbgvjjt15g, f0) == 0 && offsetof(gm_tl5jbgvjjt15g, f1) == 16, "layout of `(ty: Ty, bits: u128)`");
typedef struct { void * f0; uint32_t f1; uint8_t p2[4]; gm_trqfvmjtt4sij f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; uint32_t f5; uint8_t p6[4]; gm_trqfvmjtt4sij f6; uint32_t f7; uint8_t p8[4]; gm_trqfvmjtt4sij f8; uint32_t f9; uint8_t p10[4]; gm_t5lf9i3n1r3co f10; uint8_t f11; uint8_t pe[7]; } gm_tl905bk085r8i;
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
_Static_assert(sizeof(gm_tmb01slovb6mb) == 40 && _Alignof(gm_tmb01slovb6mb) == 8 && offsetof(gm_tmb01slovb6mb, f0) == 0 && offsetof(gm_tmb01slovb6mb, f1) == 16 && offsetof(gm_tmb01slovb6mb, f2) == 20 && offsetof(gm_tmb01slovb6mb, f3) == 24 && offsetof(gm_tmb01slovb6mb, f4) == 36, "layout of `LocalDecl`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tp4rm55bg84ue) == 20 && _Alignof(gm_tp4rm55bg84ue) == 4 && offsetof(gm_tp4rm55bg84ue, f0) == 0 && offsetof(gm_tp4rm55bg84ue, f1) == 4 && offsetof(gm_tp4rm55bg84ue, f2) == 8 && offsetof(gm_tp4rm55bg84ue, f3) == 12, "layout of `LoopLabels`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
_Static_assert(sizeof(gm_tpfol4ocdvoij) == 32 && _Alignof(gm_tpfol4ocdvoij) == 8 && offsetof(gm_tpfol4ocdvoij, f0) == 0 && offsetof(gm_tpfol4ocdvoij, f1) == 16 && offsetof(gm_tpfol4ocdvoij, f2) == 28, "layout of `(name: string, span: Span, ty: Ty)`");
_Static_assert(sizeof(gm_tqh25f25b69k5) == 96 && _Alignof(gm_tqh25f25b69k5) == 8 && offsetof(gm_tqh25f25b69k5, f0) == 0 && offsetof(gm_tqh25f25b69k5, f1) == 8 && offsetof(gm_tqh25f25b69k5, f2) == 24 && offsetof(gm_tqh25f25b69k5, f3) == 40 && offsetof(gm_tqh25f25b69k5, f4) == 48 && offsetof(gm_tqh25f25b69k5, f5) == 64 && offsetof(gm_tqh25f25b69k5, f6) == 72 && offsetof(gm_tqh25f25b69k5, f7) == 88, "layout of `Func`");
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
_Static_assert(sizeof(gm_trlabqsjjp0ds) == 16 && _Alignof(gm_trlabqsjjp0ds) == 4 && offsetof(gm_trlabqsjjp0ds, f0) == 0 && offsetof(gm_trlabqsjjp0ds, f1) == 12, "layout of `(Span, Ty)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_trt0mvq732stt) == 32 && _Alignof(gm_trt0mvq732stt) == 8 && offsetof(gm_trt0mvq732stt, f0) == 0 && offsetof(gm_trt0mvq732stt, f1) == 8 && offsetof(gm_trt0mvq732stt, f2) == 24, "layout of `(dst: u32, bytes: string, c: bool)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tcc1rq4n1avb2 v1; uint64_t v2; gm_tpfol4ocdvoij v3; uint32_t v4; } f1; } gm_tu78tssgij60g;
typedef struct { uint64_t f0; gm_tmb01slovb6mb f1; } gm_tv6kfc58ckdtk;
typedef struct { uint32_t f0; gm_ts6oqppjh0ba3 f1; uint8_t p2[10]; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; } gm_t1ctgp8j1v2as;
typedef struct { gm_t7b7esi3n9r90 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_t1s3s9ds8udn4;
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; uint32_t v17; gm_tnpifv20irnph v18; uint32_t v19; } f1; } gm_t53at80pfdus3;
typedef struct { gm_t7b7esi3n9r90 f0; uint64_t f1; uint8_t pe[8]; } gm_t592joge1j4uv;
typedef struct { uint32_t f0; gm_tmn7n0n9raou5 f1; uint8_t p2[4]; gm_t7b7esi3n9r90 f2; } gm_t5hdm76ui2uro;
_Static_assert(sizeof(gm_t7b7esi3n9r90) == 48 && _Alignof(gm_t7b7esi3n9r90) == 16 && offsetof(gm_t7b7esi3n9r90, f0) == 0 && offsetof(gm_t7b7esi3n9r90, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_t7isn7qnmqh8i) == 24 && _Alignof(gm_t7isn7qnmqh8i) == 4 && offsetof(gm_t7isn7qnmqh8i, f0) == 0 && offsetof(gm_t7isn7qnmqh8i, f1) == 20, "layout of `?LoopLabels`");
_Static_assert(sizeof(gm_t7pnmbsgd9mnq) == 16 && _Alignof(gm_t7pnmbsgd9mnq) == 4 && offsetof(gm_t7pnmbsgd9mnq, f0) == 0 && offsetof(gm_t7pnmbsgd9mnq, f1) == 4, "layout of `Exit`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; uint32_t f2; uint8_t p3[12]; gm_t7b7esi3n9r90 f3; } gm_t8rrrcunvsibs;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t419mo45g7j0a v0; gm_t7b7esi3n9r90 v1; } f1; } gm_t9i04n6j2d1gi;
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { uint32_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[11]; gm_t7b7esi3n9r90 f2; } gm_tbto4k5jg9fve;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; uint32_t f2; uint8_t pe[12]; } gm_tcpisgbff1dqv;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdn4erebgflsv) == 72 && _Alignof(gm_tdn4erebgflsv) == 8 && offsetof(gm_tdn4erebgflsv, f0) == 0 && offsetof(gm_tdn4erebgflsv, f1) == 64, "layout of `?FnDef`");
_Static_assert(sizeof(gm_te4bkgqfi01mk) == 40 && _Alignof(gm_te4bkgqfi01mk) == 8 && offsetof(gm_te4bkgqfi01mk, f0) == 0 && offsetof(gm_te4bkgqfi01mk, f1) == 8 && offsetof(gm_te4bkgqfi01mk, f2) == 24, "layout of `(dst: ?u32, op: Builtin, args: []Value)`");
typedef struct { gm_t7b7esi3n9r90 f0; uint8_t f1; uint8_t p2[3]; uint32_t f2; uint8_t pe[8]; } gm_tejc6vv5sqno9;
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; } gm_tf4lk4crue8vt;
typedef struct { gm_t7b7esi3n9r90 f0; uint8_t f1; uint8_t pe[15]; } gm_tf8kfhcnval78;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; uint8_t f4; uint8_t p5[7]; uint64_t f5; } gm_tgroihbjsmdvm;
_Static_assert(sizeof(gm_tig4i22alq15r) == 48 && _Alignof(gm_tig4i22alq15r) == 8 && offsetof(gm_tig4i22alq15r, f0) == 0 && offsetof(gm_tig4i22alq15r, f1) == 8, "layout of `Ctx`");
_Static_assert(sizeof(gm_tl905bk085r8i) == 272 && _Alignof(gm_tl905bk085r8i) == 8 && offsetof(gm_tl905bk085r8i, f0) == 0 && offsetof(gm_tl905bk085r8i, f1) == 8 && offsetof(gm_tl905bk085r8i, f2) == 16 && offsetof(gm_tl905bk085r8i, f3) == 56 && offsetof(gm_tl905bk085r8i, f4) == 96 && offsetof(gm_tl905bk085r8i, f5) == 136 && offsetof(gm_tl905bk085r8i, f6) == 144 && offsetof(gm_tl905bk085r8i, f7) == 184 && offsetof(gm_tl905bk085r8i, f8) == 192 && offsetof(gm_tl905bk085r8i, f9) == 232 && offsetof(gm_tl905bk085r8i, f10) == 240 && offsetof(gm_tl905bk085r8i, f11) == 264, "layout of `Lw`");
typedef struct { gm_tu78tssgij60g f0; gm_b16_8 f1; } gm_tlg23kb3oj23s;
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_t7b7esi3n9r90 v1; gm_t419mo45g7j0a v2; } f1; } gm_tllthq21h2f0k;
typedef struct { gm_b16_8 f0; gm_t7b7esi3n9r90 f1; } gm_tmvmieab1acso;
typedef struct { gm_tbci5ospk5nnn f0; gm_tbci5ospk5nnn f1; } gm_tngtuiuskn938;
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
typedef struct { uint32_t f0; uint8_t f1; uint8_t p2[11]; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; } gm_tr6ll1dg9imrl;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
typedef struct { gm_t7b7esi3n9r90 f0; gm_t7b7esi3n9r90 f1; } gm_tthvfhsvm2g0s;
_Static_assert(sizeof(gm_tu78tssgij60g) == 40 && _Alignof(gm_tu78tssgij60g) == 8 && offsetof(gm_tu78tssgij60g, f0) == 0 && offsetof(gm_tu78tssgij60g, f1) == 8, "layout of `Base`");
_Static_assert(sizeof(gm_tv6kfc58ckdtk) == 48 && _Alignof(gm_tv6kfc58ckdtk) == 8 && offsetof(gm_tv6kfc58ckdtk, f0) == 0 && offsetof(gm_tv6kfc58ckdtk, f1) == 8, "layout of `(usize, LocalDecl)`");
typedef struct { gm_t9805qtonbsag f0; uint8_t p1[8]; gm_tllthq21h2f0k f1; gm_b16_8 f2; } gm_t116nudii5c54;
_Static_assert(sizeof(gm_t1ctgp8j1v2as) == 112 && _Alignof(gm_t1ctgp8j1v2as) == 16 && offsetof(gm_t1ctgp8j1v2as, f0) == 0 && offsetof(gm_t1ctgp8j1v2as, f1) == 4 && offsetof(gm_t1ctgp8j1v2as, f2) == 16 && offsetof(gm_t1ctgp8j1v2as, f3) == 64, "layout of `(dst: u32, op: BinOp, a: Value, b: Value)`");
_Static_assert(sizeof(gm_t1s3s9ds8udn4) == 80 && _Alignof(gm_t1s3s9ds8udn4) == 16 && offsetof(gm_t1s3s9ds8udn4, f0) == 0 && offsetof(gm_t1s3s9ds8udn4, f1) == 48 && offsetof(gm_t1s3s9ds8udn4, f2) == 64, "layout of `(cond: Value, then: []Inst, else_: []Inst)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlg23kb3oj23s f1; uint8_t f2; uint8_t pe[7]; } gm_t3349g713hmcr;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlg23kb3oj23s f1; uint32_t f2; uint8_t pe[4]; } gm_t4j77n1ssj077;
_Static_assert(sizeof(gm_t53at80pfdus3) == 56 && _Alignof(gm_t53at80pfdus3) == 8 && offsetof(gm_t53at80pfdus3, f0) == 0 && offsetof(gm_t53at80pfdus3, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_t592joge1j4uv) == 64 && _Alignof(gm_t592joge1j4uv) == 16 && offsetof(gm_t592joge1j4uv, f0) == 0 && offsetof(gm_t592joge1j4uv, f1) == 48, "layout of `(index: Value, size: u64)`");
_Static_assert(sizeof(gm_t5hdm76ui2uro) == 64 && _Alignof(gm_t5hdm76ui2uro) == 16 && offsetof(gm_t5hdm76ui2uro, f0) == 0 && offsetof(gm_t5hdm76ui2uro, f1) == 4 && offsetof(gm_t5hdm76ui2uro, f2) == 16, "layout of `(dst: u32, kind: Coercion, v: Value)`");
typedef struct { gm_tlg23kb3oj23s f0; uint8_t p1[8]; gm_t7b7esi3n9r90 f1; } gm_t6fp3q71vjrmk;
typedef struct { gm_t7b7esi3n9r90 f0; gm_tlg23kb3oj23s f1; uint8_t f2; uint8_t pe[7]; } gm_t6j9ipvj0d6k5;
typedef struct { gm_t7pnmbsgd9mnq f0; gm_tf8kfhcnval78 f1; } gm_t7dcjsiqi95h3;
_Static_assert(sizeof(gm_t8rrrcunvsibs) == 128 && _Alignof(gm_t8rrrcunvsibs) == 16 && offsetof(gm_t8rrrcunvsibs, f0) == 0 && offsetof(gm_t8rrrcunvsibs, f1) == 16 && offsetof(gm_t8rrrcunvsibs, f2) == 64 && offsetof(gm_t8rrrcunvsibs, f3) == 80, "layout of `(dst: u32, whole: Value, index: u32, v: Value)`");
_Static_assert(sizeof(gm_t9i04n6j2d1gi) == 64 && _Alignof(gm_t9i04n6j2d1gi) == 16 && offsetof(gm_t9i04n6j2d1gi, f0) == 0 && offsetof(gm_t9i04n6j2d1gi, f1) == 16, "layout of `Sink`");
_Static_assert(sizeof(gm_tbto4k5jg9fve) == 64 && _Alignof(gm_tbto4k5jg9fve) == 16 && offsetof(gm_tbto4k5jg9fve, f0) == 0 && offsetof(gm_tbto4k5jg9fve, f1) == 4 && offsetof(gm_tbto4k5jg9fve, f2) == 16, "layout of `(dst: u32, op: UnOp, a: Value)`");
_Static_assert(sizeof(gm_tcpisgbff1dqv) == 80 && _Alignof(gm_tcpisgbff1dqv) == 16 && offsetof(gm_tcpisgbff1dqv, f0) == 0 && offsetof(gm_tcpisgbff1dqv, f1) == 16 && offsetof(gm_tcpisgbff1dqv, f2) == 64, "layout of `(dst: u32, v: Value, index: u32)`");
_Static_assert(sizeof(gm_tejc6vv5sqno9) == 64 && _Alignof(gm_tejc6vv5sqno9) == 16 && offsetof(gm_tejc6vv5sqno9, f0) == 0 && offsetof(gm_tejc6vv5sqno9, f1) == 48 && offsetof(gm_tejc6vv5sqno9, f2) == 52, "layout of `(cond: Value, negated: bool, label: u32)`");
_Static_assert(sizeof(gm_tf4lk4crue8vt) == 64 && _Alignof(gm_tf4lk4crue8vt) == 16 && offsetof(gm_tf4lk4crue8vt, f0) == 0 && offsetof(gm_tf4lk4crue8vt, f1) == 16, "layout of `(dst: u32, v: Value)`");
_Static_assert(sizeof(gm_tf8kfhcnval78) == 64 && _Alignof(gm_tf8kfhcnval78) == 16 && offsetof(gm_tf8kfhcnval78, f0) == 0 && offsetof(gm_tf8kfhcnval78, f1) == 48, "layout of `?Value`");
typedef struct { gm_tlg23kb3oj23s f0; uint8_t f1; uint8_t pe[7]; } gm_tfonjjajjj3jq;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tb31k5l794t7p v0; gm_t592joge1j4uv v1; gm_t592joge1j4uv v2; gm_tlcm4lvu3g1a8 v3; } f1; } gm_tfqmtuprvunod;
typedef struct { uint32_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[11]; gm_tf8kfhcnval78 f2; } gm_tg85uffmq8b38;
_Static_assert(sizeof(gm_tgroihbjsmdvm) == 176 && _Alignof(gm_tgroihbjsmdvm) == 16 && offsetof(gm_tgroihbjsmdvm, f0) == 0 && offsetof(gm_tgroihbjsmdvm, f1) == 16 && offsetof(gm_tgroihbjsmdvm, f2) == 64 && offsetof(gm_tgroihbjsmdvm, f3) == 112 && offsetof(gm_tgroihbjsmdvm, f4) == 160 && offsetof(gm_tgroihbjsmdvm, f5) == 168, "layout of `(dst: u32, ptr: Value, lo: Value, hi: Value, inclusive: bool, size: u64)`");
typedef struct { gm_t7b7esi3n9r90 f0; gm_t7b7esi3n9r90 f1; gm_tf8kfhcnval78 f2; uint8_t f3; uint8_t pe[15]; } gm_thvv7nb91atip;
typedef struct { gm_t9i04n6j2d1gi f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_tf8kfhcnval78 f4; } gm_tihh2qes0hpd4;
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tf4lk4crue8vt v1; gm_tmvmieab1acso v2; } f1; } gm_tkgci6o4gktbf;
_Static_assert(sizeof(gm_tlg23kb3oj23s) == 56 && _Alignof(gm_tlg23kb3oj23s) == 8 && offsetof(gm_tlg23kb3oj23s, f0) == 0 && offsetof(gm_tlg23kb3oj23s, f1) == 40, "layout of `Place`");
_Static_assert(sizeof(gm_tllthq21h2f0k) == 64 && _Alignof(gm_tllthq21h2f0k) == 16 && offsetof(gm_tllthq21h2f0k, f0) == 0 && offsetof(gm_tllthq21h2f0k, f1) == 16, "layout of `Callee`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlg23kb3oj23s f1; } gm_tlpcrb3vu6o2d;
_Static_assert(sizeof(gm_tmvmieab1acso) == 64 && _Alignof(gm_tmvmieab1acso) == 16 && offsetof(gm_tmvmieab1acso, f0) == 0 && offsetof(gm_tmvmieab1acso, f1) == 16, "layout of `(decls: []u32, v: Value)`");
_Static_assert(sizeof(gm_tngtuiuskn938) == 96 && _Alignof(gm_tngtuiuskn938) == 8 && offsetof(gm_tngtuiuskn938, f0) == 0 && offsetof(gm_tngtuiuskn938, f1) == 48, "layout of `Rat`");
_Static_assert(sizeof(gm_tr6ll1dg9imrl) == 112 && _Alignof(gm_tr6ll1dg9imrl) == 16 && offsetof(gm_tr6ll1dg9imrl, f0) == 0 && offsetof(gm_tr6ll1dg9imrl, f1) == 4 && offsetof(gm_tr6ll1dg9imrl, f2) == 16 && offsetof(gm_tr6ll1dg9imrl, f3) == 64, "layout of `(dst: u32, negated: bool, a: Value, b: Value)`");
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
_Static_assert(sizeof(gm_tthvfhsvm2g0s) == 96 && _Alignof(gm_tthvfhsvm2g0s) == 16 && offsetof(gm_tthvfhsvm2g0s, f0) == 0 && offsetof(gm_tthvfhsvm2g0s, f1) == 48, "layout of `(index: Value, len: Value)`");
typedef struct { uint32_t f0; uint32_t f1; gm_b16_8 f2; uint8_t p3[8]; gm_tf8kfhcnval78 f3; gm_b16_8 f4; } gm_tvdggnhat0k99;
typedef struct { uint32_t f0; uint32_t f1; uint8_t p2[8]; gm_tf8kfhcnval78 f2; } gm_tvv8lnu6a3ppj;
_Static_assert(sizeof(gm_t116nudii5c54) == 96 && _Alignof(gm_t116nudii5c54) == 16 && offsetof(gm_t116nudii5c54, f0) == 0 && offsetof(gm_t116nudii5c54, f1) == 16 && offsetof(gm_t116nudii5c54, f2) == 80, "layout of `(dst: ?u32, callee: Callee, args: []Value)`");
_Static_assert(sizeof(gm_t3349g713hmcr) == 72 && _Alignof(gm_t3349g713hmcr) == 8 && offsetof(gm_t3349g713hmcr, f0) == 0 && offsetof(gm_t3349g713hmcr, f1) == 8 && offsetof(gm_t3349g713hmcr, f2) == 64, "layout of `(dst: u32, place: Place, result: bool)`");
_Static_assert(sizeof(gm_t4j77n1ssj077) == 72 && _Alignof(gm_t4j77n1ssj077) == 8 && offsetof(gm_t4j77n1ssj077, f0) == 0 && offsetof(gm_t4j77n1ssj077, f1) == 8 && offsetof(gm_t4j77n1ssj077, f2) == 64, "layout of `(dst: u32, place: Place, variant: u32)`");
_Static_assert(sizeof(gm_t6fp3q71vjrmk) == 112 && _Alignof(gm_t6fp3q71vjrmk) == 16 && offsetof(gm_t6fp3q71vjrmk, f0) == 0 && offsetof(gm_t6fp3q71vjrmk, f1) == 64, "layout of `(place: Place, v: Value)`");
_Static_assert(sizeof(gm_t6j9ipvj0d6k5) == 112 && _Alignof(gm_t6j9ipvj0d6k5) == 16 && offsetof(gm_t6j9ipvj0d6k5, f0) == 0 && offsetof(gm_t6j9ipvj0d6k5, f1) == 48 && offsetof(gm_t6j9ipvj0d6k5, f2) == 104, "layout of `(present: Value, place: Place, result: bool)`");
_Static_assert(sizeof(gm_t7dcjsiqi95h3) == 80 && _Alignof(gm_t7dcjsiqi95h3) == 16 && offsetof(gm_t7dcjsiqi95h3, f0) == 0 && offsetof(gm_t7dcjsiqi95h3, f1) == 16, "layout of `(kind: Exit, v: ?Value)`");
_Static_assert(sizeof(gm_tfonjjajjj3jq) == 64 && _Alignof(gm_tfonjjajjj3jq) == 8 && offsetof(gm_tfonjjajjj3jq, f0) == 0 && offsetof(gm_tfonjjajjj3jq, f1) == 56, "layout of `?Place`");
_Static_assert(sizeof(gm_tfqmtuprvunod) == 80 && _Alignof(gm_tfqmtuprvunod) == 16 && offsetof(gm_tfqmtuprvunod, f0) == 0 && offsetof(gm_tfqmtuprvunod, f1) == 16, "layout of `Proj`");
_Static_assert(sizeof(gm_tg85uffmq8b38) == 80 && _Alignof(gm_tg85uffmq8b38) == 16 && offsetof(gm_tg85uffmq8b38, f0) == 0 && offsetof(gm_tg85uffmq8b38, f1) == 4 && offsetof(gm_tg85uffmq8b38, f2) == 16, "layout of `(dst: u32, kind: Wrap, v: ?Value)`");
_Static_assert(sizeof(gm_thvv7nb91atip) == 176 && _Alignof(gm_thvv7nb91atip) == 16 && offsetof(gm_thvv7nb91atip, f0) == 0 && offsetof(gm_thvv7nb91atip, f1) == 48 && offsetof(gm_thvv7nb91atip, f2) == 96 && offsetof(gm_thvv7nb91atip, f3) == 160, "layout of `(lo: Value, hi: Value, len: ?Value, inclusive: bool)`");
_Static_assert(sizeof(gm_tihh2qes0hpd4) == 176 && _Alignof(gm_tihh2qes0hpd4) == 16 && offsetof(gm_tihh2qes0hpd4, f0) == 0 && offsetof(gm_tihh2qes0hpd4, f1) == 64 && offsetof(gm_tihh2qes0hpd4, f2) == 80 && offsetof(gm_tihh2qes0hpd4, f3) == 96 && offsetof(gm_tihh2qes0hpd4, f4) == 112, "layout of `(sink: Sink, pieces: []const string, specs: []const FmtSpec, args: []Value, table: ?Value)`");
_Static_assert(sizeof(gm_tkgci6o4gktbf) == 80 && _Alignof(gm_tkgci6o4gktbf) == 16 && offsetof(gm_tkgci6o4gktbf, f0) == 0 && offsetof(gm_tkgci6o4gktbf, f1) == 16, "layout of `Handler`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tthvfhsvm2g0s v0; gm_thvv7nb91atip v1; gm_t6j9ipvj0d6k5 v2; } f1; } gm_tkj0hg83g38nr;
_Static_assert(sizeof(gm_tlpcrb3vu6o2d) == 64 && _Alignof(gm_tlpcrb3vu6o2d) == 8 && offsetof(gm_tlpcrb3vu6o2d, f0) == 0 && offsetof(gm_tlpcrb3vu6o2d, f1) == 8, "layout of `(dst: u32, place: Place)`");
_Static_assert(sizeof(gm_tvdggnhat0k99) == 112 && _Alignof(gm_tvdggnhat0k99) == 16 && offsetof(gm_tvdggnhat0k99, f0) == 0 && offsetof(gm_tvdggnhat0k99, f1) == 4 && offsetof(gm_tvdggnhat0k99, f2) == 8 && offsetof(gm_tvdggnhat0k99, f3) == 32 && offsetof(gm_tvdggnhat0k99, f4) == 96, "layout of `(label: u32, tir_label: u32, install: []Inst, on: ?Value, body: []Inst)`");
_Static_assert(sizeof(gm_tvv8lnu6a3ppj) == 80 && _Alignof(gm_tvv8lnu6a3ppj) == 16 && offsetof(gm_tvv8lnu6a3ppj, f0) == 0 && offsetof(gm_tvv8lnu6a3ppj, f1) == 4 && offsetof(gm_tvv8lnu6a3ppj, f2) == 16, "layout of `(dst: u32, variant: u32, payload: ?Value)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tf4lk4crue8vt v0; gm_tlpcrb3vu6o2d v1; gm_tlpcrb3vu6o2d v2; gm_t1ctgp8j1v2as v3; gm_tbto4k5jg9fve v4; gm_tr6ll1dg9imrl v5; gm_t5hdm76ui2uro v6; gm_te4bkgqfi01mk v7; gm_t116nudii5c54 v8; gm_tiilmfd16v3fc v9; gm_trt0mvq732stt v10; gm_tf4lk4crue8vt v11; gm_tgroihbjsmdvm v12; gm_tihh2qes0hpd4 v13; gm_tvv8lnu6a3ppj v14; gm_tg85uffmq8b38 v15; gm_tilqfqdpj446h v16; gm_tcc1rq4n1avb2 v17; gm_tcc1rq4n1avb2 v18; gm_ttggq7ng4kp3p v19; gm_tr6ll1dg9imrl v20; gm_tcpisgbff1dqv v21; gm_t8rrrcunvsibs v22; gm_t3349g713hmcr v23; gm_t4j77n1ssj077 v24; gm_t6fp3q71vjrmk v25; gm_tkj0hg83g38nr v26; gm_tiilmfd16v3fc v27; gm_tiilmfd16v3fc v28; gm_t1s3s9ds8udn4 v29; uint32_t v30; gm_tejc6vv5sqno9 v31; gm_tf8kfhcnval78 v32; gm_thervm8j23qet v33; gm_t7b7esi3n9r90 v34; gm_tf8kfhcnval78 v35; gm_b16_8 v36; gm_tvdggnhat0k99 v37; gm_tkgci6o4gktbf v38; gm_t7dcjsiqi95h3 v39; gm_tthvfhsvm2g0s v40; gm_t7b7esi3n9r90 v41; gm_t12ib7gg43lh0 v42; } f1; } gm_t8658kcqovtpe;
_Static_assert(sizeof(gm_tkj0hg83g38nr) == 192 && _Alignof(gm_tkj0hg83g38nr) == 16 && offsetof(gm_tkj0hg83g38nr, f0) == 0 && offsetof(gm_tkj0hg83g38nr, f1) == 16, "layout of `Check`");
_Static_assert(sizeof(gm_t8658kcqovtpe) == 208 && _Alignof(gm_t8658kcqovtpe) == 16 && offsetof(gm_t8658kcqovtpe, f0) == 0 && offsetof(gm_t8658kcqovtpe, f1) == 16, "layout of `Op`");
typedef struct { gm_t8658kcqovtpe f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t8g064jsjmhum;
_Static_assert(sizeof(gm_t8g064jsjmhum) == 224 && _Alignof(gm_t8g064jsjmhum) == 16 && offsetof(gm_t8g064jsjmhum, f0) == 0 && offsetof(gm_t8g064jsjmhum, f1) == 208, "layout of `Inst`");
struct gm_fr_assert__nol4kp3 {
    gm_frame h;
    void * l0; /* lw */
    void * l1; /* e */
    gm_b16_8 l2; /* args */
    gm_b0_1 ret;
};
struct gm_fr_bits_field_cdqu5on {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_bool_ty_pn2p277 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_check_bounds_6f9s0q1 {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* index */
    gm_t7b7esi3n9r90 l2; /* len */
    gm_b0_1 ret;
};
struct gm_fr_const_id_2mlh0og {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_const_word_jjfe4s1 {
    gm_frame h;
    gm_tf8kfhcnval78 ret;
};
struct gm_fr_context_l4fgtfp {
    gm_frame h;
    gm_tig4i22alq15r l1; /* cx */
    gm_tig4i22alq15r ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_def_of_m512sbu {
    gm_frame h;
    gm_tdgfduqjheqdm l2; /* d */
    gm_tdgfduqjheqdm ret;
};
struct gm_fr_diverges_p3okmol {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_emit_q94msgt {
    gm_frame h;
    gm_t8658kcqovtpe l1; /* op */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_4g9am13 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d1l4euh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dheabhi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fooqdot {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_hh33a3d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_i0ticdn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_uvn29bg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_escape_avsr9t6 {
    gm_frame h;
    void * l0; /* lw */
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_expr_tp86bm9 {
    gm_frame h;
    gm_tbci5ospk5nnn l3; /* i */
    gm_t7b7esi3n9r90 l9; /* v */
    gm_tlg23kb3oj23s l15; /* p */
    gm_t7b7esi3n9r90 l21; /* v */
    gm_t7b7esi3n9r90 l27; /* a */
    gm_t7b7esi3n9r90 l28; /* b */
    gm_t7b7esi3n9r90 l32; /* a */
    gm_t7b7esi3n9r90 l33; /* b */
    gm_t7b7esi3n9r90 l35; /* a */
    gm_t710lsrq1m8gk l36; /* w */
    gm_t9i04n6j2d1gi l41; /* sink */
    gm_tf8kfhcnval78 l42; /* table */
    gm_t7b7esi3n9r90 l47; /* w */
    gm_t7b7esi3n9r90 l50; /* w */
    gm_t7b7esi3n9r90 l53; /* whole */
    gm_tlg23kb3oj23s l55; /* p */
    gm_tlg23kb3oj23s l57; /* p */
    gm_tlg23kb3oj23s l59; /* p */
    gm_tlg23kb3oj23s l61; /* p */
    gm_t7b7esi3n9r90 l71; /* a */
    gm_t7b7esi3n9r90 l76; /* a */
    gm_t7b7esi3n9r90 l77; /* b */
    gm_t7b7esi3n9r90 l82; /* a */
    gm_t7b7esi3n9r90 l83; /* b */
    gm_t7b7esi3n9r90 l90; /* v */
    gm_tsth9qu1dv0g3 l96; /* callee */
    gm_tllthq21h2f0k l102; /* c */
    gm_tf8kfhcnval78 l110; /* payload */
    gm_t7b7esi3n9r90 l114; /* v */
    gm_t710lsrq1m8gk l118; /* x */
    gm_tf8kfhcnval78 l120; /* v */
    gm_t7b7esi3n9r90 l122; /* val */
    gm_t7b7esi3n9r90 l126; /* val */
    gm_t7b7esi3n9r90 l132; /* v */
    gm_tf8kfhcnval78 l133; /* val */
    gm_t7b7esi3n9r90 l135; /* v */
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_exprs_r7m130e {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_extend_vbdqifj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_float_value_o4b87lc {
    gm_frame h;
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_fn_24nvriq {
    gm_frame h;
    gm_t7b7esi3n9r90 l0; /* c */
    gm_b0_1 ret;
};
struct gm_fr_fn_4qu7df3 {
    gm_frame h;
    gm_t7b7esi3n9r90 l0; /* w */
    gm_b0_1 ret;
};
struct gm_fr_fn_7esd1bh {
    gm_frame h;
    gm_tf8kfhcnval78 l0; /* msg */
    gm_b0_1 ret;
};
struct gm_fr_fn_7n9e1gg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_8a2c12b {
    gm_frame h;
    gm_tlg23kb3oj23s l1; /* at */
    gm_t7b7esi3n9r90 l2; /* v */
    gm_b0_1 ret;
};
struct gm_fr_fn_cr10fsl {
    gm_frame h;
    gm_t7b7esi3n9r90 l0; /* b */
    gm_b0_1 ret;
};
struct gm_fr_fn_j96r63t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_naf1v23 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_qp0voj9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_from_int_ofjuoqh {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* i */
    gm_tngtuiuskn938 ret;
};
struct gm_fr_get_d0bmskj {
    gm_frame h;
    void * l0; /* lw */
    void * l1; /* e */
    gm_t8588ma2cr9d7 l2; /* op */
    void * l4; /* s */
    gm_t88rcucg1b7uk l6; /* inner */
    gm_t88rcucg1b7uk l7; /* elem */
    uint64_t l9; /* esz */
    gm_tlg23kb3oj23s l11; /* seq */
    gm_t9805qtonbsag l12; /* ptr */
    gm_t7b7esi3n9r90 l13; /* len */
    gm_tlg23kb3oj23s l17; /* p */
    gm_t7b7esi3n9r90 l19; /* i */
    uint32_t l21; /* res */
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_get_pk8ncss {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_in_temp_t7gs0ds {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* v */
    uint32_t ret;
};
struct gm_fr_index_place_3gfu5dn {
    gm_frame h;
    gm_tlg23kb3oj23s l9; /* p */
    gm_t7b7esi3n9r90 l10; /* i */
    gm_tlg23kb3oj23s l13; /* p */
    gm_t7b7esi3n9r90 l14; /* ptr */
    gm_t7b7esi3n9r90 l15; /* len */
    gm_t7b7esi3n9r90 l16; /* i */
    gm_t7b7esi3n9r90 l18; /* ptr */
    gm_t7b7esi3n9r90 l19; /* i */
    gm_t7b7esi3n9r90 l22; /* ptr */
    gm_t7b7esi3n9r90 l23; /* i */
    gm_tfonjjajjj3jq ret;
};
struct gm_fr_int_bits_6bio9a8 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* i */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_is_bits_pbijkuf {
    gm_frame h;
    gm_tpautr4br7h3l l3; /* def */
    uint8_t ret;
};
struct gm_fr_is_place_expr_6llket3 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_t53at80pfdus3 ret;
};
struct gm_fr_label_3373lil {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_list_0202sdh {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_0ngbo25 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_a3ut5mo {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_gaq8h4q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_hft9rao {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nof7vfj {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_rb5mlsd {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_urufktd {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_load_go4fgkp {
    gm_frame h;
    gm_tlg23kb3oj23s l1; /* p */
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_local_place_qnf3mb2 {
    gm_frame h;
    gm_tlg23kb3oj23s ret;
};
struct gm_fr_local_target_vvq8lnf {
    gm_frame h;
    gm_t7isn7qnmqh8i ret;
};
struct gm_fr_logic_9o6bp90 {
    gm_frame h;
    void * l0; /* lw */
    void * l1; /* e */
    uint8_t l2; /* is_and */
    void * l4; /* r */
    uint32_t l5; /* res */
    gm_t7b7esi3n9r90 l6; /* a */
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_lower_rh7s5j6 {
    gm_frame h;
    gm_tdgfduqjheqdm l3; /* def */
    gm_tl905bk085r8i l4; /* lw */
    gm_tmb01slovb6mb l8; /* l */
    gm_t7b7esi3n9r90 l12; /* v */
    gm_tqh25f25b69k5 l13; /* func */
    gm_tqh25f25b69k5 ret;
};
struct gm_fr_mark_addressed_t8qojin {
    gm_frame h;
    gm_tfqmtuprvunod l5; /* x */
    gm_b0_1 ret;
};
struct gm_fr_mark_captured_lpp77bm {
    gm_frame h;
    uint32_t l2; /* depth */
    gm_b16_8 l4; /* locals */
    gm_b0_1 ret;
};
struct gm_fr_mark_root_b973vvi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_one_n667r26 {
    gm_frame h;
    gm_tfqmtuprvunod l0; /* x */
    gm_trqfvmjtt4sij l1; /* l */
    gm_b16_8 ret;
};
struct gm_fr_operand_place_cdle4ls {
    gm_frame h;
    gm_t7b7esi3n9r90 l2; /* v */
    gm_tfonjjajjj3jq ret;
};
struct gm_fr_place_oohr45n {
    gm_frame h;
    gm_t7b7esi3n9r90 l10; /* p */
    gm_tlg23kb3oj23s l13; /* p */
    gm_tfonjjajjj3jq ret;
};
struct gm_fr_project_6hpd48e {
    gm_frame h;
    gm_tlg23kb3oj23s l0; /* p */
    gm_tfqmtuprvunod l1; /* x */
    gm_trqfvmjtt4sij l2; /* proj */
    gm_tlg23kb3oj23s ret;
};
struct gm_fr_ptr_size_lig81gu {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_push_0pgacsj {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_kki5o6e {
    gm_frame h;
    gm_tfqmtuprvunod l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_ql89qc9 {
    gm_frame h;
    gm_t8g064jsjmhum l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_u46i39f {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_u8i76or {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_region_q7ivn7p {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* saved */
    gm_b16_8 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5hl8984 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5l0p1mi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ddqa9t6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_q7kpg21 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_tsagih4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_result_of_9m0s9vd {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_synthetic_t3b2kd0 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_temp_lneuo24 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_ggopu3h {
    gm_frame h;
    gm_t7b7esi3n9r90 ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_visit_terhk74 {
    gm_frame h;
    gm_closure l1; /* f */
    gm_b0_1 ret;
};
struct gm_fr_word_1sfojus {
    gm_frame h;
    gm_tf8kfhcnval78 ret;
};
struct gm_fr_zero_sln4lkh {
    gm_frame h;
    gm_t7b7esi3n9r90 ret;
};
inline __attribute__((aligned(4))) gm_b0_1 gm_f_assert__nol4kp3(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_assert__nol4kp3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_bits_field_cdqu5on(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_block_iujbbjb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_block_iujbbjb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_bounds_6f9s0q1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_check_bounds_6f9s0q1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_id_2mlh0og(void * a0, gm_cseahvg8v7p0vs a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) void gm_f_const_word_jjfe4s1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_const_word_jjfe4s1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_context_l4fgtfp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_context_l4fgtfp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_def_of_m512sbu(void *gm_out, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_diverges_p3okmol(void * a0, void * a1);
__attribute__((aligned(4))) uint32_t gm_f_elide_checks_s9bgk65(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint32_t gm_f_elide_checks_s9bgk65_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_else_expr_lrum9ir(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_else_expr_lrum9ir_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_q94msgt(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_q94msgt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_4g9am13(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d1l4euh(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fooqdot(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hh33a3d(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_i0ticdn(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_uvn29bg(void);
__attribute__((aligned(4))) void gm_f_escape_avsr9t6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_escape_avsr9t6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_expr_tp86bm9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_expr_tp86bm9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_exprs_r7m130e(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_exprs_r7m130e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vbdqifj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vbdqifj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint16_t gm_f_f16_bits_2us9irg(double a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_8gjlcrm(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_float_value_o4b87lc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, double a2);
__attribute__((aligned(4))) void gm_f_float_value_o4b87lc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, double a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_24nvriq(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_4qu7df3(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_7esd1bh(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_7n9e1gg(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_8a2c12b(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_cr10fsl(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_j96r63t(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_naf1v23(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_qp0voj9(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_for_each_child_fm49s73(void * a0, gm_closure a1);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_get_d0bmskj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t8588ma2cr9d7 a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_get_d0bmskj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t8588ma2cr9d7 a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_get_mk00hfd(void *gm_out, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_pk8ncss(void * a0, gm_trlabqsjjp0ds a1);
__attribute__((aligned(4))) void gm_f_if_expr_bsdi44h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_if_expr_bsdi44h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) uint32_t gm_f_in_temp_t7gs0ds(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) uint32_t gm_f_in_temp_t7gs0ds_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_41b084m(gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_index_place_3gfu5dn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, uint8_t a4);
__attribute__((aligned(4))) void gm_f_index_place_3gfu5dn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, uint8_t a4);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_int_bits_6bio9a8(const void * a0);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_bits_pbijkuf(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_nullable_pointer_nkie06s(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_place_expr_6llket3(void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint32_t gm_f_label_3373lil(void * a0);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0ngbo25(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0ngbo25_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_a3ut5mo(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_a3ut5mo_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_gaq8h4q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_gaq8h4q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hft9rao(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_hft9rao_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_rb5mlsd(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_rb5mlsd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_urufktd(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_urufktd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_load_go4fgkp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_load_go4fgkp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) void gm_f_local_place_qnf3mb2(void *gm_out, uint32_t a0);
__attribute__((aligned(4))) gm_tlg23kb3oj23s gm_f_local_place_qnf3mb2_c(uint32_t a0);
inline __attribute__((aligned(4))) void gm_f_local_target_vvq8lnf(void *gm_out, void * a0, gm_te9hrk0u35rev a1);
__attribute__((aligned(4))) void gm_f_logic_9o6bp90(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, void * a3, void * a4);
__attribute__((aligned(4))) void gm_f_logic_9o6bp90_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, void * a3, void * a4);
__attribute__((aligned(4))) void gm_f_loop_expr_k6v92f2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_loop_expr_k6v92f2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_loop_labels_uvqimfl(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_lower_rh7s5j6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_lower_rh7s5j6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_mark_addressed_t8qojin(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_mark_captured_lpp77bm(void * a0, uint32_t a1, uint32_t a2, uint32_t a3, gm_b16_8 a4);
inline __attribute__((aligned(4))) void gm_f_mark_root_b973vvi(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_match_expr_rfas5u2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_match_expr_rfas5u2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_n667r26(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_n667r26_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_operand_place_cdle4ls(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_operand_place_cdle4ls_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint64_t gm_f_payload_off_o6q9s7n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint64_t gm_f_payload_off_o6q9s7n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_place_oohr45n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_place_oohr45n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_project_6hpd48e(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_project_6hpd48e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_size_lig81gu(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_size_lig81gu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kki5o6e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kki5o6e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ql89qc9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ql89qc9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u46i39f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u46i39f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u8i76or(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u8i76or_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_region_q7ivn7p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_region_q7ivn7p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5hl8984(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5hl8984_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5l0p1mi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5l0p1mi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q7kpg21(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q7kpg21_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tsagih4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tsagih4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_result_of_9m0s9vd(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_root_local_40frg7f(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_slice_dup5j25(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_slice_dup5j25_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) uint32_t gm_f_synthetic_t3b2kd0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_synthetic_t3b2kd0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_lneuo24(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_lneuo24_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) double gm_f_to_f64_4avhrht(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) double gm_f_to_f64_4avhrht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_try_expr_2gjs5f7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_try_expr_2gjs5f7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_unit_ggopu3h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_unit_ggopu3h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_visit_terhk74(void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_with_expr_g16bcnu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_with_expr_g16bcnu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_word_1sfojus(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_word_1sfojus_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2);
inline __attribute__((aligned(4))) void gm_f_zero_sln4lkh(void *gm_out, gm_csguankko4lmhd a0);
__attribute__((aligned(4))) gm_t7b7esi3n9r90 gm_f_zero_sln4lkh_c(gm_csguankko4lmhd a0);
extern const gm_cp0utnbgndu_t gm_cp0utnbgndu[1] __attribute__((aligned(8)));
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src273937kcgkuc[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srccujoh2vgr9aq[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclv0dcbbfhves[];
extern const char gm_srcrgc9bkquf6nr[];
inline __attribute__((aligned(4))) gm_b0_1 gm_f_assert__nol4kp3(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_assert__nol4kp3 F;
    gm_b16_8 gm_l3; /* body */
    GM_STACK_CHECK(&F, 316u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    void * t2 = F.l0;
    gm_closure t3 = ((gm_closure){(void *)gm_f_fn_24nvriq, (void *)&F.h, cx});
    gm_b16_8 t4 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t4;
    void * t5 = F.l0;
    gm_b16_8 t6 = gm_l3;
    void * t7 = F.l1;
    gm_tl874t2atnlh3 t8 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t7) + 72));
    gm_t8658kcqovtpe t9;
    memset(&t9, 0, sizeof t9);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)36ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t6);
    gm_b0_1 t10 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t5, &t9, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_assert__nol4kp3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_assert__nol4kp3 F;
    gm_b16_8 gm_l3; /* body */
    GM_STACK_CHECK(&F, 316u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    void * t2 = F.l0;
    gm_closure t3 = ((gm_closure){(void *)gm_f_fn_24nvriq, (void *)&F.h, cx});
    gm_b16_8 t4 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t4;
    void * t5 = F.l0;
    gm_b16_8 t6 = gm_l3;
    void * t7 = F.l1;
    gm_tl874t2atnlh3 t8 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t7) + 72));
    gm_t8658kcqovtpe t9;
    memset(&t9, 0, sizeof t9);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)36ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t6);
    gm_b0_1 t10 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t5, &t9, t8);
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
inline __attribute__((aligned(4))) uint8_t gm_f_bits_field_cdqu5on(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bits_field_cdqu5on F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    void * gm_l2; /* base */
    GM_STACK_CHECK_SHALLOW(&F, 67u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    {
        {
            void * t4 = gm_l1;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)19ULL));
            if (!t6) {
                goto gm_lb2;
            }
            void * t7 = GM_LD(void *, ((((uint8_t *)t4) + 8) + 8));
            gm_l2 = t7;
            void * t8 = gm_l0;
            void * t9 = gm_l2;
            gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t9));
            uint8_t t11 = gm_f_is_bits_pbijkuf(t8, GM_CONV(gm_csguankko4lmhd, t10));
            F.ret = t11;
            goto gm_fret;
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l3 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t12 = gm_l3;
    F.ret = t12;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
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
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t3);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_id_2mlh0og(void * a0, gm_cseahvg8v7p0vs a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_const_id_2mlh0og F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 2232);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l2;
    gm_trlabqsjjp0ds t6;
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t6 + 12), t5);
    gm_t9805qtonbsag t7 = gm_f_get_pk8ncss(t3, t6);
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) void gm_f_def_of_m512sbu(void *gm_out, void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_def_of_m512sbu F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tdn4erebgflsv gm_l3;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = (void *)(((uint8_t *)t4) + 2288);
                uint32_t t6 = gm_l1;
                gm_f_get_mk00hfd((void *)&gm_l3, t5, t6);
            }
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[64] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 64);
            }
            {
                memmove(gm_out, ((uint8_t *)&F.l2), 64);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 440));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 440) + 8));
    uint32_t t11 = gm_l1;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srclv0dcbbfhves, 642, 12);
    memmove(gm_out, (((uint8_t *)t9) + (uintptr_t)t11 * 64), 64);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_diverges_p3okmol(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_diverges_p3okmol F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    GM_STACK_CHECK_SHALLOW(&F, 168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    void * t5 = gm_l1;
    gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t5));
    gm_t53at80pfdus3 t7;
    gm_f_kind_jcnt4hm((void *)&t7, t4, GM_CONV(gm_csguankko4lmhd, t6));
    uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&t7) + 0));
    uint8_t t9 = (uint8_t)((t8 == ((uint8_t)5ULL)));
    gm_t53at80pfdus3 t10;
    memset(&t10, 0, sizeof t10);
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)5ULL));
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_q94msgt(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_emit_q94msgt F;
    void * gm_l0; /* lw */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 480u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        void * t3 = (void *)(((uint8_t *)t2) + 96);
        gm_tl874t2atnlh3 t4 = gm_l2;
        gm_t8658kcqovtpe t5 = GM_LD(gm_t8658kcqovtpe, ((uint8_t *)&F.l1));
        gm_t8g064jsjmhum t6;
        GM_ST(uint32_t, (uint8_t *)&t6 + 220, 0);
        GM_ST(gm_t8658kcqovtpe, ((uint8_t *)&t6 + 0), t5);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 208), t4);
        gm_b0_1 t7 = gm_f_push_ql89qc9((void *)NULL, cx, NULL, t3, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_q94msgt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_emit_q94msgt F;
    void * gm_l0; /* lw */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 480u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    {
        void * t2 = gm_l0;
        void * t3 = (void *)(((uint8_t *)t2) + 96);
        gm_tl874t2atnlh3 t4 = gm_l2;
        gm_t8658kcqovtpe t5 = GM_LD(gm_t8658kcqovtpe, ((uint8_t *)&F.l1));
        gm_t8g064jsjmhum t6;
        GM_ST(uint32_t, (uint8_t *)&t6 + 220, 0);
        GM_ST(gm_t8658kcqovtpe, ((uint8_t *)&t6 + 0), t5);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 208), t4);
        gm_b0_1 t7 = gm_f_push_ql89qc9_sso7d0d((void *)NULL, cx, NULL, t3, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_4g9am13(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_4g9am13 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)16ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_srcf5u59b6eh8ac, 97, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
    if (!t3) gm_trap("unwrap of null", gm_srcf5u59b6eh8ac, 97, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d1l4euh(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_d1l4euh F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 20)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dheabhi F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)16ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_srcf5u59b6eh8ac, 97, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fooqdot(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fooqdot F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_srcf5u59b6eh8ac, 97, 10);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hh33a3d(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_hh33a3d F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_i0ticdn(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_i0ticdn F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)8ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_srcf5u59b6eh8ac, 97, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_uvn29bg(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_uvn29bg F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)16ULL));
    gm_l1 = t2;
    uint8_t t3 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (!t3) gm_trap("unwrap of null", gm_srcf5u59b6eh8ac, 97, 10);
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l0 = t4;
    void * t5 = gm_l0;
    uint64_t t6 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 224)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vbdqifj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_vbdqifj F;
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
        gm_b0_1 t16 = gm_f_regrow_5l0p1mi((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 80)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 80);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vbdqifj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_vbdqifj F;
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
        gm_b0_1 t16 = gm_f_regrow_5l0p1mi_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 80)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 80);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 80)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_j96r63t(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_j96r63t F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_closure t3 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_visit_terhk74 *)((&F.h)->up))->l1));
    gm_f_visit_terhk74(t2, t3);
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
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_int_ofjuoqh F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l0));
    gm_tbci5ospk5nnn t3;
    gm_f_one_08qg1op((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tngtuiuskn938 *)gm_out) + 0), t2);
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tngtuiuskn938 *)gm_out) + 48), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_int_ofjuoqh F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l0));
    gm_tbci5ospk5nnn t3;
    gm_f_one_08qg1op_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tngtuiuskn938 *)gm_out) + 0), t2);
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tngtuiuskn938 *)gm_out) + 48), t3);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_pk8ncss(void * a0, gm_trlabqsjjp0ds a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_pk8ncss F;
    void * gm_l0; /* m */
    gm_trlabqsjjp0ds gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 157u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_8gjlcrm(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_t9805qtonbsag t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 141, 12);
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 24) + 20));
    gm_t9805qtonbsag t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[4] = 1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_int_bits_6bio9a8(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_int_bits_6bio9a8 F;
    GM_STACK_CHECK_SHALLOW(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    unsigned __int128 t2 = gm_f_bits128_jigkui4(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    uint64_t t3 = (uint64_t)t2;
    gm_tf5srh4mp4b3i t4;
    GM_ST(uint8_t, (uint8_t *)&t4 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t4 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t4 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t4), t3);
    ((uint8_t *)&t4)[8] = 1;
    F.ret = t4;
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 155, 54);
    memmove(gm_out, (((uint8_t *)t3) + (uintptr_t)t5 * 56), 56);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint32_t gm_f_label_3373lil(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_label_3373lil F;
    void * gm_l0; /* lw */
    GM_STACK_CHECK_SHALLOW(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 136));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srccujoh2vgr9aq, 77, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 136), t7);
    void * t8 = gm_l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 136));
    uint32_t x12 = t9;
    uint32_t r10 = (uint32_t)(x12 - ((uint32_t)1ULL)); bool o11 = r10 > x12;
    if (o11) gm_trap("integer overflow in `-`", gm_srccujoh2vgr9aq, 78, 12);
    uint32_t t13 = r10;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_list_0202sdh(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi();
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
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi();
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
inline __attribute__((aligned(4))) void gm_f_list_0ngbo25(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0ngbo25 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_uvn29bg();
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
inline __attribute__((aligned(4))) void gm_f_list_0ngbo25_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0ngbo25 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_uvn29bg();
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
inline __attribute__((aligned(4))) void gm_f_list_a3ut5mo(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_a3ut5mo F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fooqdot();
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
inline __attribute__((aligned(4))) void gm_f_list_a3ut5mo_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_a3ut5mo F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fooqdot();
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
inline __attribute__((aligned(4))) void gm_f_list_gaq8h4q(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_gaq8h4q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d1l4euh();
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
inline __attribute__((aligned(4))) void gm_f_list_gaq8h4q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_gaq8h4q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d1l4euh();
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
inline __attribute__((aligned(4))) void gm_f_list_hft9rao(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hft9rao F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_4g9am13();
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
inline __attribute__((aligned(4))) void gm_f_list_hft9rao_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_hft9rao F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_4g9am13();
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
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nof7vfj F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rcd2jln();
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
inline __attribute__((aligned(4))) void gm_f_list_rb5mlsd(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_rb5mlsd F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_hh33a3d();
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
inline __attribute__((aligned(4))) void gm_f_list_rb5mlsd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_rb5mlsd F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_hh33a3d();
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
inline __attribute__((aligned(4))) void gm_f_list_urufktd(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_urufktd F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_i0ticdn();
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
inline __attribute__((aligned(4))) void gm_f_list_urufktd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_urufktd F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_i0ticdn();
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
inline __attribute__((aligned(4))) void gm_f_local_place_qnf3mb2(void *gm_out, uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_local_place_qnf3mb2 F;
    uint32_t gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
    gm_tu78tssgij60g t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t4 + 8), t2);
    GM_ST(gm_tu78tssgij60g, ((uint8_t *)&(*(gm_tlg23kb3oj23s *)gm_out) + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tlg23kb3oj23s *)gm_out) + 40), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_local_target_vvq8lnf(void *gm_out, void * a0, gm_te9hrk0u35rev a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_local_target_vvq8lnf F;
    void * gm_l0; /* lw */
    gm_te9hrk0u35rev gm_l1; /* t */
    uint32_t gm_l2; /* tl */
    GM_STACK_CHECK_SHALLOW(&F, 71u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t7isn7qnmqh8i gm_l3;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)0ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
            uint8_t t7 = ((t6 == ((uint32_t)0ULL)));
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, ((((uint8_t *)&gm_l1) + 4) + 4));
            gm_l2 = t8;
            void * t9 = gm_l0;
            uint32_t t10 = gm_l2;
            gm_f_loop_labels_uvqimfl((void *)&(*(gm_t7isn7qnmqh8i *)gm_out), t9, t10);
            goto gm_fdone;
            gm_l3 = GM_ZERO(gm_t7isn7qnmqh8i);
            goto gm_lb1;
        }
gm_lb2:;
        memset(&(*(gm_t7isn7qnmqh8i *)gm_out), 0, sizeof (*(gm_t7isn7qnmqh8i *)gm_out));
        goto gm_fdone;
        gm_l3 = GM_ZERO(gm_t7isn7qnmqh8i);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l3), 24);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_mark_root_b973vvi(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mark_root_b973vvi F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    uint32_t gm_l2; /* l */
    GM_STACK_CHECK(&F, 122u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t9805qtonbsag gm_l3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = gm_l1;
    gm_t9805qtonbsag t5 = gm_f_root_local_40frg7f(t3, t4);
    gm_l3 = t5;
    uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
    if (t6) {
        uint32_t t7 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
        gm_l2 = t7;
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint32_t t8 = gm_l2;
    uint64_t t9 = (uint64_t)t8;
    void * t10 = gm_l0;
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t10) + 16) + 8));
    uint8_t t12 = (t9 < t11);
    if (t12) {
        void * t13 = gm_l0;
        void * t14 = GM_LD(void *, (((uint8_t *)t13) + 16));
        uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 16) + 8));
        uint32_t t16 = gm_l2;
        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srccujoh2vgr9aq, 700, 35);
        GM_ST(uint8_t, ((((uint8_t *)t14) + (uintptr_t)t16 * 32) + 25), ((uint8_t)1));
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_n667r26(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_one_n667r26 F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_hft9rao((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_push_kki5o6e((void *)NULL, cx, NULL, t3, &(*(gm_tfqmtuprvunod *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_n667r26_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_one_n667r26 F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_hft9rao_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_push_kki5o6e_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tfqmtuprvunod *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_size_lig81gu(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_ptr_size_lig81gu F;
    void * gm_l0; /* lw */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbccvikg6b96e gm_l1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_t88rcucg1b7uk t7 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_layout_a5ovnrm((void *)&gm_l1, (void *)NULL, cx, NULL, t3, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t8 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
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
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_size_lig81gu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_ptr_size_lig81gu F;
    void * gm_l0; /* lw */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbccvikg6b96e gm_l1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    void * t6 = (void *)(((uint8_t *)t5) + 8);
    gm_t88rcucg1b7uk t7 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l1, (void *)NULL, cx, NULL, t3, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t8 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)&F.l1), 48);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t21);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)&F.l1), 48);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t21);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_push_k3l9nic F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_rcd2jln();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j4iu2lk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t88rcucg1b7uk t15 = gm_l1;
    GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_push_k3l9nic F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_rcd2jln();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j4iu2lk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t88rcucg1b7uk t15 = gm_l1;
    GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kki5o6e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_kki5o6e F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_4g9am13();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5l0p1mi((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)a1), 80);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 80)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t21);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kki5o6e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_kki5o6e F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_4g9am13();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5l0p1mi_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)a1), 80);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 80)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t21);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ql89qc9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_ql89qc9 F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_uvn29bg();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5hl8984((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 224), ((uint8_t *)a1), 224);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 224)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t21);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ql89qc9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_ql89qc9 F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_uvn29bg();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5hl8984_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 224), ((uint8_t *)a1), 224);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 224)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t21);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u46i39f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_u46i39f F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_i0ticdn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_q7kpg21((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)a1), 40);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t21);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u46i39f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_u46i39f F;
    void * gm_l0; /* l */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_i0ticdn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_q7kpg21_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)a1), 40);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t21);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u8i76or(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_u8i76or F;
    void * gm_l0; /* l */
    gm_t0o0svomecjg6 gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_fooqdot();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_tsagih4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)a1), 32);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t21);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_u8i76or_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_u8i76or F;
    void * gm_l0; /* l */
    gm_t0o0svomecjg6 gm_l1; /* x */
    uint64_t gm_l2; /* n */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l2 = t3;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 16));
    uint64_t t6 = gm_l2;
    uint8_t t7 = ((t5 == t6));
    if (t7) {
        void * t8 = gm_l0;
        gm_b16_8 t9 = gm_f_empty_slice_fooqdot();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_tsagih4_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)a1), 32);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t21);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_region_q7ivn7p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1) {
    struct gm_fr_region_q7ivn7p F;
    void * gm_l0; /* lw */
    gm_closure gm_l1; /* body */
    gm_b16_8 gm_l3; /* out */
    GM_STACK_CHECK(&F, 240u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t2) + 96), 40);
    }
    {
        void * t3 = gm_l0;
        gm_trqfvmjtt4sij t4;
        gm_f_list_0ngbo25((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t3) + 96), t4);
    }
    gm_closure t5 = gm_l1;
    gm_closure t6 = t5;
    gm_node *ccx7 = t6.cx;
    void * t8 = t6.code;
    gm_b0_1 t9;
    if (GM_PTR_TAGGED(t8)) {
        ((void (*)(void))GM_PTR_UNTAG(t8))();
    } else {
        t9 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *))t8)(t6.env, ccx7, NULL);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 96));
    gm_l3 = t11;
    {
        void * t12 = gm_l0;
        memmove((((uint8_t *)t12) + 96), ((uint8_t *)&F.l2), 40);
    }
    gm_b16_8 t13 = gm_l3;
    F.ret = t13;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5hl8984(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5hl8984 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)224ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5hl8984_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5hl8984 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)224ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5l0p1mi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5l0p1mi F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5l0p1mi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5l0p1mi F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j4iu2lk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j4iu2lk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q7kpg21(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_q7kpg21 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_q7kpg21_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_q7kpg21 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tsagih4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_tsagih4 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)32ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tsagih4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_tsagih4 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)32ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_result_of_9m0s9vd(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_result_of_9m0s9vd F;
    void * gm_l0; /* lw */
    uint32_t gm_l1; /* tl */
    GM_STACK_CHECK_SHALLOW(&F, 101u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 192) + 8));
    uint8_t t6 = (t3 >= t5);
    if (t6) {
        gm_t9805qtonbsag t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 192));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 192) + 8));
    uint32_t t11 = gm_l1;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_src273937kcgkuc, 269, 12);
    gm_t9805qtonbsag t12 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t9) + (uintptr_t)t11 * 8));
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_temp_lneuo24(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_temp_lneuo24 F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 56);
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 56) + 8));
    uint64_t x10 = t7;
    uint64_t r8 = (uint64_t)(x10 - ((uint64_t)1ULL)); bool o9 = r8 > x10;
    if (o9) gm_trap("integer overflow in `-`", gm_srccujoh2vgr9aq, 73, 13);
    uint64_t t11 = r8;
    if (!((uint64_t)(t11) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 73, 12);
    uint32_t t12 = (uint32_t)t11;
    F.ret = t12;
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
inline __attribute__((aligned(4))) uint32_t gm_f_temp_lneuo24_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_temp_lneuo24 F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 56);
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 56) + 8));
    uint64_t x10 = t7;
    uint64_t r8 = (uint64_t)(x10 - ((uint64_t)1ULL)); bool o9 = r8 > x10;
    if (o9) gm_trap("integer overflow in `-`", gm_srccujoh2vgr9aq, 73, 13);
    uint64_t t11 = r8;
    if (!((uint64_t)(t11) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 73, 12);
    uint32_t t12 = (uint32_t)t11;
    F.ret = t12;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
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
    gm_t88rcucg1b7uk t9 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t8);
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
inline __attribute__((aligned(4))) void gm_f_unit_ggopu3h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_ggopu3h F;
    void * gm_l0; /* lw */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t5));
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
inline __attribute__((aligned(4))) void gm_f_unit_ggopu3h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_ggopu3h F;
    void * gm_l0; /* lw */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t5));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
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
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t3);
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
inline __attribute__((aligned(4))) void gm_f_visit_terhk74(void * a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_visit_terhk74 F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_closure t2 = F.l1;
    void * t3 = gm_l0;
    gm_closure t4 = t2;
    gm_node *ccx5 = t4.cx;
    void * t6 = t4.code;
    gm_b0_1 t7;
    if (GM_PTR_TAGGED(t6)) {
        ((void (*)(void *))GM_PTR_UNTAG(t6))(t3);
    } else {
        t7 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, void *))t6)(t4.env, ccx5, NULL, t3);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = gm_l0;
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_j96r63t, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t8, t9);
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
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_zero_sln4lkh(void *gm_out, gm_csguankko4lmhd a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_zero_sln4lkh F;
    gm_t88rcucg1b7uk gm_l0; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 8u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_t88rcucg1b7uk, a0);
    gm_t88rcucg1b7uk t2 = gm_l0;
    memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)3ULL));
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t2);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_assert__nol4kp3(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_assert__nol4kp3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
extern __attribute__((aligned(4))) uint8_t gm_f_bits_field_cdqu5on(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_bounds_6f9s0q1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_check_bounds_6f9s0q1 F;
    void * gm_l0; /* lw */
    gm_tl874t2atnlh3 gm_l3; /* span */
    GM_STACK_CHECK(&F, 656u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 232));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srccujoh2vgr9aq, 676, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 232), t7);
    {
        void * t8 = gm_l0;
        gm_t7b7esi3n9r90 t9 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)a1));
        gm_t7b7esi3n9r90 t10 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l2));
        gm_tthvfhsvm2g0s t11;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t11 + 0), t9);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t11 + 48), t10);
        gm_tkj0hg83g38nr t12;
        memset(&t12, 0, sizeof t12);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tthvfhsvm2g0s, ((uint8_t *)&t12 + 16), t11);
        gm_tl874t2atnlh3 t13 = gm_l3;
        gm_t8658kcqovtpe t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)26ULL));
        GM_ST(gm_tkj0hg83g38nr, ((uint8_t *)&t14 + 16), t12);
        gm_b0_1 t15 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t8, &t14, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_check_bounds_6f9s0q1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_check_bounds_6f9s0q1 F;
    void * gm_l0; /* lw */
    gm_tl874t2atnlh3 gm_l3; /* span */
    GM_STACK_CHECK(&F, 656u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 232));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srccujoh2vgr9aq, 676, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 232), t7);
    {
        void * t8 = gm_l0;
        gm_t7b7esi3n9r90 t9 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)a1));
        gm_t7b7esi3n9r90 t10 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l2));
        gm_tthvfhsvm2g0s t11;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t11 + 0), t9);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t11 + 48), t10);
        gm_tkj0hg83g38nr t12;
        memset(&t12, 0, sizeof t12);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tthvfhsvm2g0s, ((uint8_t *)&t12 + 16), t11);
        gm_tl874t2atnlh3 t13 = gm_l3;
        gm_t8658kcqovtpe t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t14 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)26ULL));
        GM_ST(gm_tkj0hg83g38nr, ((uint8_t *)&t14 + 16), t12);
        gm_b0_1 t15 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t8, &t14, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) void gm_f_const_word_jjfe4s1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_const_word_jjfe4s1 F;
    void * gm_l0; /* lw */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* id */
    void * gm_l4; /* cell */
    unsigned __int128 gm_l5; /* x */
    uint8_t gm_l6; /* sg */
    uint8_t gm_l7; /* signed */
    uint32_t gm_l8; /* w */
    uint64_t gm_l9; /* bits */
    uint8_t gm_l10; /* b */
    double gm_l11; /* x */
    GM_STACK_CHECK(&F, 933u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l12;
    gm_tf8kfhcnval78 gm_l13;
    gm_t53at80pfdus3 gm_l14;
    gm_tbccvikg6b96e gm_l15;
    uint64_t gm_l16;
    gm_tf8kfhcnval78 gm_l17;
    gm_t53at80pfdus3 gm_l18;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    gm_tl874t2atnlh3 t19 = gm_l1;
    gm_t88rcucg1b7uk t20 = gm_l2;
    gm_t9805qtonbsag t21 = gm_f_const_id_2mlh0og(t18, GM_CONV(gm_cseahvg8v7p0vs, t19), GM_CONV(gm_csguankko4lmhd, t20));
    gm_l12 = t21;
    uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
    if (t22) {
        uint32_t t23 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
        gm_l3 = t23;
    } else {
        memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
        goto gm_fdone;
    }
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, ((uint8_t *)t24));
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 2192));
    uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t25) + 2192) + 8));
    uint32_t t28 = gm_l3;
    uint64_t t29 = (uint64_t)t28;
    if ((uintptr_t)t29 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t29, t27, gm_srccujoh2vgr9aq, 162, 13);
    uint8_t t30 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t26) + (uintptr_t)t29 * 88) + 80)) != 0);
    if (t30) {
        void * t31 = GM_LD(void *, ((((uint8_t *)t26) + (uintptr_t)t29 * 88) + 80));
        gm_l4 = t31;
    } else {
        memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
        goto gm_fdone;
    }
    void * t32 = gm_l4;
    {
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t32) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)0ULL));
            if (!t34) {
                goto gm_lb2;
            }
            unsigned __int128 t35 = GM_LD(unsigned __int128, (((uint8_t *)t32) + 16));
            gm_l5 = t35;
            {
                void * t36 = gm_l0;
                void * t37 = GM_LD(void *, ((uint8_t *)t36));
                void * t38 = (void *)(((uint8_t *)t37) + 8);
                gm_t88rcucg1b7uk t39 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l14, t38, GM_CONV(gm_csguankko4lmhd, t39));
            }
            {
                {
                    uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                    uint8_t t41 = (uint8_t)(t40 == ((uint8_t)0ULL));
                    if (!t41) {
                        goto gm_lb4;
                    }
                    uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 8));
                    gm_l6 = t42;
                    uint8_t t43 = gm_l6;
                    gm_l7 = t43;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)2ULL));
                    if (!t45) {
                        goto gm_lb5;
                    }
                    gm_l7 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    gm_l7 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 166, 23);
            }
gm_lb3:;
            {
                void * t46 = gm_l0;
                void * t47 = GM_LD(void *, ((uint8_t *)t46));
                gm_t88rcucg1b7uk t48 = gm_l2;
                gm_f_layout_a5ovnrm((void *)&gm_l15, (void *)NULL, cx, NULL, t47, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint64_t t49 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
            uint64_t r50; bool o51 = __builtin_mul_overflow(((uint64_t)8ULL), t49, &r50);
            if (o51) gm_trap("integer overflow in `*`", gm_srccujoh2vgr9aq, 171, 19);
            uint64_t t52 = r50;
            if (!((uint64_t)(t52) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 171, 18);
            uint32_t t53 = (uint32_t)t52;
            gm_l8 = t53;
            uint32_t t54 = gm_l8;
            uint8_t t55 = (t54 > ((uint32_t)64ULL));
            if (t55) {
                memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
                goto gm_fdone;
            }
            unsigned __int128 t56 = gm_l5;
            uint64_t t57 = (uint64_t)t56;
            gm_l9 = t57;
            {
                {
                    uint8_t t58 = gm_l7;
                    if (!t58) {
                        goto gm_lb8;
                    }
                    uint32_t t59 = gm_l8;
                    uint8_t t60 = (t59 < ((uint32_t)64ULL));
                    if (!t60) {
                        goto gm_lb8;
                    }
                    uint64_t t61 = gm_l9;
                    uint32_t t62 = gm_l8;
                    uint32_t x65 = t62;
                    uint32_t r63 = (uint32_t)(x65 - ((uint32_t)1ULL)); bool o64 = r63 > x65;
                    if (o64) gm_trap("integer overflow in `-`", gm_srccujoh2vgr9aq, 174, 48);
                    uint32_t t66 = r63;
                    unsigned __int128 n67 = (unsigned __int128)t66;
                    if (n67 >= 64) gm_trap_shift((uint64_t)n67, "u64", gm_srccujoh2vgr9aq, 174, 39);
                    uint64_t t68 = (uint64_t)(t61 >> (int)n67);
                    uint64_t t69 = (uint64_t)(t68 & ((uint64_t)1ULL));
                    uint8_t t70 = ((t69 == ((uint64_t)1ULL)));
                    if (!t70) {
                        goto gm_lb8;
                    }
                    uint64_t t71 = gm_l9;
                    uint64_t t72 = (uint64_t)~((uint64_t)0ULL);
                    uint32_t t73 = gm_l8;
                    unsigned __int128 n74 = (unsigned __int128)t73;
                    if (n74 >= 64) gm_trap_shift((uint64_t)n74, "u64", gm_srccujoh2vgr9aq, 174, 75);
                    uint64_t t75 = (uint64_t)((uint64_t)t72 << (int)n74);
                    uint64_t t76 = (uint64_t)(t71 | t75);
                    gm_l9 = t76;
                    goto gm_lb7;
                }
gm_lb8:;
            }
gm_lb7:;
            {
                void * t77 = gm_l0;
                gm_t88rcucg1b7uk t78 = gm_l2;
                uint64_t t79 = gm_l9;
                gm_f_word_1sfojus((void *)&gm_l13, (void *)NULL, cx, NULL, t77, t78, t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)t32) + 0));
            uint8_t t81 = (uint8_t)(t80 == ((uint8_t)2ULL));
            if (!t81) {
                goto gm_lb9;
            }
            uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)t32) + 16));
            gm_l10 = t82;
            void * t83 = gm_l0;
            gm_t88rcucg1b7uk t84 = gm_l2;
            uint8_t t85 = gm_l10;
            if (t85) {
                gm_l16 = ((uint64_t)1ULL);
            } else {
                gm_l16 = ((uint64_t)0ULL);
            }
            uint64_t t86 = gm_l16;
            gm_f_word_1sfojus((void *)&gm_l13, (void *)NULL, cx, NULL, t83, t84, t86);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)t32) + 0));
            uint8_t t88 = (uint8_t)(t87 == ((uint8_t)1ULL));
            if (!t88) {
                goto gm_lb10;
            }
            double t89 = GM_LD(double, (((uint8_t *)t32) + 16));
            gm_l11 = t89;
            {
                void * t90 = gm_l0;
                void * t91 = GM_LD(void *, ((uint8_t *)t90));
                void * t92 = (void *)(((uint8_t *)t91) + 8);
                gm_t88rcucg1b7uk t93 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l18, t92, GM_CONV(gm_csguankko4lmhd, t93));
            }
            {
                {
                    uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t95 = (uint8_t)(t94 == ((uint8_t)3ULL));
                    if (!t95) {
                        goto gm_lb12;
                    }
                    uint16_t t96 = GM_LD(uint16_t, (((uint8_t *)&gm_l18) + 8));
                    uint8_t t97 = ((t96 == ((uint16_t)32ULL)));
                    if (!t97) {
                        goto gm_lb12;
                    }
                    {
                        gm_t88rcucg1b7uk t98 = gm_l2;
                        double t99 = gm_l11;
                        float t100 = (float)((double)t99);
                        uint32_t t101;
                        memset(&t101, 0, sizeof t101); memcpy(&t101, ((uint8_t *)&t100), sizeof t101 < 4 ? sizeof t101 : 4);
                        uint64_t t102 = (uint64_t)t101;
                        gm_tfbnciphf3261 t103;
                        GM_ST(uint32_t, (uint8_t *)&t103 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t103 + 0), t98);
                        GM_ST(uint64_t, ((uint8_t *)&t103 + 8), t102);
                        gm_t7b7esi3n9r90 t104;
                        GM_ST(uint8_t, (uint8_t *)&t104 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t104 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t104 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t104 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t104 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t104 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t104 + 16), t103);
                        GM_ST(uint8_t, (uint8_t *)&gm_l17 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l17 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l17 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l17 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&gm_l17), t104);
                        ((uint8_t *)&gm_l17)[48] = 1;
                    }
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t106 = (uint8_t)(t105 == ((uint8_t)3ULL));
                    if (!t106) {
                        goto gm_lb13;
                    }
                    uint16_t t107 = GM_LD(uint16_t, (((uint8_t *)&gm_l18) + 8));
                    uint8_t t108 = ((t107 == ((uint16_t)64ULL)));
                    if (!t108) {
                        goto gm_lb13;
                    }
                    {
                        gm_t88rcucg1b7uk t109 = gm_l2;
                        double t110 = gm_l11;
                        uint64_t t111;
                        memset(&t111, 0, sizeof t111); memcpy(&t111, ((uint8_t *)&t110), sizeof t111 < 8 ? sizeof t111 : 8);
                        gm_tfbnciphf3261 t112;
                        GM_ST(uint32_t, (uint8_t *)&t112 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t112 + 0), t109);
                        GM_ST(uint64_t, ((uint8_t *)&t112 + 8), t111);
                        gm_t7b7esi3n9r90 t113;
                        GM_ST(uint8_t, (uint8_t *)&t113 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t113 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t113 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t113 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t113 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t113 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t113 + 16), t112);
                        GM_ST(uint8_t, (uint8_t *)&gm_l17 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l17 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l17 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l17 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&gm_l17), t113);
                        ((uint8_t *)&gm_l17)[48] = 1;
                    }
                    goto gm_lb11;
                }
gm_lb13:;
                {
                    memset(&gm_l17, 0, sizeof gm_l17);
                    goto gm_lb11;
                }
gm_lb14:;
                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 178, 22);
            }
gm_lb11:;
            {
                memmove(((uint8_t *)&gm_l13), ((uint8_t *)&gm_l17), 64);
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            memset(&gm_l13, 0, sizeof gm_l13);
            goto gm_lb1;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 163, 12);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l13), 64);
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
__attribute__((aligned(4))) void gm_f_const_word_jjfe4s1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_const_word_jjfe4s1 F;
    void * gm_l0; /* lw */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint32_t gm_l3; /* id */
    void * gm_l4; /* cell */
    unsigned __int128 gm_l5; /* x */
    uint8_t gm_l6; /* sg */
    uint8_t gm_l7; /* signed */
    uint32_t gm_l8; /* w */
    uint64_t gm_l9; /* bits */
    uint8_t gm_l10; /* b */
    double gm_l11; /* x */
    GM_STACK_CHECK(&F, 933u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l12;
    gm_tf8kfhcnval78 gm_l13;
    gm_t53at80pfdus3 gm_l14;
    gm_tbccvikg6b96e gm_l15;
    uint64_t gm_l16;
    gm_tf8kfhcnval78 gm_l17;
    gm_t53at80pfdus3 gm_l18;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    gm_tl874t2atnlh3 t19 = gm_l1;
    gm_t88rcucg1b7uk t20 = gm_l2;
    gm_t9805qtonbsag t21 = gm_f_const_id_2mlh0og(t18, GM_CONV(gm_cseahvg8v7p0vs, t19), GM_CONV(gm_csguankko4lmhd, t20));
    gm_l12 = t21;
    uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
    if (t22) {
        uint32_t t23 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
        gm_l3 = t23;
    } else {
        memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
        goto gm_fdone;
    }
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, ((uint8_t *)t24));
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 2192));
    uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t25) + 2192) + 8));
    uint32_t t28 = gm_l3;
    uint64_t t29 = (uint64_t)t28;
    if ((uintptr_t)t29 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t29, t27, gm_srccujoh2vgr9aq, 162, 13);
    uint8_t t30 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t26) + (uintptr_t)t29 * 88) + 80)) != 0);
    if (t30) {
        void * t31 = GM_LD(void *, ((((uint8_t *)t26) + (uintptr_t)t29 * 88) + 80));
        gm_l4 = t31;
    } else {
        memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
        goto gm_fdone;
    }
    void * t32 = gm_l4;
    {
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t32) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)0ULL));
            if (!t34) {
                goto gm_lb2;
            }
            unsigned __int128 t35 = GM_LD(unsigned __int128, (((uint8_t *)t32) + 16));
            gm_l5 = t35;
            {
                void * t36 = gm_l0;
                void * t37 = GM_LD(void *, ((uint8_t *)t36));
                void * t38 = (void *)(((uint8_t *)t37) + 8);
                gm_t88rcucg1b7uk t39 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l14, t38, GM_CONV(gm_csguankko4lmhd, t39));
            }
            {
                {
                    uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                    uint8_t t41 = (uint8_t)(t40 == ((uint8_t)0ULL));
                    if (!t41) {
                        goto gm_lb4;
                    }
                    uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 8));
                    gm_l6 = t42;
                    uint8_t t43 = gm_l6;
                    gm_l7 = t43;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)2ULL));
                    if (!t45) {
                        goto gm_lb5;
                    }
                    gm_l7 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    gm_l7 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb6:;
                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 166, 23);
            }
gm_lb3:;
            {
                void * t46 = gm_l0;
                void * t47 = GM_LD(void *, ((uint8_t *)t46));
                gm_t88rcucg1b7uk t48 = gm_l2;
                gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t47, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint64_t t49 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
            uint64_t r50; bool o51 = __builtin_mul_overflow(((uint64_t)8ULL), t49, &r50);
            if (o51) gm_trap("integer overflow in `*`", gm_srccujoh2vgr9aq, 171, 19);
            uint64_t t52 = r50;
            if (!((uint64_t)(t52) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 171, 18);
            uint32_t t53 = (uint32_t)t52;
            gm_l8 = t53;
            uint32_t t54 = gm_l8;
            uint8_t t55 = (t54 > ((uint32_t)64ULL));
            if (t55) {
                memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
                goto gm_fdone;
            }
            unsigned __int128 t56 = gm_l5;
            uint64_t t57 = (uint64_t)t56;
            gm_l9 = t57;
            {
                {
                    uint8_t t58 = gm_l7;
                    if (!t58) {
                        goto gm_lb8;
                    }
                    uint32_t t59 = gm_l8;
                    uint8_t t60 = (t59 < ((uint32_t)64ULL));
                    if (!t60) {
                        goto gm_lb8;
                    }
                    uint64_t t61 = gm_l9;
                    uint32_t t62 = gm_l8;
                    uint32_t x65 = t62;
                    uint32_t r63 = (uint32_t)(x65 - ((uint32_t)1ULL)); bool o64 = r63 > x65;
                    if (o64) gm_trap("integer overflow in `-`", gm_srccujoh2vgr9aq, 174, 48);
                    uint32_t t66 = r63;
                    unsigned __int128 n67 = (unsigned __int128)t66;
                    if (n67 >= 64) gm_trap_shift((uint64_t)n67, "u64", gm_srccujoh2vgr9aq, 174, 39);
                    uint64_t t68 = (uint64_t)(t61 >> (int)n67);
                    uint64_t t69 = (uint64_t)(t68 & ((uint64_t)1ULL));
                    uint8_t t70 = ((t69 == ((uint64_t)1ULL)));
                    if (!t70) {
                        goto gm_lb8;
                    }
                    uint64_t t71 = gm_l9;
                    uint64_t t72 = (uint64_t)~((uint64_t)0ULL);
                    uint32_t t73 = gm_l8;
                    unsigned __int128 n74 = (unsigned __int128)t73;
                    if (n74 >= 64) gm_trap_shift((uint64_t)n74, "u64", gm_srccujoh2vgr9aq, 174, 75);
                    uint64_t t75 = (uint64_t)((uint64_t)t72 << (int)n74);
                    uint64_t t76 = (uint64_t)(t71 | t75);
                    gm_l9 = t76;
                    goto gm_lb7;
                }
gm_lb8:;
            }
gm_lb7:;
            {
                void * t77 = gm_l0;
                gm_t88rcucg1b7uk t78 = gm_l2;
                uint64_t t79 = gm_l9;
                gm_f_word_1sfojus_sso7d0d((void *)&gm_l13, (void *)NULL, cx, NULL, t77, t78, t79);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)t32) + 0));
            uint8_t t81 = (uint8_t)(t80 == ((uint8_t)2ULL));
            if (!t81) {
                goto gm_lb9;
            }
            uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)t32) + 16));
            gm_l10 = t82;
            void * t83 = gm_l0;
            gm_t88rcucg1b7uk t84 = gm_l2;
            uint8_t t85 = gm_l10;
            if (t85) {
                gm_l16 = ((uint64_t)1ULL);
            } else {
                gm_l16 = ((uint64_t)0ULL);
            }
            uint64_t t86 = gm_l16;
            gm_f_word_1sfojus_sso7d0d((void *)&gm_l13, (void *)NULL, cx, NULL, t83, t84, t86);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)t32) + 0));
            uint8_t t88 = (uint8_t)(t87 == ((uint8_t)1ULL));
            if (!t88) {
                goto gm_lb10;
            }
            double t89 = GM_LD(double, (((uint8_t *)t32) + 16));
            gm_l11 = t89;
            {
                void * t90 = gm_l0;
                void * t91 = GM_LD(void *, ((uint8_t *)t90));
                void * t92 = (void *)(((uint8_t *)t91) + 8);
                gm_t88rcucg1b7uk t93 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l18, t92, GM_CONV(gm_csguankko4lmhd, t93));
            }
            {
                {
                    uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t95 = (uint8_t)(t94 == ((uint8_t)3ULL));
                    if (!t95) {
                        goto gm_lb12;
                    }
                    uint16_t t96 = GM_LD(uint16_t, (((uint8_t *)&gm_l18) + 8));
                    uint8_t t97 = ((t96 == ((uint16_t)32ULL)));
                    if (!t97) {
                        goto gm_lb12;
                    }
                    {
                        gm_t88rcucg1b7uk t98 = gm_l2;
                        double t99 = gm_l11;
                        float t100 = (float)((double)t99);
                        uint32_t t101;
                        memset(&t101, 0, sizeof t101); memcpy(&t101, ((uint8_t *)&t100), sizeof t101 < 4 ? sizeof t101 : 4);
                        uint64_t t102 = (uint64_t)t101;
                        gm_tfbnciphf3261 t103;
                        GM_ST(uint32_t, (uint8_t *)&t103 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t103 + 0), t98);
                        GM_ST(uint64_t, ((uint8_t *)&t103 + 8), t102);
                        gm_t7b7esi3n9r90 t104;
                        GM_ST(uint8_t, (uint8_t *)&t104 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t104 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t104 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t104 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t104 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t104 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t104 + 16), t103);
                        GM_ST(uint8_t, (uint8_t *)&gm_l17 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l17 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l17 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l17 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&gm_l17), t104);
                        ((uint8_t *)&gm_l17)[48] = 1;
                    }
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t106 = (uint8_t)(t105 == ((uint8_t)3ULL));
                    if (!t106) {
                        goto gm_lb13;
                    }
                    uint16_t t107 = GM_LD(uint16_t, (((uint8_t *)&gm_l18) + 8));
                    uint8_t t108 = ((t107 == ((uint16_t)64ULL)));
                    if (!t108) {
                        goto gm_lb13;
                    }
                    {
                        gm_t88rcucg1b7uk t109 = gm_l2;
                        double t110 = gm_l11;
                        uint64_t t111;
                        memset(&t111, 0, sizeof t111); memcpy(&t111, ((uint8_t *)&t110), sizeof t111 < 8 ? sizeof t111 : 8);
                        gm_tfbnciphf3261 t112;
                        GM_ST(uint32_t, (uint8_t *)&t112 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t112 + 0), t109);
                        GM_ST(uint64_t, ((uint8_t *)&t112 + 8), t111);
                        gm_t7b7esi3n9r90 t113;
                        GM_ST(uint8_t, (uint8_t *)&t113 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t113 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t113 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t113 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t113 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t113 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t113 + 16), t112);
                        GM_ST(uint8_t, (uint8_t *)&gm_l17 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l17 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l17 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l17 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&gm_l17), t113);
                        ((uint8_t *)&gm_l17)[48] = 1;
                    }
                    goto gm_lb11;
                }
gm_lb13:;
                {
                    memset(&gm_l17, 0, sizeof gm_l17);
                    goto gm_lb11;
                }
gm_lb14:;
                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 178, 22);
            }
gm_lb11:;
            {
                memmove(((uint8_t *)&gm_l13), ((uint8_t *)&gm_l17), 64);
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            memset(&gm_l13, 0, sizeof gm_l13);
            goto gm_lb1;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 163, 12);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l13), 64);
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
inline __attribute__((aligned(4))) void gm_f_context_l4fgtfp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_context_l4fgtfp F;
    void * gm_l0; /* s */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* g */
    uint32_t gm_l7; /* p */
    GM_STACK_CHECK(&F, 379u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t14 = gm_l0;
        gm_trqfvmjtt4sij t15;
        gm_f_list_urufktd((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tig4i22alq15r t16;
        GM_ST(void *, ((uint8_t *)&t16 + 0), t14);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t16 + 8), t15);
        F.l1 = t16;
    }
    gm_l3 = ((uint64_t)0ULL);
    void * t17 = gm_l0;
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t17) + 440) + 8));
    gm_l2 = t18;
    {
        for (;;) {
            uint64_t t19 = gm_l3;
            uint64_t t20 = gm_l2;
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t22 = (void *)(((uint8_t *)&F.l1) + 8);
                        gm_trqfvmjtt4sij t23;
                        gm_f_list_go2qg0b((void *)&t23, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t24 = gm_f_push_u46i39f((void *)NULL, cx, NULL, t22, &t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 15, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t25 = gm_l3;
            uint64_t t26 = (uint64_t)((uint64_t)t25 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t26;
        }
    }
gm_lb1:;
    gm_l5 = ((uint64_t)0ULL);
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 440) + 8));
    gm_l4 = t28;
    {
        for (;;) {
            uint64_t t29 = gm_l5;
            uint64_t t30 = gm_l4;
            uint8_t t31 = (t29 < t30);
            if (!t31) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t32 = gm_l5;
                        gm_l6 = t32;
                        {
                            {
                                void * t33 = gm_l0;
                                void * t34 = GM_LD(void *, (((uint8_t *)t33) + 440));
                                uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 440) + 8));
                                uint64_t t36 = gm_l6;
                                if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srccujoh2vgr9aq, 17, 18);
                                uint8_t t37 = (uint8_t)((((((uint8_t *)t34) + (uintptr_t)t36 * 64) + 48))[4] != 0);
                                if (!t37) {
                                    goto gm_lb12;
                                }
                                uint32_t t38 = GM_LD(uint32_t, ((((uint8_t *)t34) + (uintptr_t)t36 * 64) + 48));
                                gm_l7 = t38;
                                void * t39 = GM_LD(void *, (((uint8_t *)&F.l1) + 8));
                                uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 8) + 8));
                                uint32_t t41 = gm_l7;
                                if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srccujoh2vgr9aq, 17, 37);
                                void * t42 = (void *)(((uint8_t *)t39) + (uintptr_t)t41 * 40);
                                uint64_t t43 = gm_l6;
                                if (!((uint64_t)(t43) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 17, 55);
                                uint32_t t44 = (uint32_t)t43;
                                gm_b0_1 t45 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t42, t44);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 16, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t46 = gm_l5;
            uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t47;
        }
    }
gm_lb6:;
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
inline __attribute__((aligned(4))) void gm_f_context_l4fgtfp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_context_l4fgtfp F;
    void * gm_l0; /* s */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* g */
    uint32_t gm_l7; /* p */
    GM_STACK_CHECK(&F, 379u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t14 = gm_l0;
        gm_trqfvmjtt4sij t15;
        gm_f_list_urufktd_sso7d0d((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tig4i22alq15r t16;
        GM_ST(void *, ((uint8_t *)&t16 + 0), t14);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t16 + 8), t15);
        F.l1 = t16;
    }
    gm_l3 = ((uint64_t)0ULL);
    void * t17 = gm_l0;
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t17) + 440) + 8));
    gm_l2 = t18;
    {
        for (;;) {
            uint64_t t19 = gm_l3;
            uint64_t t20 = gm_l2;
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                {
                    {
                        void * t22 = (void *)(((uint8_t *)&F.l1) + 8);
                        gm_trqfvmjtt4sij t23;
                        gm_f_list_go2qg0b_sso7d0d((void *)&t23, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t24 = gm_f_push_u46i39f_sso7d0d((void *)NULL, cx, NULL, t22, &t23);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 15, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t25 = gm_l3;
            uint64_t t26 = (uint64_t)((uint64_t)t25 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t26;
        }
    }
gm_lb1:;
    gm_l5 = ((uint64_t)0ULL);
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t27) + 440) + 8));
    gm_l4 = t28;
    {
        for (;;) {
            uint64_t t29 = gm_l5;
            uint64_t t30 = gm_l4;
            uint8_t t31 = (t29 < t30);
            if (!t31) {
                goto gm_lb6;
            }
            {
                {
                    {
                        uint64_t t32 = gm_l5;
                        gm_l6 = t32;
                        {
                            {
                                void * t33 = gm_l0;
                                void * t34 = GM_LD(void *, (((uint8_t *)t33) + 440));
                                uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 440) + 8));
                                uint64_t t36 = gm_l6;
                                if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srccujoh2vgr9aq, 17, 18);
                                uint8_t t37 = (uint8_t)((((((uint8_t *)t34) + (uintptr_t)t36 * 64) + 48))[4] != 0);
                                if (!t37) {
                                    goto gm_lb12;
                                }
                                uint32_t t38 = GM_LD(uint32_t, ((((uint8_t *)t34) + (uintptr_t)t36 * 64) + 48));
                                gm_l7 = t38;
                                void * t39 = GM_LD(void *, (((uint8_t *)&F.l1) + 8));
                                uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 8) + 8));
                                uint32_t t41 = gm_l7;
                                if ((uintptr_t)t41 >= (uintptr_t)(t40)) gm_trap_index((uintptr_t)t41, t40, gm_srccujoh2vgr9aq, 17, 37);
                                void * t42 = (void *)(((uint8_t *)t39) + (uintptr_t)t41 * 40);
                                uint64_t t43 = gm_l6;
                                if (!((uint64_t)(t43) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 17, 55);
                                uint32_t t44 = (uint32_t)t43;
                                gm_b0_1 t45 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t42, t44);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 16, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t46 = gm_l5;
            uint64_t t47 = (uint64_t)((uint64_t)t46 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t47;
        }
    }
gm_lb6:;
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
extern __attribute__((aligned(4))) uint8_t gm_f_diverges_p3okmol(void * a0, void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_emit_q94msgt(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_emit_q94msgt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_escape_avsr9t6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_escape_avsr9t6 F;
    void * gm_l1; /* e */
    uint32_t gm_l2; /* d */
    GM_STACK_CHECK(&F, 736u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    gm_tbccvikg6b96e gm_l4;
    void * t2 = F.l0;
    void * t3 = F.l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 184));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srccujoh2vgr9aq, 132, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 184), t7);
    void * t8 = gm_l1;
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_7n9e1gg, (void *)&F.h, cx});
    gm_f_visit_terhk74(t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t10 = F.l0;
        void * t11 = GM_LD(void *, ((uint8_t *)t10));
        void * t12 = gm_l1;
        gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t12));
        gm_f_layout_a5ovnrm((void *)&gm_l4, (void *)NULL, cx, NULL, t11, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t14 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
    uint8_t t15 = ((t14 == ((uint64_t)0ULL)));
    if (t15) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t16 = F.l0;
        void * t17 = gm_l1;
        uint8_t t18 = gm_f_diverges_p3okmol(t16, t17);
        gm_l3 = t18;
    }
    uint8_t t19 = gm_l3;
    if (t19) {
        {
            void * t20 = F.l0;
            gm_t9805qtonbsag t21;
            memset(&t21, 0, sizeof t21);
            void * t22 = gm_l1;
            gm_t12ib7gg43lh0 t23;
            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t23 + 0), t21);
            GM_ST(void *, ((uint8_t *)&t23 + 8), t22);
            void * t24 = gm_l1;
            gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t24) + 72));
            gm_t8658kcqovtpe t26;
            memset(&t26, 0, sizeof t26);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)44ULL));
            GM_ST(gm_t12ib7gg43lh0, ((uint8_t *)&t26 + 16), t23);
            gm_b0_1 t27 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t20, &t26, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t28 = gm_l1;
            gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t28));
            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t29));
            goto gm_fdone;
        }
    }
    void * t30 = F.l0;
    void * t31 = gm_l1;
    gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t31));
    uint32_t t33 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t30, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t33;
    {
        void * t34 = F.l0;
        uint32_t t35 = gm_l2;
        gm_t9805qtonbsag t36;
        GM_ST(uint8_t, (uint8_t *)&t36 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t36 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t36), t35);
        ((uint8_t *)&t36)[4] = 1;
        void * t37 = gm_l1;
        gm_t12ib7gg43lh0 t38;
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t38 + 0), t36);
        GM_ST(void *, ((uint8_t *)&t38 + 8), t37);
        void * t39 = gm_l1;
        gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t39) + 72));
        gm_t8658kcqovtpe t41;
        memset(&t41, 0, sizeof t41);
        GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)44ULL));
        GM_ST(gm_t12ib7gg43lh0, ((uint8_t *)&t41 + 16), t38);
        gm_b0_1 t42 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t34, &t41, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint32_t t43 = gm_l2;
        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t43);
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
inline __attribute__((aligned(4))) void gm_f_escape_avsr9t6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_escape_avsr9t6 F;
    void * gm_l1; /* e */
    uint32_t gm_l2; /* d */
    GM_STACK_CHECK(&F, 736u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    gm_tbccvikg6b96e gm_l4;
    void * t2 = F.l0;
    void * t3 = F.l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 184));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srccujoh2vgr9aq, 132, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 184), t7);
    void * t8 = gm_l1;
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_7n9e1gg, (void *)&F.h, cx});
    gm_f_visit_terhk74(t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t10 = F.l0;
        void * t11 = GM_LD(void *, ((uint8_t *)t10));
        void * t12 = gm_l1;
        gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t12));
        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t11, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t14 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
    uint8_t t15 = ((t14 == ((uint64_t)0ULL)));
    if (t15) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t16 = F.l0;
        void * t17 = gm_l1;
        uint8_t t18 = gm_f_diverges_p3okmol(t16, t17);
        gm_l3 = t18;
    }
    uint8_t t19 = gm_l3;
    if (t19) {
        {
            void * t20 = F.l0;
            gm_t9805qtonbsag t21;
            memset(&t21, 0, sizeof t21);
            void * t22 = gm_l1;
            gm_t12ib7gg43lh0 t23;
            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t23 + 0), t21);
            GM_ST(void *, ((uint8_t *)&t23 + 8), t22);
            void * t24 = gm_l1;
            gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t24) + 72));
            gm_t8658kcqovtpe t26;
            memset(&t26, 0, sizeof t26);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)44ULL));
            GM_ST(gm_t12ib7gg43lh0, ((uint8_t *)&t26 + 16), t23);
            gm_b0_1 t27 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t20, &t26, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t28 = gm_l1;
            gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t28));
            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t29));
            goto gm_fdone;
        }
    }
    void * t30 = F.l0;
    void * t31 = gm_l1;
    gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t31));
    uint32_t t33 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t30, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t33;
    {
        void * t34 = F.l0;
        uint32_t t35 = gm_l2;
        gm_t9805qtonbsag t36;
        GM_ST(uint8_t, (uint8_t *)&t36 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t36 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t36), t35);
        ((uint8_t *)&t36)[4] = 1;
        void * t37 = gm_l1;
        gm_t12ib7gg43lh0 t38;
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t38 + 0), t36);
        GM_ST(void *, ((uint8_t *)&t38 + 8), t37);
        void * t39 = gm_l1;
        gm_tl874t2atnlh3 t40 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t39) + 72));
        gm_t8658kcqovtpe t41;
        memset(&t41, 0, sizeof t41);
        GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)44ULL));
        GM_ST(gm_t12ib7gg43lh0, ((uint8_t *)&t41 + 16), t38);
        gm_b0_1 t42 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t34, &t41, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint32_t t43 = gm_l2;
        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t43);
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
__attribute__((aligned(4))) void gm_f_expr_tp86bm9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_expr_tp86bm9 F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    void * gm_l2; /* s */
    uint64_t gm_l4; /* v */
    gm_b16_8 gm_l5; /* bytes */
    gm_b16_8 gm_l6; /* bytes */
    uint32_t gm_l7; /* d */
    void * gm_l8; /* x */
    uint32_t gm_l10; /* d */
    gm_tao63pk3r18v5 gm_l11; /* sl */
    gm_t3dcoc7077t1q gm_l12; /* x */
    void * gm_l13; /* x */
    uint8_t gm_l14; /* is_result */
    uint32_t gm_l16; /* present */
    gm_t083kd7b1kkag gm_l17; /* x */
    void * gm_l18; /* t */
    uint32_t gm_l19; /* d */
    void * gm_l20; /* x */
    uint32_t gm_l22; /* l */
    uint32_t gm_l23; /* d */
    void * gm_l24; /* elem */
    void * gm_l25; /* container */
    uint8_t gm_l26; /* negated */
    uint32_t gm_l29; /* d */
    void * gm_l30; /* k */
    void * gm_l31; /* v */
    void * gm_l34; /* k */
    void * gm_l37; /* w */
    gm_tiilmfd16v3fc gm_l38; /* eff */
    uint32_t gm_l39; /* op */
    void * gm_l40; /* f */
    void * gm_l43; /* t */
    gm_b16_8 gm_l44; /* args */
    double gm_l45; /* x */
    uint8_t gm_l46; /* b */
    uint32_t gm_l48; /* d */
    gm_tl874t2atnlh3 gm_l49; /* span */
    void * gm_l51; /* base */
    uint32_t gm_l52; /* index */
    uint32_t gm_l54; /* d */
    void * gm_l56; /* x */
    void * gm_l58; /* x */
    void * gm_l60; /* x */
    uint32_t gm_l62; /* d */
    uint32_t gm_l63; /* f */
    uint32_t gm_l64; /* d */
    uint32_t gm_l65; /* f */
    uint32_t gm_l66; /* d */
    uint32_t gm_l67; /* h */
    uint32_t gm_l68; /* d */
    gm_t9qkh0rsooc8d gm_l69; /* op */
    void * gm_l70; /* x */
    uint32_t gm_l72; /* d */
    gm_ts6oqppjh0ba3 gm_l73; /* op */
    void * gm_l74; /* l */
    void * gm_l75; /* r */
    uint32_t gm_l78; /* d */
    void * gm_l79; /* l */
    void * gm_l80; /* r */
    uint8_t gm_l81; /* negated */
    uint32_t gm_l84; /* d */
    uint8_t gm_l85; /* is_and */
    void * gm_l86; /* l */
    void * gm_l87; /* r */
    gm_tmn7n0n9raou5 gm_l88; /* kind */
    void * gm_l89; /* x */
    uint32_t gm_l91; /* d */
    gm_t8588ma2cr9d7 gm_l92; /* op */
    gm_b16_8 gm_l93; /* args */
    gm_b16_8 gm_l94; /* vals */
    uint32_t gm_l95; /* d */
    gm_b16_8 gm_l97; /* args */
    uint32_t gm_l98; /* f */
    gm_tiilmfd16v3fc gm_l99; /* eff */
    uint32_t gm_l100; /* op */
    void * gm_l101; /* x */
    gm_b16_8 gm_l103; /* vals */
    uint32_t gm_l104; /* d */
    gm_b16_8 gm_l105; /* xs */
    gm_b16_8 gm_l106; /* xs */
    gm_b16_8 gm_l107; /* vals */
    uint32_t gm_l108; /* d */
    gm_ttggq7ng4kp3p gm_l109; /* v */
    void * gm_l111; /* p */
    uint32_t gm_l112; /* d */
    void * gm_l113; /* x */
    uint32_t gm_l115; /* d */
    void * gm_l116; /* b */
    gm_trl2khmuphncd gm_l117; /* x */
    gm_teo9d4mncjfdu gm_l119; /* x */
    void * gm_l121; /* y */
    gm_tp4rm55bg84ue gm_l123; /* labels */
    uint32_t gm_l124; /* tl */
    void * gm_l125; /* v */
    uint32_t gm_l127; /* r */
    gm_te9hrk0u35rev gm_l128; /* t */
    gm_tp4rm55bg84ue gm_l129; /* labels */
    uint32_t gm_l130; /* levels */
    void * gm_l131; /* x */
    void * gm_l134; /* x */
    void * gm_l136; /* scrutinee */
    gm_b16_8 gm_l137; /* arms */
    GM_STACK_CHECK(&F, 20439u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t7b7esi3n9r90 gm_l138;
    gm_t53at80pfdus3 gm_l139;
    gm_tbccvikg6b96e gm_l140;
    gm_tf5srh4mp4b3i gm_l141;
    gm_t7b7esi3n9r90 gm_l142;
    gm_tf8kfhcnval78 gm_l143;
    uint8_t gm_l144;
    gm_tfonjjajjj3jq gm_l145;
    gm_tbccvikg6b96e gm_l146;
    uint64_t gm_l147;
    gm_tf8kfhcnval78 gm_l148;
    gm_tf8kfhcnval78 gm_l149;
    gm_tfonjjajjj3jq gm_l150;
    gm_tbccvikg6b96e gm_l151;
    gm_tfonjjajjj3jq gm_l152;
    gm_tfonjjajjj3jq gm_l153;
    gm_tfonjjajjj3jq gm_l154;
    uint8_t gm_l155;
    gm_t53at80pfdus3 gm_l156;
    uint8_t gm_l157;
    gm_tbccvikg6b96e gm_l158;
    uint8_t gm_l159;
    gm_tbccvikg6b96e gm_l160;
    gm_t7isn7qnmqh8i gm_l161;
    gm_tbccvikg6b96e gm_l162;
    gm_t9805qtonbsag gm_l163;
    gm_t7isn7qnmqh8i gm_l164;
    gm_tbccvikg6b96e gm_l165;
    {
        void * t107 = gm_l0;
        void * t108 = GM_LD(void *, ((uint8_t *)t107));
        gm_l2 = t108;
        void * t109 = gm_l1;
        {
            {
                {
                    uint8_t t110 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)0ULL));
                    if (!t111) {
                        goto gm_lb2;
                    }
                    {
                        memmove(((uint8_t *)&F.l3), ((((uint8_t *)t109) + 8) + 8), 48);
                    }
                    {
                        void * t112 = gm_l2;
                        void * t113 = (void *)(((uint8_t *)t112) + 8);
                        void * t114 = gm_l1;
                        gm_t88rcucg1b7uk t115 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t114));
                        gm_f_kind_jcnt4hm((void *)&gm_l139, t113, GM_CONV(gm_csguankko4lmhd, t115));
                    }
                    {
                        {
                            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&gm_l139) + 0));
                            uint8_t t117 = (uint8_t)(t116 == ((uint8_t)3ULL));
                            if (!t117) {
                                goto gm_lb4;
                            }
                            {
                                void * t118 = gm_l0;
                                void * t119 = gm_l1;
                                gm_tngtuiuskn938 t120;
                                gm_f_from_int_ofjuoqh((void *)&t120, (void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l3)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                double t121 = gm_f_to_f64_4avhrht((void *)NULL, cx, NULL, &t120);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_float_value_o4b87lc((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t118, t119, t121);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
                        }
gm_lb4:;
                        {
                            goto gm_lb3;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 207, 13);
                    }
gm_lb3:;
                    void * t122 = gm_l2;
                    void * t123 = (void *)(((uint8_t *)t122) + 8);
                    void * t124 = gm_l1;
                    gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t124));
                    uint8_t t126 = gm_f_is_integer_8d4f9ek(t123, GM_CONV(gm_csguankko4lmhd, t125));
                    uint8_t t127 = (uint8_t)!t126;
                    if (t127) {
                        void * t128 = gm_l0;
                        void * t129 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t128, t129);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t130 = gm_l2;
                        void * t131 = gm_l1;
                        gm_t88rcucg1b7uk t132 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t131));
                        gm_f_layout_a5ovnrm((void *)&gm_l140, (void *)NULL, cx, NULL, t130, t132);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t133 = GM_LD(uint64_t, ((uint8_t *)&gm_l140));
                    uint8_t t134 = (t133 > ((uint64_t)8ULL));
                    if (t134) {
                        void * t135 = gm_l1;
                        gm_t88rcucg1b7uk t136 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t135));
                        unsigned __int128 t137 = gm_f_bits128_jigkui4(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l3)));
                        gm_tl5jbgvjjt15g t138;
                        GM_ST(uint32_t, (uint8_t *)&t138 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t138 + 8, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t138 + 0), t136);
                        GM_ST(unsigned __int128, ((uint8_t *)&t138 + 16), t137);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)2ULL));
                        GM_ST(gm_tl5jbgvjjt15g, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t138);
                        goto gm_fdone;
                    }
                    {
                        gm_tf5srh4mp4b3i t139 = gm_f_int_bits_6bio9a8(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l3)));
                        gm_l141 = t139;
                    }
                    uint8_t t140 = (uint8_t)((((uint8_t *)&gm_l141))[8] != 0);
                    if (t140) {
                        uint64_t t141 = GM_LD(uint64_t, ((uint8_t *)&gm_l141));
                        gm_l4 = t141;
                    } else {
                        void * t142 = gm_l0;
                        void * t143 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t142, t143);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t144 = gm_l0;
                        void * t145 = gm_l1;
                        gm_t88rcucg1b7uk t146 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t145));
                        uint64_t t147 = gm_l4;
                        gm_f_word_1sfojus((void *)&gm_l143, (void *)NULL, cx, NULL, t144, t146, t147);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t148 = (uint8_t)((((uint8_t *)&gm_l143))[48] != 0);
                    if (t148) {
                        memmove(((uint8_t *)&gm_l142), ((uint8_t *)&gm_l143), 48);
                    } else {
                        void * t149 = gm_l0;
                        void * t150 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&gm_l142, (void *)NULL, cx, NULL, t149, t150);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memmove(gm_out, ((uint8_t *)&gm_l142), 48);
                        goto gm_fdone;
                    }
                }
gm_lb2:;
            }
            {
                {
                    {
                        {
                            uint8_t t151 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t152 = (uint8_t)(t151 == ((uint8_t)4ULL));
                            if (!t152) {
                                goto gm_lb8;
                            }
                            gm_b16_8 t153 = GM_LD(gm_b16_8, ((((uint8_t *)t109) + 8) + 8));
                            gm_l5 = t153;
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            uint8_t t154 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t155 = (uint8_t)(t154 == ((uint8_t)5ULL));
                            if (!t155) {
                                goto gm_lb9;
                            }
                            gm_b16_8 t156 = GM_LD(gm_b16_8, ((((uint8_t *)t109) + 8) + 8));
                            gm_l5 = t156;
                            goto gm_lb7;
                        }
gm_lb9:;
                        goto gm_lb6;
                    }
gm_lb7:;
                    void * t157 = gm_l0;
                    void * t158 = gm_l1;
                    gm_t88rcucg1b7uk t159 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t158));
                    uint32_t t160 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t157, t159);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l7 = t160;
                    {
                        void * t161 = gm_l0;
                        uint32_t t162 = gm_l7;
                        gm_b16_8 t163 = gm_l5;
                        void * t164 = gm_l1;
                        {
                            {
                                uint8_t t165 = GM_LD(uint8_t, ((((uint8_t *)t164) + 8) + 0));
                                uint8_t t166 = (uint8_t)(t165 == ((uint8_t)5ULL));
                                if (!t166) {
                                    goto gm_lb11;
                                }
                                gm_l144 = ((uint8_t)1);
                                goto gm_lb10;
                            }
gm_lb11:;
                            {
                                gm_l144 = ((uint8_t)0);
                                goto gm_lb10;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 218, 36);
                        }
gm_lb10:;
                        uint8_t t167 = gm_l144;
                        gm_trt0mvq732stt t168;
                        GM_ST(uint32_t, (uint8_t *)&t168 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t168 + 25, 0);
                        GM_ST(uint16_t, (uint8_t *)&t168 + 26, 0);
                        GM_ST(uint32_t, (uint8_t *)&t168 + 28, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t168 + 0), t162);
                        GM_ST(gm_b16_8, ((uint8_t *)&t168 + 8), t163);
                        GM_ST(uint8_t, ((uint8_t *)&t168 + 24), t167);
                        void * t169 = gm_l1;
                        gm_tl874t2atnlh3 t170 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t169) + 72));
                        gm_t8658kcqovtpe t171;
                        memset(&t171, 0, sizeof t171);
                        GM_ST(uint8_t, ((uint8_t *)&t171 + 0), ((uint8_t)10ULL));
                        GM_ST(gm_trt0mvq732stt, ((uint8_t *)&t171 + 16), t168);
                        gm_b0_1 t172 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t161, &t171, t170);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t173 = gm_l7;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t173);
                        goto gm_fdone;
                    }
                }
gm_lb6:;
                {
                    uint8_t t174 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t175 = (uint8_t)(t174 == ((uint8_t)7ULL));
                    if (!t175) {
                        goto gm_lb13;
                    }
                    void * t176 = gm_l1;
                    gm_t88rcucg1b7uk t177 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t176));
                    memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)4ULL));
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t177);
                    goto gm_fdone;
                }
gm_lb13:;
                {
                    uint8_t t178 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t179 = (uint8_t)(t178 == ((uint8_t)37ULL));
                    if (!t179) {
                        goto gm_lb14;
                    }
                    void * t180 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l8 = t180;
                    {
                        void * t181 = gm_l0;
                        void * t182 = gm_l8;
                        gm_f_expr_tp86bm9((void *)&F.l9, (void *)NULL, cx, NULL, t181, t182);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t183 = gm_l0;
                    void * t184 = gm_l1;
                    gm_t88rcucg1b7uk t185 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t184));
                    uint32_t t186 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t183, t185);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t186;
                    {
                        void * t187 = gm_l0;
                        uint32_t t188 = gm_l10;
                        gm_t7b7esi3n9r90 t189 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l9));
                        gm_tf4lk4crue8vt t190;
                        GM_ST(uint32_t, (uint8_t *)&t190 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t190 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t190 + 0), t188);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t190 + 16), t189);
                        void * t191 = gm_l1;
                        gm_tl874t2atnlh3 t192 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t191) + 72));
                        gm_t8658kcqovtpe t193;
                        memset(&t193, 0, sizeof t193);
                        GM_ST(uint8_t, ((uint8_t *)&t193 + 0), ((uint8_t)11ULL));
                        GM_ST(gm_tf4lk4crue8vt, ((uint8_t *)&t193 + 16), t190);
                        gm_b0_1 t194 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t187, &t193, t192);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t195 = gm_l10;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t195);
                        goto gm_fdone;
                    }
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t196 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t197 = (uint8_t)(t196 == ((uint8_t)21ULL));
                    if (!t197) {
                        goto gm_lb15;
                    }
                    {
                        memmove(((uint8_t *)&gm_l11), ((((uint8_t *)t109) + 8) + 8), 32);
                    }
                    {
                        void * t198 = gm_l0;
                        void * t199 = gm_l1;
                        gm_tao63pk3r18v5 t200 = GM_LD(gm_tao63pk3r18v5, ((uint8_t *)&gm_l11));
                        gm_f_slice_dup5j25((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t198, t199, &t200);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb15:;
                {
                    uint8_t t201 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t202 = (uint8_t)(t201 == ((uint8_t)41ULL));
                    if (!t202) {
                        goto gm_lb16;
                    }
                    {
                        memmove(((uint8_t *)&gm_l12), ((((uint8_t *)t109) + 8) + 8), 24);
                    }
                    {
                        void * t203 = gm_l0;
                        void * t204 = gm_l1;
                        gm_t3dcoc7077t1q t205 = GM_LD(gm_t3dcoc7077t1q, ((uint8_t *)&gm_l12));
                        gm_f_else_expr_lrum9ir((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t203, t204, &t205);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb16:;
                {
                    uint8_t t206 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t207 = (uint8_t)(t206 == ((uint8_t)40ULL));
                    if (!t207) {
                        goto gm_lb17;
                    }
                    void * t208 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l13 = t208;
                    uint8_t t209 = GM_LD(uint8_t, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l14 = t209;
                    {
                        void * t210 = gm_l0;
                        void * t211 = gm_l13;
                        gm_f_operand_place_cdle4ls((void *)&gm_l145, (void *)NULL, cx, NULL, t210, t211);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t212 = (uint8_t)((((uint8_t *)&gm_l145))[56] != 0);
                    if (t212) {
                        memmove(((uint8_t *)&F.l15), ((uint8_t *)&gm_l145), 56);
                    } else {
                        void * t213 = gm_l0;
                        void * t214 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t213, t214);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    void * t215 = gm_l0;
                    void * t216 = gm_l2;
                    void * t217 = (void *)(((uint8_t *)t216) + 8);
                    gm_t88rcucg1b7uk t218 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t217);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t219 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t215, t218);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l16 = t219;
                    {
                        void * t220 = gm_l0;
                        uint32_t t221 = gm_l16;
                        uint8_t t222 = gm_l14;
                        gm_tlg23kb3oj23s t223 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l15));
                        gm_t3349g713hmcr t224;
                        GM_ST(uint32_t, (uint8_t *)&t224 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t224 + 65, 0);
                        GM_ST(uint16_t, (uint8_t *)&t224 + 66, 0);
                        GM_ST(uint32_t, (uint8_t *)&t224 + 68, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t224 + 0), t221);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t224 + 8), t223);
                        GM_ST(uint8_t, ((uint8_t *)&t224 + 64), t222);
                        void * t225 = gm_l1;
                        gm_tl874t2atnlh3 t226 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t225) + 72));
                        gm_t8658kcqovtpe t227;
                        memset(&t227, 0, sizeof t227);
                        GM_ST(uint8_t, ((uint8_t *)&t227 + 0), ((uint8_t)23ULL));
                        GM_ST(gm_t3349g713hmcr, ((uint8_t *)&t227 + 16), t224);
                        gm_b0_1 t228 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t220, &t227, t226);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t229 = gm_l0;
                        uint32_t t230 = gm_l16;
                        uint8_t t231 = gm_l14;
                        gm_t7b7esi3n9r90 t232;
                        memset(&t232, 0, sizeof t232);
                        GM_ST(uint8_t, ((uint8_t *)&t232 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t232 + 16), t230);
                        gm_tlg23kb3oj23s t233 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l15));
                        gm_t6j9ipvj0d6k5 t234;
                        GM_ST(uint8_t, (uint8_t *)&t234 + 105, 0);
                        GM_ST(uint16_t, (uint8_t *)&t234 + 106, 0);
                        GM_ST(uint32_t, (uint8_t *)&t234 + 108, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t234 + 0), t232);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t234 + 48), t233);
                        GM_ST(uint8_t, ((uint8_t *)&t234 + 104), t231);
                        gm_tkj0hg83g38nr t235;
                        memset(&t235, 0, sizeof t235);
                        GM_ST(uint8_t, ((uint8_t *)&t235 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t6j9ipvj0d6k5, ((uint8_t *)&t235 + 16), t234);
                        void * t236 = gm_l1;
                        gm_tl874t2atnlh3 t237 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t236) + 72));
                        gm_t8658kcqovtpe t238;
                        GM_ST(uint8_t, (uint8_t *)&t238 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t238 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t238 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t238 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t238 + 0), ((uint8_t)26ULL));
                        GM_ST(gm_tkj0hg83g38nr, ((uint8_t *)&t238 + 16), t235);
                        gm_b0_1 t239 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t229, &t238, t237);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t240 = gm_l2;
                        void * t241 = gm_l1;
                        gm_t88rcucg1b7uk t242 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t241));
                        gm_f_layout_a5ovnrm((void *)&gm_l146, (void *)NULL, cx, NULL, t240, t242);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t243 = GM_LD(uint64_t, ((uint8_t *)&gm_l146));
                    uint8_t t244 = ((t243 == ((uint64_t)0ULL)));
                    if (t244) {
                        void * t245 = gm_l1;
                        gm_t88rcucg1b7uk t246 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t245));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t246));
                        goto gm_fdone;
                    }
                    {
                        void * t247 = gm_l0;
                        void * t248 = gm_l0;
                        void * t249 = gm_l13;
                        gm_t88rcucg1b7uk t250 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t249));
                        gm_tlg23kb3oj23s t251 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l15));
                        uint64_t t252 = gm_f_payload_off_o6q9s7n((void *)NULL, cx, NULL, t248, t250);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t253 = gm_l1;
                        gm_t88rcucg1b7uk t254 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t253));
                        gm_tlcm4lvu3g1a8 t255;
                        GM_ST(uint32_t, (uint8_t *)&t255 + 12, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t255 + 0), t252);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t255 + 8), t254);
                        gm_tfqmtuprvunod t256;
                        memset(&t256, 0, sizeof t256);
                        GM_ST(uint8_t, ((uint8_t *)&t256 + 0), ((uint8_t)4ULL));
                        GM_ST(gm_tlcm4lvu3g1a8, ((uint8_t *)&t256 + 16), t255);
                        gm_tlg23kb3oj23s t257;
                        gm_f_project_6hpd48e((void *)&t257, (void *)NULL, cx, NULL, &t251, &t256);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t258 = gm_l1;
                        gm_t88rcucg1b7uk t259 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t258));
                        void * t260 = gm_l1;
                        gm_tl874t2atnlh3 t261 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t260) + 72));
                        gm_f_load_go4fgkp((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t247, &t257, t259, t261);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t262 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t263 = (uint8_t)(t262 == ((uint8_t)42ULL));
                    if (!t263) {
                        goto gm_lb18;
                    }
                    {
                        memmove(((uint8_t *)&gm_l17), ((((uint8_t *)t109) + 8) + 8), 24);
                    }
                    {
                        void * t264 = gm_l0;
                        void * t265 = gm_l1;
                        gm_t083kd7b1kkag t266 = GM_LD(gm_t083kd7b1kkag, ((uint8_t *)&gm_l17));
                        gm_f_try_expr_2gjs5f7((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t264, t265, &t266);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb18:;
                {
                    uint8_t t267 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t268 = (uint8_t)(t267 == ((uint8_t)57ULL));
                    if (!t268) {
                        goto gm_lb19;
                    }
                    void * t269 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l18 = t269;
                    void * t270 = gm_l0;
                    void * t271 = gm_l1;
                    gm_t88rcucg1b7uk t272 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t271));
                    uint32_t t273 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t270, t272);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t273;
                    {
                        void * t274 = gm_l0;
                        uint32_t t275 = gm_l19;
                        void * t276 = gm_l18;
                        gm_ttggq7ng4kp3p t277;
                        GM_ST(uint32_t, (uint8_t *)&t277 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t277 + 0), t275);
                        GM_ST(void *, ((uint8_t *)&t277 + 8), t276);
                        void * t278 = gm_l1;
                        gm_tl874t2atnlh3 t279 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t278) + 72));
                        gm_t8658kcqovtpe t280;
                        memset(&t280, 0, sizeof t280);
                        GM_ST(uint8_t, ((uint8_t *)&t280 + 0), ((uint8_t)19ULL));
                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t280 + 16), t277);
                        gm_b0_1 t281 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t274, &t280, t279);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t282 = gm_l19;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t282);
                        goto gm_fdone;
                    }
                }
gm_lb19:;
                {
                    uint8_t t283 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t284 = (uint8_t)(t283 == ((uint8_t)25ULL));
                    if (!t284) {
                        goto gm_lb20;
                    }
                    void * t285 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l20 = t285;
                    {
                        void * t286 = gm_l0;
                        void * t287 = gm_l20;
                        gm_f_expr_tp86bm9((void *)&F.l21, (void *)NULL, cx, NULL, t286, t287);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t288 = gm_l0;
                    void * t289 = gm_l20;
                    gm_t88rcucg1b7uk t290 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t289));
                    uint32_t t291 = gm_f_synthetic_t3b2kd0((void *)NULL, cx, NULL, t288, t290);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t291;
                    void * t292 = gm_l0;
                    void * t293 = GM_LD(void *, (((uint8_t *)t292) + 16));
                    uint64_t t294 = GM_LD(uint64_t, ((((uint8_t *)t292) + 16) + 8));
                    uint32_t t295 = gm_l22;
                    if ((uintptr_t)t295 >= (uintptr_t)(t294)) gm_trap_index((uintptr_t)t295, t294, gm_srccujoh2vgr9aq, 247, 13);
                    GM_ST(uint8_t, ((((uint8_t *)t293) + (uintptr_t)t295 * 32) + 25), ((uint8_t)1));
                    {
                        void * t296 = gm_l0;
                        uint32_t t297 = gm_l22;
                        gm_tlg23kb3oj23s t298;
                        gm_f_local_place_qnf3mb2((void *)&t298, t297);
                        gm_t7b7esi3n9r90 t299 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l21));
                        gm_t6fp3q71vjrmk t300;
                        GM_ST(uint64_t, (uint8_t *)&t300 + 56, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t300 + 0), t298);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t300 + 64), t299);
                        void * t301 = gm_l20;
                        gm_tl874t2atnlh3 t302 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t301) + 72));
                        gm_t8658kcqovtpe t303;
                        memset(&t303, 0, sizeof t303);
                        GM_ST(uint8_t, ((uint8_t *)&t303 + 0), ((uint8_t)25ULL));
                        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t303 + 16), t300);
                        gm_b0_1 t304 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t296, &t303, t302);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t305 = gm_l0;
                    void * t306 = gm_l1;
                    gm_t88rcucg1b7uk t307 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t306));
                    uint32_t t308 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t305, t307);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l23 = t308;
                    {
                        void * t309 = gm_l0;
                        uint32_t t310 = gm_l23;
                        uint32_t t311 = gm_l22;
                        gm_tlg23kb3oj23s t312;
                        gm_f_local_place_qnf3mb2((void *)&t312, t311);
                        gm_tlpcrb3vu6o2d t313;
                        GM_ST(uint32_t, (uint8_t *)&t313 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t313 + 0), t310);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t313 + 8), t312);
                        void * t314 = gm_l1;
                        gm_tl874t2atnlh3 t315 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t314) + 72));
                        gm_t8658kcqovtpe t316;
                        memset(&t316, 0, sizeof t316);
                        GM_ST(uint8_t, ((uint8_t *)&t316 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_tlpcrb3vu6o2d, ((uint8_t *)&t316 + 16), t313);
                        gm_b0_1 t317 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t309, &t316, t315);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t318 = gm_l23;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t318);
                        goto gm_fdone;
                    }
                }
gm_lb20:;
            }
            {
                {
                    uint8_t t319 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t320 = (uint8_t)(t319 == ((uint8_t)45ULL));
                    if (!t320) {
                        goto gm_lb21;
                    }
                    void * t321 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l24 = t321;
                    void * t322 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l25 = t322;
                    uint8_t t323 = GM_LD(uint8_t, (((((uint8_t *)t109) + 8) + 8) + 16));
                    gm_l26 = t323;
                    {
                        void * t324 = gm_l0;
                        void * t325 = gm_l24;
                        gm_f_expr_tp86bm9((void *)&F.l27, (void *)NULL, cx, NULL, t324, t325);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t326 = gm_l0;
                        void * t327 = gm_l25;
                        gm_f_expr_tp86bm9((void *)&F.l28, (void *)NULL, cx, NULL, t326, t327);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t328 = gm_l0;
                    void * t329 = gm_l1;
                    gm_t88rcucg1b7uk t330 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t329));
                    uint32_t t331 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t328, t330);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t331;
                    {
                        void * t332 = gm_l0;
                        uint32_t t333 = gm_l29;
                        uint8_t t334 = gm_l26;
                        gm_t7b7esi3n9r90 t335 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l27));
                        gm_t7b7esi3n9r90 t336 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l28));
                        gm_tr6ll1dg9imrl t337;
                        GM_ST(uint8_t, (uint8_t *)&t337 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t337 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t337 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t337 + 0), t333);
                        GM_ST(uint8_t, ((uint8_t *)&t337 + 4), t334);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t337 + 16), t335);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t337 + 64), t336);
                        void * t338 = gm_l1;
                        gm_tl874t2atnlh3 t339 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t338) + 72));
                        gm_t8658kcqovtpe t340;
                        memset(&t340, 0, sizeof t340);
                        GM_ST(uint8_t, ((uint8_t *)&t340 + 0), ((uint8_t)20ULL));
                        GM_ST(gm_tr6ll1dg9imrl, ((uint8_t *)&t340 + 16), t337);
                        gm_b0_1 t341 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t332, &t340, t339);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t342 = gm_l29;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t342);
                        goto gm_fdone;
                    }
                }
gm_lb21:;
                {
                    uint8_t t343 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t344 = (uint8_t)(t343 == ((uint8_t)53ULL));
                    if (!t344) {
                        goto gm_lb22;
                    }
                    void * t345 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l30 = t345;
                    void * t346 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l31 = t346;
                    {
                        void * t347 = gm_l0;
                        void * t348 = gm_l30;
                        gm_f_expr_tp86bm9((void *)&F.l32, (void *)NULL, cx, NULL, t347, t348);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t349 = gm_l0;
                        void * t350 = gm_l31;
                        gm_f_expr_tp86bm9((void *)&F.l33, (void *)NULL, cx, NULL, t349, t350);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t351 = gm_l0;
                        gm_t7b7esi3n9r90 t352 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l32));
                        gm_t7b7esi3n9r90 t353 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l33));
                        gm_tthvfhsvm2g0s t354;
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t354 + 0), t352);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t354 + 48), t353);
                        void * t355 = gm_l1;
                        gm_tl874t2atnlh3 t356 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t355) + 72));
                        gm_t8658kcqovtpe t357;
                        memset(&t357, 0, sizeof t357);
                        GM_ST(uint8_t, ((uint8_t *)&t357 + 0), ((uint8_t)40ULL));
                        GM_ST(gm_tthvfhsvm2g0s, ((uint8_t *)&t357 + 16), t354);
                        gm_b0_1 t358 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t351, &t357, t356);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t359 = gm_l1;
                        gm_t88rcucg1b7uk t360 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t359));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t360));
                        goto gm_fdone;
                    }
                }
gm_lb22:;
                {
                    uint8_t t361 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t362 = (uint8_t)(t361 == ((uint8_t)54ULL));
                    if (!t362) {
                        goto gm_lb23;
                    }
                    void * t363 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l34 = t363;
                    {
                        void * t364 = gm_l0;
                        void * t365 = gm_l34;
                        gm_f_expr_tp86bm9((void *)&F.l35, (void *)NULL, cx, NULL, t364, t365);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t366 = gm_l0;
                        gm_t7b7esi3n9r90 t367 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l35));
                        void * t368 = gm_l1;
                        gm_tl874t2atnlh3 t369 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t368) + 72));
                        gm_t8658kcqovtpe t370;
                        memset(&t370, 0, sizeof t370);
                        GM_ST(uint8_t, ((uint8_t *)&t370 + 0), ((uint8_t)41ULL));
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t370 + 16), t367);
                        gm_b0_1 t371 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t366, &t370, t369);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t372 = gm_l1;
                        gm_t88rcucg1b7uk t373 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t372));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t373));
                        goto gm_fdone;
                    }
                }
gm_lb23:;
            }
            {
                {
                    uint8_t t374 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t375 = (uint8_t)(t374 == ((uint8_t)59ULL));
                    if (!t375) {
                        goto gm_lb24;
                    }
                    {
                        memmove(((uint8_t *)&F.l36), ((((uint8_t *)t109) + 8) + 8), 40);
                    }
                    {
                        void * t376 = gm_l0;
                        void * t377 = gm_l1;
                        gm_t710lsrq1m8gk t378 = GM_LD(gm_t710lsrq1m8gk, ((uint8_t *)&F.l36));
                        gm_f_with_expr_g16bcnu((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t376, t377, &t378);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb24:;
                {
                    uint8_t t379 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t380 = (uint8_t)(t379 == ((uint8_t)55ULL));
                    if (!t380) {
                        goto gm_lb25;
                    }
                    void * t381 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l37 = t381;
                    void * t382 = gm_l37;
                    {
                        {
                            uint8_t t383 = GM_LD(uint8_t, (((uint8_t *)t382) + 0));
                            uint8_t t384 = (uint8_t)(t383 == ((uint8_t)0ULL));
                            if (!t384) {
                                goto gm_lb27;
                            }
                            {
                                memmove(((uint8_t *)&gm_l38), (((uint8_t *)t382) + 8), 24);
                            }
                            uint32_t t385 = GM_LD(uint32_t, ((((uint8_t *)t382) + 8) + 24));
                            gm_l39 = t385;
                            {
                                uint32_t t386 = gm_l39;
                                gm_tiilmfd16v3fc t387 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l38));
                                gm_t419mo45g7j0a t388;
                                GM_ST(uint32_t, (uint8_t *)&t388 + 28, 0);
                                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t388 + 0), t387);
                                GM_ST(uint32_t, ((uint8_t *)&t388 + 24), t386);
                                GM_ST(uint8_t, (uint8_t *)&F.l41 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l41 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l41 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l41 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l41 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l41 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l41 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_t419mo45g7j0a, ((uint8_t *)&F.l41 + 16), t388);
                            }
                            goto gm_lb26;
                        }
gm_lb27:;
                        {
                            uint8_t t389 = GM_LD(uint8_t, (((uint8_t *)t382) + 0));
                            uint8_t t390 = (uint8_t)(t389 == ((uint8_t)1ULL));
                            if (!t390) {
                                goto gm_lb28;
                            }
                            void * t391 = GM_LD(void *, (((uint8_t *)t382) + 8));
                            gm_l40 = t391;
                            {
                                void * t392 = gm_l0;
                                void * t393 = gm_l40;
                                gm_t7b7esi3n9r90 t394;
                                gm_f_expr_tp86bm9((void *)&t394, (void *)NULL, cx, NULL, t392, t393);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l41 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l41 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l41 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l41 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l41 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l41 + 16), t394);
                            }
                            goto gm_lb26;
                        }
gm_lb28:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 273, 26);
                    }
gm_lb26:;
                    {
                        memset(&F.l42, 0, sizeof F.l42);
                    }
                    {
                        {
                            void * t395 = gm_l37;
                            uint8_t t396 = (uint8_t)(GM_LD(void *, (((uint8_t *)t395) + 88)) != 0);
                            if (!t396) {
                                goto gm_lb30;
                            }
                            void * t397 = GM_LD(void *, (((uint8_t *)t395) + 88));
                            gm_l43 = t397;
                            {
                                void * t398 = gm_l0;
                                void * t399 = gm_l43;
                                gm_t7b7esi3n9r90 t400;
                                gm_f_expr_tp86bm9((void *)&t400, (void *)NULL, cx, NULL, t398, t399);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l42 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l42 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l42 + 52, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l42 + 56, 0);
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l42), t400);
                                ((uint8_t *)&F.l42)[48] = 1;
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                    }
gm_lb29:;
                    void * t401 = gm_l0;
                    void * t402 = gm_l37;
                    gm_b16_8 t403 = GM_LD(gm_b16_8, (((uint8_t *)t402) + 72));
                    gm_b16_8 t404 = gm_f_exprs_r7m130e((void *)NULL, cx, NULL, t401, t403);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l44 = t404;
                    {
                        void * t405 = gm_l0;
                        void * t406 = gm_l37;
                        gm_b16_8 t407 = GM_LD(gm_b16_8, (((uint8_t *)t406) + 40));
                        void * t408 = gm_l37;
                        gm_b16_8 t409 = GM_LD(gm_b16_8, (((uint8_t *)t408) + 56));
                        gm_b16_8 t410 = gm_l44;
                        gm_t9i04n6j2d1gi t411 = GM_LD(gm_t9i04n6j2d1gi, ((uint8_t *)&F.l41));
                        gm_tf8kfhcnval78 t412 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l42));
                        gm_tihh2qes0hpd4 t413;
                        GM_ST(gm_t9i04n6j2d1gi, ((uint8_t *)&t413 + 0), t411);
                        GM_ST(gm_b16_8, ((uint8_t *)&t413 + 64), t407);
                        GM_ST(gm_b16_8, ((uint8_t *)&t413 + 80), t409);
                        GM_ST(gm_b16_8, ((uint8_t *)&t413 + 96), t410);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t413 + 112), t412);
                        void * t414 = gm_l1;
                        gm_tl874t2atnlh3 t415 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t414) + 72));
                        gm_t8658kcqovtpe t416;
                        GM_ST(uint8_t, (uint8_t *)&t416 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t416 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t416 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t416 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t416 + 192, 0);
                        GM_ST(uint64_t, (uint8_t *)&t416 + 200, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t416 + 0), ((uint8_t)13ULL));
                        GM_ST(gm_tihh2qes0hpd4, ((uint8_t *)&t416 + 16), t413);
                        gm_b0_1 t417 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t405, &t416, t415);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t418 = gm_l1;
                        gm_t88rcucg1b7uk t419 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t418));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t419));
                        goto gm_fdone;
                    }
                }
gm_lb25:;
            }
            {
                {
                    uint8_t t420 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t421 = (uint8_t)(t420 == ((uint8_t)1ULL));
                    if (!t421) {
                        goto gm_lb31;
                    }
                    double t422 = GM_LD(double, ((((uint8_t *)t109) + 8) + 8));
                    gm_l45 = t422;
                    void * t423 = gm_l0;
                    void * t424 = gm_l1;
                    double t425 = gm_l45;
                    gm_f_float_value_o4b87lc((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t423, t424, t425);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb31:;
                {
                    uint8_t t426 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t427 = (uint8_t)(t426 == ((uint8_t)3ULL));
                    if (!t427) {
                        goto gm_lb32;
                    }
                    uint8_t t428 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 8));
                    gm_l46 = t428;
                    void * t429 = gm_l1;
                    gm_t88rcucg1b7uk t430 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t429));
                    uint8_t t431 = gm_l46;
                    if (t431) {
                        gm_l147 = ((uint64_t)1ULL);
                    } else {
                        gm_l147 = ((uint64_t)0ULL);
                    }
                    uint64_t t432 = gm_l147;
                    gm_tfbnciphf3261 t433;
                    GM_ST(uint32_t, (uint8_t *)&t433 + 4, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t433 + 0), t430);
                    GM_ST(uint64_t, ((uint8_t *)&t433 + 8), t432);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tfbnciphf3261, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t433);
                    goto gm_fdone;
                }
gm_lb32:;
                {
                    uint8_t t434 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t435 = (uint8_t)(t434 == ((uint8_t)6ULL));
                    if (!t435) {
                        goto gm_lb33;
                    }
                    {
                        {
                            {
                                void * t436 = gm_l0;
                                void * t437 = gm_l1;
                                gm_t88rcucg1b7uk t438 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t437));
                                gm_f_word_1sfojus((void *)&gm_l148, (void *)NULL, cx, NULL, t436, t438, ((uint64_t)0ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t439 = (uint8_t)((((uint8_t *)&gm_l148))[48] != 0);
                            if (!t439) {
                                goto gm_lb35;
                            }
                            {
                                memmove(((uint8_t *)&F.l47), ((uint8_t *)&gm_l148), 48);
                            }
                            {
                                memmove(gm_out, ((uint8_t *)&F.l47), 48);
                                goto gm_fdone;
                            }
                        }
gm_lb35:;
                    }
gm_lb34:;
                    void * t440 = gm_l0;
                    void * t441 = gm_l1;
                    gm_t88rcucg1b7uk t442 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t441));
                    uint32_t t443 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t440, t442);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l48 = t443;
                    {
                        void * t444 = gm_l0;
                        uint32_t t445 = gm_l48;
                        gm_tf8kfhcnval78 t446;
                        memset(&t446, 0, sizeof t446);
                        gm_t9qkh0rsooc8d t447;
                        GM_ST(uint8_t, ((uint8_t *)&t447 + 0), ((uint8_t)0ULL));
                        gm_tg85uffmq8b38 t448;
                        GM_ST(uint8_t, (uint8_t *)&t448 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t448 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t448 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t448 + 0), t445);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t448 + 4), t447);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t448 + 16), t446);
                        void * t449 = gm_l1;
                        gm_tl874t2atnlh3 t450 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t449) + 72));
                        gm_t8658kcqovtpe t451;
                        memset(&t451, 0, sizeof t451);
                        GM_ST(uint8_t, ((uint8_t *)&t451 + 0), ((uint8_t)15ULL));
                        GM_ST(gm_tg85uffmq8b38, ((uint8_t *)&t451 + 16), t448);
                        gm_b0_1 t452 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t444, &t451, t450);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t453 = gm_l48;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t453);
                        goto gm_fdone;
                    }
                }
gm_lb33:;
                {
                    {
                        {
                            uint8_t t454 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t455 = (uint8_t)(t454 == ((uint8_t)15ULL));
                            if (!t455) {
                                goto gm_lb38;
                            }
                            goto gm_lb37;
                        }
gm_lb38:;
                        {
                            uint8_t t456 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t457 = (uint8_t)(t456 == ((uint8_t)16ULL));
                            if (!t457) {
                                goto gm_lb39;
                            }
                            goto gm_lb37;
                        }
gm_lb39:;
                        {
                            uint8_t t458 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t459 = (uint8_t)(t458 == ((uint8_t)17ULL));
                            if (!t459) {
                                goto gm_lb40;
                            }
                            goto gm_lb37;
                        }
gm_lb40:;
                        {
                            uint8_t t460 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t461 = (uint8_t)(t460 == ((uint8_t)14ULL));
                            if (!t461) {
                                goto gm_lb41;
                            }
                            goto gm_lb37;
                        }
gm_lb41:;
                        {
                            uint8_t t462 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t463 = (uint8_t)(t462 == ((uint8_t)18ULL));
                            if (!t463) {
                                goto gm_lb42;
                            }
                            goto gm_lb37;
                        }
gm_lb42:;
                        {
                            uint8_t t464 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t465 = (uint8_t)(t464 == ((uint8_t)19ULL));
                            if (!t465) {
                                goto gm_lb43;
                            }
                            goto gm_lb37;
                        }
gm_lb43:;
                        {
                            uint8_t t466 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t467 = (uint8_t)(t466 == ((uint8_t)20ULL));
                            if (!t467) {
                                goto gm_lb44;
                            }
                            goto gm_lb37;
                        }
gm_lb44:;
                        goto gm_lb36;
                    }
gm_lb37:;
                    {
                        {
                            void * t468 = gm_l1;
                            uint8_t t469 = GM_LD(uint8_t, ((((uint8_t *)t468) + 8) + 0));
                            uint8_t t470 = (uint8_t)(t469 == ((uint8_t)14ULL));
                            if (!t470) {
                                goto gm_lb46;
                            }
                            gm_tl874t2atnlh3 t471 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t468) + 8) + 8) + 16));
                            gm_l49 = t471;
                            {
                                void * t472 = gm_l0;
                                gm_tl874t2atnlh3 t473 = gm_l49;
                                void * t474 = gm_l1;
                                gm_t88rcucg1b7uk t475 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t474));
                                gm_f_const_word_jjfe4s1((void *)&gm_l149, (void *)NULL, cx, NULL, t472, t473, t475);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t476 = (uint8_t)((((uint8_t *)&gm_l149))[48] != 0);
                            if (!t476) {
                                goto gm_lb46;
                            }
                            {
                                memmove(((uint8_t *)&F.l50), ((uint8_t *)&gm_l149), 48);
                            }
                            {
                                memmove(gm_out, ((uint8_t *)&F.l50), 48);
                                goto gm_fdone;
                            }
                        }
gm_lb46:;
                    }
gm_lb45:;
                    {
                        {
                            void * t477 = gm_l1;
                            uint8_t t478 = GM_LD(uint8_t, ((((uint8_t *)t477) + 8) + 0));
                            uint8_t t479 = (uint8_t)(t478 == ((uint8_t)19ULL));
                            if (!t479) {
                                goto gm_lb48;
                            }
                            void * t480 = GM_LD(void *, ((((uint8_t *)t477) + 8) + 8));
                            gm_l51 = t480;
                            uint32_t t481 = GM_LD(uint32_t, (((((uint8_t *)t477) + 8) + 8) + 8));
                            gm_l52 = t481;
                            void * t482 = gm_l0;
                            void * t483 = gm_l51;
                            gm_t88rcucg1b7uk t484 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t483));
                            uint8_t t485 = gm_f_is_bits_pbijkuf(t482, GM_CONV(gm_csguankko4lmhd, t484));
                            if (!t485) {
                                goto gm_lb48;
                            }
                            {
                                void * t486 = gm_l0;
                                void * t487 = gm_l51;
                                gm_f_expr_tp86bm9((void *)&F.l53, (void *)NULL, cx, NULL, t486, t487);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t488 = gm_l0;
                            void * t489 = gm_l1;
                            gm_t88rcucg1b7uk t490 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t489));
                            uint32_t t491 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t488, t490);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l54 = t491;
                            {
                                void * t492 = gm_l0;
                                uint32_t t493 = gm_l54;
                                uint32_t t494 = gm_l52;
                                gm_t7b7esi3n9r90 t495 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l53));
                                gm_tcpisgbff1dqv t496;
                                GM_ST(uint32_t, (uint8_t *)&t496 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t496 + 8, 0);
                                GM_ST(uint32_t, (uint8_t *)&t496 + 68, 0);
                                GM_ST(uint64_t, (uint8_t *)&t496 + 72, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t496 + 0), t493);
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t496 + 16), t495);
                                GM_ST(uint32_t, ((uint8_t *)&t496 + 64), t494);
                                void * t497 = gm_l1;
                                gm_tl874t2atnlh3 t498 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t497) + 72));
                                gm_t8658kcqovtpe t499;
                                memset(&t499, 0, sizeof t499);
                                GM_ST(uint8_t, ((uint8_t *)&t499 + 0), ((uint8_t)21ULL));
                                GM_ST(gm_tcpisgbff1dqv, ((uint8_t *)&t499 + 16), t496);
                                gm_b0_1 t500 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t492, &t499, t498);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                uint32_t t501 = gm_l54;
                                memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t501);
                                goto gm_fdone;
                            }
                        }
gm_lb48:;
                    }
gm_lb47:;
                    {
                        void * t502 = gm_l0;
                        void * t503 = gm_l1;
                        gm_f_place_oohr45n((void *)&gm_l150, (void *)NULL, cx, NULL, t502, t503);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t504 = (uint8_t)((((uint8_t *)&gm_l150))[56] != 0);
                    if (t504) {
                        memmove(((uint8_t *)&F.l55), ((uint8_t *)&gm_l150), 56);
                    } else {
                        void * t505 = gm_l0;
                        void * t506 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t505, t506);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t507 = gm_l2;
                        void * t508 = gm_l1;
                        gm_t88rcucg1b7uk t509 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t508));
                        gm_f_layout_a5ovnrm((void *)&gm_l151, (void *)NULL, cx, NULL, t507, t509);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t510 = GM_LD(uint64_t, ((uint8_t *)&gm_l151));
                    uint8_t t511 = ((t510 == ((uint64_t)0ULL)));
                    if (t511) {
                        void * t512 = gm_l1;
                        gm_t88rcucg1b7uk t513 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t512));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t513));
                        goto gm_fdone;
                    }
                    {
                        void * t514 = gm_l0;
                        void * t515 = gm_l1;
                        gm_t88rcucg1b7uk t516 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t515));
                        void * t517 = gm_l1;
                        gm_tl874t2atnlh3 t518 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t517) + 72));
                        gm_tlg23kb3oj23s t519 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l55));
                        gm_f_load_go4fgkp((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t514, &t519, t516, t518);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb36:;
            }
            {
                {
                    uint8_t t520 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t521 = (uint8_t)(t520 == ((uint8_t)22ULL));
                    if (!t521) {
                        goto gm_lb49;
                    }
                    void * t522 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l56 = t522;
                    {
                        void * t523 = gm_l0;
                        void * t524 = gm_l56;
                        gm_f_operand_place_cdle4ls((void *)&gm_l152, (void *)NULL, cx, NULL, t523, t524);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t525 = (uint8_t)((((uint8_t *)&gm_l152))[56] != 0);
                    if (t525) {
                        memmove(((uint8_t *)&F.l57), ((uint8_t *)&gm_l152), 56);
                    } else {
                        void * t526 = gm_l0;
                        void * t527 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t526, t527);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t528 = gm_l0;
                        void * t529 = gm_l0;
                        gm_tlg23kb3oj23s t530 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l57));
                        uint64_t t531 = gm_f_ptr_size_lig81gu((void *)NULL, cx, NULL, t529);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tb31k5l794t7p t532;
                        GM_ST(uint32_t, (uint8_t *)&t532 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t532 + 0), ((uint32_t)1ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t532 + 8), t531);
                        gm_tfqmtuprvunod t533;
                        memset(&t533, 0, sizeof t533);
                        GM_ST(uint8_t, ((uint8_t *)&t533 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t533 + 16), t532);
                        gm_tlg23kb3oj23s t534;
                        gm_f_project_6hpd48e((void *)&t534, (void *)NULL, cx, NULL, &t530, &t533);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t535 = gm_l1;
                        gm_t88rcucg1b7uk t536 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t535));
                        void * t537 = gm_l1;
                        gm_tl874t2atnlh3 t538 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t537) + 72));
                        gm_f_load_go4fgkp((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t528, &t534, t536, t538);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb49:;
                {
                    uint8_t t539 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t540 = (uint8_t)(t539 == ((uint8_t)23ULL));
                    if (!t540) {
                        goto gm_lb50;
                    }
                    void * t541 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l58 = t541;
                    {
                        void * t542 = gm_l0;
                        void * t543 = gm_l58;
                        gm_f_operand_place_cdle4ls((void *)&gm_l153, (void *)NULL, cx, NULL, t542, t543);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t544 = (uint8_t)((((uint8_t *)&gm_l153))[56] != 0);
                    if (t544) {
                        memmove(((uint8_t *)&F.l59), ((uint8_t *)&gm_l153), 56);
                    } else {
                        void * t545 = gm_l0;
                        void * t546 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t545, t546);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t547 = gm_l0;
                        gm_tb31k5l794t7p t548;
                        GM_ST(uint32_t, (uint8_t *)&t548 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t548 + 0), ((uint32_t)0ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t548 + 8), ((uint64_t)0ULL));
                        gm_tfqmtuprvunod t549;
                        memset(&t549, 0, sizeof t549);
                        GM_ST(uint8_t, ((uint8_t *)&t549 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t549 + 16), t548);
                        gm_tlg23kb3oj23s t550;
                        gm_f_project_6hpd48e((void *)&t550, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l59)), &t549);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t551 = gm_l1;
                        gm_t88rcucg1b7uk t552 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t551));
                        void * t553 = gm_l1;
                        gm_tl874t2atnlh3 t554 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t553) + 72));
                        gm_f_load_go4fgkp((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t547, &t550, t552, t554);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb50:;
                {
                    uint8_t t555 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t556 = (uint8_t)(t555 == ((uint8_t)24ULL));
                    if (!t556) {
                        goto gm_lb51;
                    }
                    void * t557 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l60 = t557;
                    {
                        void * t558 = gm_l0;
                        void * t559 = gm_l60;
                        gm_f_place_oohr45n((void *)&gm_l154, (void *)NULL, cx, NULL, t558, t559);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t560 = (uint8_t)((((uint8_t *)&gm_l154))[56] != 0);
                    if (t560) {
                        memmove(((uint8_t *)&F.l61), ((uint8_t *)&gm_l154), 56);
                    } else {
                        void * t561 = gm_l0;
                        void * t562 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t561, t562);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    void * t563 = gm_l0;
                    void * t564 = (void *)((uint8_t *)&F.l61);
                    gm_f_mark_addressed_t8qojin(t563, t564);
                    void * t565 = gm_l0;
                    void * t566 = gm_l1;
                    gm_t88rcucg1b7uk t567 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t566));
                    uint32_t t568 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t565, t567);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l62 = t568;
                    {
                        void * t569 = gm_l0;
                        uint32_t t570 = gm_l62;
                        gm_tlg23kb3oj23s t571 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l61));
                        gm_tlpcrb3vu6o2d t572;
                        GM_ST(uint32_t, (uint8_t *)&t572 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t572 + 0), t570);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t572 + 8), t571);
                        void * t573 = gm_l1;
                        gm_tl874t2atnlh3 t574 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t573) + 72));
                        gm_t8658kcqovtpe t575;
                        memset(&t575, 0, sizeof t575);
                        GM_ST(uint8_t, ((uint8_t *)&t575 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_tlpcrb3vu6o2d, ((uint8_t *)&t575 + 16), t572);
                        gm_b0_1 t576 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t569, &t575, t574);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t577 = gm_l62;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t577);
                        goto gm_fdone;
                    }
                }
gm_lb51:;
            }
            {
                {
                    uint8_t t578 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t579 = (uint8_t)(t578 == ((uint8_t)26ULL));
                    if (!t579) {
                        goto gm_lb52;
                    }
                    uint32_t t580 = GM_LD(uint32_t, ((((uint8_t *)t109) + 8) + 8));
                    gm_l63 = t580;
                    void * t581 = gm_l0;
                    void * t582 = gm_l1;
                    gm_t88rcucg1b7uk t583 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t582));
                    uint32_t t584 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t581, t583);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l64 = t584;
                    {
                        void * t585 = gm_l0;
                        uint32_t t586 = gm_l64;
                        uint32_t t587 = gm_l63;
                        void * t588 = gm_l2;
                        void * t589 = (void *)(((uint8_t *)t588) + 8);
                        void * t590 = gm_l1;
                        gm_t88rcucg1b7uk t591 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t590));
                        gm_f_kind_jcnt4hm((void *)&gm_l156, t589, GM_CONV(gm_csguankko4lmhd, t591));
                        {
                            {
                                uint8_t t592 = GM_LD(uint8_t, (((uint8_t *)&gm_l156) + 0));
                                uint8_t t593 = (uint8_t)(t592 == ((uint8_t)15ULL));
                                if (!t593) {
                                    goto gm_lb54;
                                }
                                gm_l155 = ((uint8_t)1);
                                goto gm_lb53;
                            }
gm_lb54:;
                            {
                                gm_l155 = ((uint8_t)0);
                                goto gm_lb53;
                            }
gm_lb55:;
                            gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 322, 34);
                        }
gm_lb53:;
                        uint8_t t594 = gm_l155;
                        gm_tilqfqdpj446h t595;
                        GM_ST(uint8_t, (uint8_t *)&t595 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t595 + 10, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t595 + 0), t586);
                        GM_ST(uint32_t, ((uint8_t *)&t595 + 4), t587);
                        GM_ST(uint8_t, ((uint8_t *)&t595 + 8), t594);
                        void * t596 = gm_l1;
                        gm_tl874t2atnlh3 t597 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t596) + 72));
                        gm_t8658kcqovtpe t598;
                        memset(&t598, 0, sizeof t598);
                        GM_ST(uint8_t, ((uint8_t *)&t598 + 0), ((uint8_t)16ULL));
                        GM_ST(gm_tilqfqdpj446h, ((uint8_t *)&t598 + 16), t595);
                        gm_b0_1 t599 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t585, &t598, t597);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t600 = gm_l64;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t600);
                        goto gm_fdone;
                    }
                }
gm_lb52:;
                {
                    uint8_t t601 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t602 = (uint8_t)(t601 == ((uint8_t)27ULL));
                    if (!t602) {
                        goto gm_lb56;
                    }
                    uint32_t t603 = GM_LD(uint32_t, ((((uint8_t *)t109) + 8) + 8));
                    gm_l65 = t603;
                    void * t604 = gm_l0;
                    void * t605 = gm_l1;
                    gm_t88rcucg1b7uk t606 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t605));
                    uint32_t t607 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t604, t606);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l66 = t607;
                    {
                        void * t608 = gm_l0;
                        uint32_t t609 = gm_l66;
                        uint32_t t610 = gm_l65;
                        gm_tcc1rq4n1avb2 t611;
                        GM_ST(uint32_t, ((uint8_t *)&t611 + 0), t609);
                        GM_ST(uint32_t, ((uint8_t *)&t611 + 4), t610);
                        void * t612 = gm_l1;
                        gm_tl874t2atnlh3 t613 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t612) + 72));
                        gm_t8658kcqovtpe t614;
                        memset(&t614, 0, sizeof t614);
                        GM_ST(uint8_t, ((uint8_t *)&t614 + 0), ((uint8_t)17ULL));
                        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t614 + 16), t611);
                        gm_b0_1 t615 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t608, &t614, t613);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t616 = gm_l66;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t616);
                        goto gm_fdone;
                    }
                }
gm_lb56:;
                {
                    uint8_t t617 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t618 = (uint8_t)(t617 == ((uint8_t)28ULL));
                    if (!t618) {
                        goto gm_lb57;
                    }
                    uint32_t t619 = GM_LD(uint32_t, ((((uint8_t *)t109) + 8) + 8));
                    gm_l67 = t619;
                    void * t620 = gm_l0;
                    void * t621 = gm_l1;
                    gm_t88rcucg1b7uk t622 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t621));
                    uint32_t t623 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t620, t622);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l68 = t623;
                    {
                        void * t624 = gm_l0;
                        uint32_t t625 = gm_l68;
                        uint32_t t626 = gm_l67;
                        gm_tcc1rq4n1avb2 t627;
                        GM_ST(uint32_t, ((uint8_t *)&t627 + 0), t625);
                        GM_ST(uint32_t, ((uint8_t *)&t627 + 4), t626);
                        void * t628 = gm_l1;
                        gm_tl874t2atnlh3 t629 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t628) + 72));
                        gm_t8658kcqovtpe t630;
                        memset(&t630, 0, sizeof t630);
                        GM_ST(uint8_t, ((uint8_t *)&t630 + 0), ((uint8_t)18ULL));
                        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t630 + 16), t627);
                        gm_b0_1 t631 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t624, &t630, t629);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t632 = gm_l68;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t632);
                        goto gm_fdone;
                    }
                }
gm_lb57:;
            }
            {
                {
                    uint8_t t633 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t634 = (uint8_t)(t633 == ((uint8_t)29ULL));
                    if (!t634) {
                        goto gm_lb58;
                    }
                    gm_t9qkh0rsooc8d t635 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t109) + 8) + 8));
                    gm_l69 = t635;
                    void * t636 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l70 = t636;
                    {
                        void * t637 = gm_l0;
                        void * t638 = gm_l70;
                        gm_f_expr_tp86bm9((void *)&F.l71, (void *)NULL, cx, NULL, t637, t638);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t639 = gm_l0;
                    void * t640 = gm_l1;
                    gm_t88rcucg1b7uk t641 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t640));
                    uint32_t t642 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t639, t641);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l72 = t642;
                    {
                        void * t643 = gm_l0;
                        uint32_t t644 = gm_l72;
                        gm_t9qkh0rsooc8d t645 = gm_l69;
                        gm_t7b7esi3n9r90 t646 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l71));
                        gm_tbto4k5jg9fve t647;
                        GM_ST(uint8_t, (uint8_t *)&t647 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t647 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t647 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t647 + 0), t644);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t647 + 4), t645);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t647 + 16), t646);
                        void * t648 = gm_l1;
                        gm_tl874t2atnlh3 t649 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t648) + 72));
                        gm_t8658kcqovtpe t650;
                        memset(&t650, 0, sizeof t650);
                        GM_ST(uint8_t, ((uint8_t *)&t650 + 0), ((uint8_t)4ULL));
                        GM_ST(gm_tbto4k5jg9fve, ((uint8_t *)&t650 + 16), t647);
                        gm_b0_1 t651 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t643, &t650, t649);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t652 = gm_l72;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t652);
                        goto gm_fdone;
                    }
                }
gm_lb58:;
                {
                    uint8_t t653 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t654 = (uint8_t)(t653 == ((uint8_t)30ULL));
                    if (!t654) {
                        goto gm_lb59;
                    }
                    gm_ts6oqppjh0ba3 t655 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t109) + 8) + 8));
                    gm_l73 = t655;
                    void * t656 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l74 = t656;
                    void * t657 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 16));
                    gm_l75 = t657;
                    {
                        void * t658 = gm_l0;
                        void * t659 = gm_l74;
                        gm_f_expr_tp86bm9((void *)&F.l76, (void *)NULL, cx, NULL, t658, t659);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t660 = gm_l0;
                        void * t661 = gm_l75;
                        gm_f_expr_tp86bm9((void *)&F.l77, (void *)NULL, cx, NULL, t660, t661);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t662 = gm_l0;
                    void * t663 = gm_l1;
                    gm_t88rcucg1b7uk t664 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t663));
                    uint32_t t665 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t662, t664);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l78 = t665;
                    {
                        void * t666 = gm_l0;
                        uint32_t t667 = gm_l78;
                        gm_ts6oqppjh0ba3 t668 = gm_l73;
                        gm_t7b7esi3n9r90 t669 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l76));
                        gm_t7b7esi3n9r90 t670 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l77));
                        gm_t1ctgp8j1v2as t671;
                        GM_ST(uint16_t, (uint8_t *)&t671 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t671 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t671 + 0), t667);
                        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t671 + 4), t668);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t671 + 16), t669);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t671 + 64), t670);
                        void * t672 = gm_l1;
                        gm_tl874t2atnlh3 t673 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t672) + 72));
                        gm_t8658kcqovtpe t674;
                        memset(&t674, 0, sizeof t674);
                        GM_ST(uint8_t, ((uint8_t *)&t674 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_t1ctgp8j1v2as, ((uint8_t *)&t674 + 16), t671);
                        gm_b0_1 t675 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t666, &t674, t673);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t676 = gm_l78;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t676);
                        goto gm_fdone;
                    }
                }
gm_lb59:;
                {
                    uint8_t t677 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t678 = (uint8_t)(t677 == ((uint8_t)43ULL));
                    if (!t678) {
                        goto gm_lb60;
                    }
                    void * t679 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l79 = t679;
                    void * t680 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l80 = t680;
                    uint8_t t681 = GM_LD(uint8_t, (((((uint8_t *)t109) + 8) + 8) + 16));
                    gm_l81 = t681;
                    {
                        void * t682 = gm_l0;
                        void * t683 = gm_l79;
                        gm_f_expr_tp86bm9((void *)&F.l82, (void *)NULL, cx, NULL, t682, t683);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t684 = gm_l0;
                        void * t685 = gm_l80;
                        gm_f_expr_tp86bm9((void *)&F.l83, (void *)NULL, cx, NULL, t684, t685);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t686 = gm_l0;
                    void * t687 = gm_l1;
                    gm_t88rcucg1b7uk t688 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t687));
                    uint32_t t689 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t686, t688);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l84 = t689;
                    {
                        void * t690 = gm_l0;
                        uint32_t t691 = gm_l84;
                        uint8_t t692 = gm_l81;
                        gm_t7b7esi3n9r90 t693 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l82));
                        gm_t7b7esi3n9r90 t694 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l83));
                        gm_tr6ll1dg9imrl t695;
                        GM_ST(uint8_t, (uint8_t *)&t695 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t695 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t695 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t695 + 0), t691);
                        GM_ST(uint8_t, ((uint8_t *)&t695 + 4), t692);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t695 + 16), t693);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t695 + 64), t694);
                        void * t696 = gm_l1;
                        gm_tl874t2atnlh3 t697 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t696) + 72));
                        gm_t8658kcqovtpe t698;
                        memset(&t698, 0, sizeof t698);
                        GM_ST(uint8_t, ((uint8_t *)&t698 + 0), ((uint8_t)5ULL));
                        GM_ST(gm_tr6ll1dg9imrl, ((uint8_t *)&t698 + 16), t695);
                        gm_b0_1 t699 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t690, &t698, t697);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t700 = gm_l84;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t700);
                        goto gm_fdone;
                    }
                }
gm_lb60:;
            }
            {
                {
                    uint8_t t701 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t702 = (uint8_t)(t701 == ((uint8_t)31ULL));
                    if (!t702) {
                        goto gm_lb61;
                    }
                    uint8_t t703 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 8));
                    gm_l85 = t703;
                    void * t704 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l86 = t704;
                    void * t705 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 16));
                    gm_l87 = t705;
                    void * t706 = gm_l0;
                    void * t707 = gm_l1;
                    uint8_t t708 = gm_l85;
                    void * t709 = gm_l86;
                    void * t710 = gm_l87;
                    gm_f_logic_9o6bp90((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t706, t707, t708, t709, t710);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb61:;
                {
                    uint8_t t711 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t712 = (uint8_t)(t711 == ((uint8_t)32ULL));
                    if (!t712) {
                        goto gm_lb62;
                    }
                    gm_tmn7n0n9raou5 t713 = GM_LD(gm_tmn7n0n9raou5, ((((uint8_t *)t109) + 8) + 8));
                    gm_l88 = t713;
                    void * t714 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l89 = t714;
                    gm_tmn7n0n9raou5 t715 = gm_l88;
                    uint8_t t716 = GM_LD(uint8_t, (((uint8_t *)&t715) + 0));
                    uint8_t t717 = (uint8_t)((t716 == ((uint8_t)14ULL)));
                    gm_tmn7n0n9raou5 t718;
                    GM_ST(uint8_t, (uint8_t *)&t718 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t718 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t718 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t718 + 0), ((uint8_t)14ULL));
                    if (t717) {
                        void * t719 = gm_l0;
                        void * t720 = gm_l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t719, t720);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t721 = gm_l0;
                        void * t722 = gm_l89;
                        gm_f_expr_tp86bm9((void *)&F.l90, (void *)NULL, cx, NULL, t721, t722);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_tmn7n0n9raou5 t723 = gm_l88;
                    uint8_t t724 = GM_LD(uint8_t, (((uint8_t *)&t723) + 0));
                    uint8_t t725 = (uint8_t)((t724 == ((uint8_t)7ULL)));
                    gm_tmn7n0n9raou5 t726;
                    GM_ST(uint8_t, (uint8_t *)&t726 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t726 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t726 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t726 + 0), ((uint8_t)7ULL));
                    if (t725) {
                        void * t727 = gm_l1;
                        gm_t88rcucg1b7uk t728 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t727));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t728));
                        goto gm_fdone;
                    }
                    void * t729 = gm_l0;
                    void * t730 = gm_l1;
                    gm_t88rcucg1b7uk t731 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t730));
                    uint32_t t732 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t729, t731);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l91 = t732;
                    {
                        void * t733 = gm_l0;
                        uint32_t t734 = gm_l91;
                        gm_tmn7n0n9raou5 t735 = gm_l88;
                        gm_t7b7esi3n9r90 t736 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l90));
                        gm_t5hdm76ui2uro t737;
                        GM_ST(uint32_t, (uint8_t *)&t737 + 12, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t737 + 0), t734);
                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t737 + 4), t735);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t737 + 16), t736);
                        void * t738 = gm_l1;
                        gm_tl874t2atnlh3 t739 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t738) + 72));
                        gm_t8658kcqovtpe t740;
                        memset(&t740, 0, sizeof t740);
                        GM_ST(uint8_t, ((uint8_t *)&t740 + 0), ((uint8_t)6ULL));
                        GM_ST(gm_t5hdm76ui2uro, ((uint8_t *)&t740 + 16), t737);
                        gm_b0_1 t741 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t733, &t740, t739);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t742 = gm_l91;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t742);
                        goto gm_fdone;
                    }
                }
gm_lb62:;
                {
                    uint8_t t743 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t744 = (uint8_t)(t743 == ((uint8_t)33ULL));
                    if (!t744) {
                        goto gm_lb63;
                    }
                    gm_t8588ma2cr9d7 t745 = GM_LD(gm_t8588ma2cr9d7, ((((uint8_t *)t109) + 8) + 8));
                    gm_l92 = t745;
                    gm_b16_8 t746 = GM_LD(gm_b16_8, (((((uint8_t *)t109) + 8) + 8) + 16));
                    gm_l93 = t746;
                    {
                        {
                            uint8_t t747 = GM_LD(uint8_t, (((uint8_t *)&gm_l92) + 0));
                            uint8_t t748 = (uint8_t)(t747 == ((uint8_t)65ULL));
                            if (!t748) {
                                goto gm_lb65;
                            }
                            void * t749 = gm_l0;
                            void * t750 = gm_l1;
                            gm_b16_8 t751 = gm_l93;
                            gm_b0_1 t752 = gm_f_assert__nol4kp3((void *)NULL, cx, NULL, t749, t750, t751);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t753 = gm_l1;
                            gm_t88rcucg1b7uk t754 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t753));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t754));
                            goto gm_fdone;
                        }
gm_lb65:;
                        {
                            uint8_t t755 = GM_LD(uint8_t, (((uint8_t *)&gm_l92) + 0));
                            uint8_t t756 = (uint8_t)(t755 == ((uint8_t)85ULL));
                            if (!t756) {
                                goto gm_lb66;
                            }
                            void * t757 = gm_l1;
                            gm_t88rcucg1b7uk t758 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t757));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t758));
                            goto gm_fdone;
                        }
gm_lb66:;
                        {
                            {
                                {
                                    uint8_t t759 = GM_LD(uint8_t, (((uint8_t *)&gm_l92) + 0));
                                    uint8_t t760 = (uint8_t)(t759 == ((uint8_t)37ULL));
                                    if (!t760) {
                                        goto gm_lb69;
                                    }
                                    goto gm_lb68;
                                }
gm_lb69:;
                                {
                                    uint8_t t761 = GM_LD(uint8_t, (((uint8_t *)&gm_l92) + 0));
                                    uint8_t t762 = (uint8_t)(t761 == ((uint8_t)38ULL));
                                    if (!t762) {
                                        goto gm_lb70;
                                    }
                                    goto gm_lb68;
                                }
gm_lb70:;
                                {
                                    uint8_t t763 = GM_LD(uint8_t, (((uint8_t *)&gm_l92) + 0));
                                    uint8_t t764 = (uint8_t)(t763 == ((uint8_t)39ULL));
                                    if (!t764) {
                                        goto gm_lb71;
                                    }
                                    goto gm_lb68;
                                }
gm_lb71:;
                                {
                                    uint8_t t765 = GM_LD(uint8_t, (((uint8_t *)&gm_l92) + 0));
                                    uint8_t t766 = (uint8_t)(t765 == ((uint8_t)40ULL));
                                    if (!t766) {
                                        goto gm_lb72;
                                    }
                                    goto gm_lb68;
                                }
gm_lb72:;
                                goto gm_lb67;
                            }
gm_lb68:;
                            void * t767 = gm_l0;
                            void * t768 = gm_l1;
                            gm_t8588ma2cr9d7 t769 = gm_l92;
                            gm_b16_8 t770 = gm_l93;
                            gm_f_get_d0bmskj((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t767, t768, t769, t770);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
gm_lb67:;
                        {
                            goto gm_lb64;
                        }
gm_lb73:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 365, 13);
                    }
gm_lb64:;
                    void * t771 = gm_l0;
                    gm_b16_8 t772 = gm_l93;
                    gm_b16_8 t773 = gm_f_exprs_r7m130e((void *)NULL, cx, NULL, t771, t772);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l94 = t773;
                    {
                        void * t774 = gm_l2;
                        void * t775 = gm_l1;
                        gm_t88rcucg1b7uk t776 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t775));
                        gm_f_layout_a5ovnrm((void *)&gm_l158, (void *)NULL, cx, NULL, t774, t776);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t777 = GM_LD(uint64_t, ((uint8_t *)&gm_l158));
                    uint8_t t778 = ((t777 == ((uint64_t)0ULL)));
                    if (t778) {
                        gm_l157 = ((uint8_t)1);
                    } else {
                        void * t779 = gm_l0;
                        void * t780 = gm_l1;
                        uint8_t t781 = gm_f_diverges_p3okmol(t779, t780);
                        gm_l157 = t781;
                    }
                    uint8_t t782 = gm_l157;
                    if (t782) {
                        {
                            void * t783 = gm_l0;
                            gm_t9805qtonbsag t784;
                            memset(&t784, 0, sizeof t784);
                            gm_t8588ma2cr9d7 t785 = gm_l92;
                            gm_b16_8 t786 = gm_l94;
                            gm_te4bkgqfi01mk t787;
                            GM_ST(uint32_t, (uint8_t *)&t787 + 20, 0);
                            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t787 + 0), t784);
                            GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t787 + 8), t785);
                            GM_ST(gm_b16_8, ((uint8_t *)&t787 + 24), t786);
                            void * t788 = gm_l1;
                            gm_tl874t2atnlh3 t789 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t788) + 72));
                            gm_t8658kcqovtpe t790;
                            memset(&t790, 0, sizeof t790);
                            GM_ST(uint8_t, ((uint8_t *)&t790 + 0), ((uint8_t)7ULL));
                            GM_ST(gm_te4bkgqfi01mk, ((uint8_t *)&t790 + 16), t787);
                            gm_b0_1 t791 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t783, &t790, t789);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t792 = gm_l1;
                            gm_t88rcucg1b7uk t793 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t792));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t793));
                            goto gm_fdone;
                        }
                    }
                    void * t794 = gm_l0;
                    void * t795 = gm_l1;
                    gm_t88rcucg1b7uk t796 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t795));
                    uint32_t t797 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t794, t796);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l95 = t797;
                    {
                        void * t798 = gm_l0;
                        uint32_t t799 = gm_l95;
                        gm_t9805qtonbsag t800;
                        GM_ST(uint8_t, (uint8_t *)&t800 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t800 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t800), t799);
                        ((uint8_t *)&t800)[4] = 1;
                        gm_t8588ma2cr9d7 t801 = gm_l92;
                        gm_b16_8 t802 = gm_l94;
                        gm_te4bkgqfi01mk t803;
                        GM_ST(uint32_t, (uint8_t *)&t803 + 20, 0);
                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t803 + 0), t800);
                        GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t803 + 8), t801);
                        GM_ST(gm_b16_8, ((uint8_t *)&t803 + 24), t802);
                        void * t804 = gm_l1;
                        gm_tl874t2atnlh3 t805 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t804) + 72));
                        gm_t8658kcqovtpe t806;
                        memset(&t806, 0, sizeof t806);
                        GM_ST(uint8_t, ((uint8_t *)&t806 + 0), ((uint8_t)7ULL));
                        GM_ST(gm_te4bkgqfi01mk, ((uint8_t *)&t806 + 16), t803);
                        gm_b0_1 t807 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t798, &t806, t805);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t808 = gm_l95;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t808);
                        goto gm_fdone;
                    }
                }
gm_lb63:;
            }
            {
                {
                    uint8_t t809 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t810 = (uint8_t)(t809 == ((uint8_t)34ULL));
                    if (!t810) {
                        goto gm_lb74;
                    }
                    {
                        memmove(((uint8_t *)&F.l96), ((((uint8_t *)t109) + 8) + 8), 40);
                    }
                    gm_b16_8 t811 = GM_LD(gm_b16_8, (((((uint8_t *)t109) + 8) + 8) + 40));
                    gm_l97 = t811;
                    {
                        {
                            uint8_t t812 = GM_LD(uint8_t, (((uint8_t *)&F.l96) + 0));
                            uint8_t t813 = (uint8_t)(t812 == ((uint8_t)0ULL));
                            if (!t813) {
                                goto gm_lb76;
                            }
                            uint32_t t814 = GM_LD(uint32_t, (((uint8_t *)&F.l96) + 8));
                            gm_l98 = t814;
                            uint32_t t815 = gm_l98;
                            memset(&F.l102, 0, sizeof F.l102);
                            GM_ST(uint8_t, ((uint8_t *)&F.l102 + 0), ((uint8_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&F.l102 + 16), t815);
                            goto gm_lb75;
                        }
gm_lb76:;
                        {
                            uint8_t t816 = GM_LD(uint8_t, (((uint8_t *)&F.l96) + 0));
                            uint8_t t817 = (uint8_t)(t816 == ((uint8_t)1ULL));
                            if (!t817) {
                                goto gm_lb77;
                            }
                            {
                                memmove(((uint8_t *)&gm_l99), (((uint8_t *)&F.l96) + 8), 24);
                            }
                            uint32_t t818 = GM_LD(uint32_t, ((((uint8_t *)&F.l96) + 8) + 24));
                            gm_l100 = t818;
                            {
                                uint32_t t819 = gm_l100;
                                gm_tiilmfd16v3fc t820 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l99));
                                gm_t419mo45g7j0a t821;
                                GM_ST(uint32_t, (uint8_t *)&t821 + 28, 0);
                                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t821 + 0), t820);
                                GM_ST(uint32_t, ((uint8_t *)&t821 + 24), t819);
                                GM_ST(uint8_t, (uint8_t *)&F.l102 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l102 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l102 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l102 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l102 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l102 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l102 + 0), ((uint8_t)2ULL));
                                GM_ST(gm_t419mo45g7j0a, ((uint8_t *)&F.l102 + 16), t821);
                            }
                            goto gm_lb75;
                        }
gm_lb77:;
                        {
                            uint8_t t822 = GM_LD(uint8_t, (((uint8_t *)&F.l96) + 0));
                            uint8_t t823 = (uint8_t)(t822 == ((uint8_t)2ULL));
                            if (!t823) {
                                goto gm_lb78;
                            }
                            void * t824 = GM_LD(void *, (((uint8_t *)&F.l96) + 8));
                            gm_l101 = t824;
                            {
                                void * t825 = gm_l0;
                                void * t826 = gm_l101;
                                gm_t7b7esi3n9r90 t827;
                                gm_f_expr_tp86bm9((void *)&t827, (void *)NULL, cx, NULL, t825, t826);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l102 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l102 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l102 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l102 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l102 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l102 + 16), t827);
                            }
                            goto gm_lb75;
                        }
gm_lb78:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 384, 25);
                    }
gm_lb75:;
                    void * t828 = gm_l0;
                    gm_b16_8 t829 = gm_l97;
                    gm_b16_8 t830 = gm_f_exprs_r7m130e((void *)NULL, cx, NULL, t828, t829);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l103 = t830;
                    {
                        void * t831 = gm_l2;
                        void * t832 = gm_l1;
                        gm_t88rcucg1b7uk t833 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t832));
                        gm_f_layout_a5ovnrm((void *)&gm_l160, (void *)NULL, cx, NULL, t831, t833);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t834 = GM_LD(uint64_t, ((uint8_t *)&gm_l160));
                    uint8_t t835 = ((t834 == ((uint64_t)0ULL)));
                    if (t835) {
                        gm_l159 = ((uint8_t)1);
                    } else {
                        void * t836 = gm_l0;
                        void * t837 = gm_l1;
                        uint8_t t838 = gm_f_diverges_p3okmol(t836, t837);
                        gm_l159 = t838;
                    }
                    uint8_t t839 = gm_l159;
                    if (t839) {
                        {
                            void * t840 = gm_l0;
                            gm_t9805qtonbsag t841;
                            memset(&t841, 0, sizeof t841);
                            gm_b16_8 t842 = gm_l103;
                            gm_tllthq21h2f0k t843 = GM_LD(gm_tllthq21h2f0k, ((uint8_t *)&F.l102));
                            gm_t116nudii5c54 t844;
                            GM_ST(uint64_t, (uint8_t *)&t844 + 8, 0);
                            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t844 + 0), t841);
                            GM_ST(gm_tllthq21h2f0k, ((uint8_t *)&t844 + 16), t843);
                            GM_ST(gm_b16_8, ((uint8_t *)&t844 + 80), t842);
                            void * t845 = gm_l1;
                            gm_tl874t2atnlh3 t846 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t845) + 72));
                            gm_t8658kcqovtpe t847;
                            memset(&t847, 0, sizeof t847);
                            GM_ST(uint8_t, ((uint8_t *)&t847 + 0), ((uint8_t)8ULL));
                            GM_ST(gm_t116nudii5c54, ((uint8_t *)&t847 + 16), t844);
                            gm_b0_1 t848 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t840, &t847, t846);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t849 = gm_l0;
                        void * t850 = gm_l1;
                        uint8_t t851 = gm_f_diverges_p3okmol(t849, t850);
                        if (t851) {
                            void * t852 = gm_l0;
                            void * t853 = gm_l1;
                            gm_tl874t2atnlh3 t854 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t853) + 72));
                            gm_t8658kcqovtpe t855;
                            memset(&t855, 0, sizeof t855);
                            GM_ST(uint8_t, ((uint8_t *)&t855 + 0), ((uint8_t)43ULL));
                            gm_b0_1 t856 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t852, &t855, t854);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t857 = gm_l1;
                            gm_t88rcucg1b7uk t858 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t857));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t858));
                            goto gm_fdone;
                        }
                    }
                    void * t859 = gm_l0;
                    void * t860 = gm_l1;
                    gm_t88rcucg1b7uk t861 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t860));
                    uint32_t t862 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t859, t861);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l104 = t862;
                    {
                        void * t863 = gm_l0;
                        uint32_t t864 = gm_l104;
                        gm_t9805qtonbsag t865;
                        GM_ST(uint8_t, (uint8_t *)&t865 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t865 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t865), t864);
                        ((uint8_t *)&t865)[4] = 1;
                        gm_b16_8 t866 = gm_l103;
                        gm_tllthq21h2f0k t867 = GM_LD(gm_tllthq21h2f0k, ((uint8_t *)&F.l102));
                        gm_t116nudii5c54 t868;
                        GM_ST(uint64_t, (uint8_t *)&t868 + 8, 0);
                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t868 + 0), t865);
                        GM_ST(gm_tllthq21h2f0k, ((uint8_t *)&t868 + 16), t867);
                        GM_ST(gm_b16_8, ((uint8_t *)&t868 + 80), t866);
                        void * t869 = gm_l1;
                        gm_tl874t2atnlh3 t870 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t869) + 72));
                        gm_t8658kcqovtpe t871;
                        memset(&t871, 0, sizeof t871);
                        GM_ST(uint8_t, ((uint8_t *)&t871 + 0), ((uint8_t)8ULL));
                        GM_ST(gm_t116nudii5c54, ((uint8_t *)&t871 + 16), t868);
                        gm_b0_1 t872 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t863, &t871, t870);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t873 = gm_l104;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t873);
                        goto gm_fdone;
                    }
                }
gm_lb74:;
            }
            {
                {
                    {
                        {
                            uint8_t t874 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t875 = (uint8_t)(t874 == ((uint8_t)35ULL));
                            if (!t875) {
                                goto gm_lb81;
                            }
                            gm_b16_8 t876 = GM_LD(gm_b16_8, ((((uint8_t *)t109) + 8) + 8));
                            gm_l105 = t876;
                            goto gm_lb80;
                        }
gm_lb81:;
                        {
                            uint8_t t877 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t878 = (uint8_t)(t877 == ((uint8_t)36ULL));
                            if (!t878) {
                                goto gm_lb82;
                            }
                            gm_b16_8 t879 = GM_LD(gm_b16_8, ((((uint8_t *)t109) + 8) + 8));
                            gm_l105 = t879;
                            goto gm_lb80;
                        }
gm_lb82:;
                        goto gm_lb79;
                    }
gm_lb80:;
                    void * t880 = gm_l0;
                    gm_b16_8 t881 = gm_l105;
                    gm_b16_8 t882 = gm_f_exprs_r7m130e((void *)NULL, cx, NULL, t880, t881);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l107 = t882;
                    void * t883 = gm_l0;
                    void * t884 = gm_l1;
                    gm_t88rcucg1b7uk t885 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t884));
                    uint32_t t886 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t883, t885);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l108 = t886;
                    {
                        void * t887 = gm_l0;
                        uint32_t t888 = gm_l108;
                        gm_b16_8 t889 = gm_l107;
                        gm_tiilmfd16v3fc t890;
                        GM_ST(uint32_t, (uint8_t *)&t890 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t890 + 0), t888);
                        GM_ST(gm_b16_8, ((uint8_t *)&t890 + 8), t889);
                        void * t891 = gm_l1;
                        gm_tl874t2atnlh3 t892 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t891) + 72));
                        gm_t8658kcqovtpe t893;
                        memset(&t893, 0, sizeof t893);
                        GM_ST(uint8_t, ((uint8_t *)&t893 + 0), ((uint8_t)9ULL));
                        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t893 + 16), t890);
                        gm_b0_1 t894 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t887, &t893, t892);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t895 = gm_l108;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t895);
                        goto gm_fdone;
                    }
                }
gm_lb79:;
                {
                    uint8_t t896 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t897 = (uint8_t)(t896 == ((uint8_t)38ULL));
                    if (!t897) {
                        goto gm_lb83;
                    }
                    gm_ttggq7ng4kp3p t898 = GM_LD(gm_ttggq7ng4kp3p, ((((uint8_t *)t109) + 8) + 8));
                    gm_l109 = t898;
                    {
                        memset(&F.l110, 0, sizeof F.l110);
                    }
                    {
                        {
                            uint8_t t899 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l109) + 8)) != 0);
                            if (!t899) {
                                goto gm_lb85;
                            }
                            void * t900 = GM_LD(void *, (((uint8_t *)&gm_l109) + 8));
                            gm_l111 = t900;
                            {
                                void * t901 = gm_l0;
                                void * t902 = gm_l111;
                                gm_t7b7esi3n9r90 t903;
                                gm_f_expr_tp86bm9((void *)&t903, (void *)NULL, cx, NULL, t901, t902);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l110 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l110 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l110 + 52, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l110 + 56, 0);
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l110), t903);
                                ((uint8_t *)&F.l110)[48] = 1;
                            }
                            goto gm_lb84;
                        }
gm_lb85:;
                    }
gm_lb84:;
                    void * t904 = gm_l0;
                    void * t905 = gm_l1;
                    gm_t88rcucg1b7uk t906 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t905));
                    uint32_t t907 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t904, t906);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l112 = t907;
                    {
                        void * t908 = gm_l0;
                        uint32_t t909 = gm_l112;
                        uint32_t t910 = GM_LD(uint32_t, ((uint8_t *)&gm_l109));
                        gm_tf8kfhcnval78 t911 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l110));
                        gm_tvv8lnu6a3ppj t912;
                        GM_ST(uint64_t, (uint8_t *)&t912 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t912 + 0), t909);
                        GM_ST(uint32_t, ((uint8_t *)&t912 + 4), t910);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t912 + 16), t911);
                        void * t913 = gm_l1;
                        gm_tl874t2atnlh3 t914 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t913) + 72));
                        gm_t8658kcqovtpe t915;
                        memset(&t915, 0, sizeof t915);
                        GM_ST(uint8_t, ((uint8_t *)&t915 + 0), ((uint8_t)14ULL));
                        GM_ST(gm_tvv8lnu6a3ppj, ((uint8_t *)&t915 + 16), t912);
                        gm_b0_1 t916 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t908, &t915, t914);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t917 = gm_l112;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t917);
                        goto gm_fdone;
                    }
                }
gm_lb83:;
            }
            {
                {
                    uint8_t t918 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t919 = (uint8_t)(t918 == ((uint8_t)39ULL));
                    if (!t919) {
                        goto gm_lb86;
                    }
                    void * t920 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l113 = t920;
                    {
                        void * t921 = gm_l0;
                        void * t922 = gm_l113;
                        gm_f_expr_tp86bm9((void *)&F.l114, (void *)NULL, cx, NULL, t921, t922);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t923 = gm_l0;
                    void * t924 = gm_l1;
                    gm_t88rcucg1b7uk t925 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t924));
                    uint32_t t926 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t923, t925);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l115 = t926;
                    {
                        void * t927 = gm_l0;
                        uint32_t t928 = gm_l115;
                        gm_t7b7esi3n9r90 t929 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l114));
                        gm_tf8kfhcnval78 t930;
                        GM_ST(uint8_t, (uint8_t *)&t930 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t930 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t930 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t930 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t930), t929);
                        ((uint8_t *)&t930)[48] = 1;
                        gm_t9qkh0rsooc8d t931;
                        GM_ST(uint8_t, ((uint8_t *)&t931 + 0), ((uint8_t)3ULL));
                        gm_tg85uffmq8b38 t932;
                        GM_ST(uint8_t, (uint8_t *)&t932 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t932 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t932 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t932 + 0), t928);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t932 + 4), t931);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t932 + 16), t930);
                        void * t933 = gm_l1;
                        gm_tl874t2atnlh3 t934 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t933) + 72));
                        gm_t8658kcqovtpe t935;
                        memset(&t935, 0, sizeof t935);
                        GM_ST(uint8_t, ((uint8_t *)&t935 + 0), ((uint8_t)15ULL));
                        GM_ST(gm_tg85uffmq8b38, ((uint8_t *)&t935 + 16), t932);
                        gm_b0_1 t936 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t927, &t935, t934);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t937 = gm_l115;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t937);
                        goto gm_fdone;
                    }
                }
gm_lb86:;
                {
                    uint8_t t938 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t939 = (uint8_t)(t938 == ((uint8_t)46ULL));
                    if (!t939) {
                        goto gm_lb87;
                    }
                    void * t940 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l116 = t940;
                    void * t941 = gm_l0;
                    void * t942 = gm_l116;
                    void * t943 = gm_l1;
                    gm_t88rcucg1b7uk t944 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t943));
                    gm_f_block_iujbbjb((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t941, t942, t944);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb87:;
                {
                    uint8_t t945 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t946 = (uint8_t)(t945 == ((uint8_t)47ULL));
                    if (!t946) {
                        goto gm_lb88;
                    }
                    {
                        memmove(((uint8_t *)&gm_l117), ((((uint8_t *)t109) + 8) + 8), 32);
                    }
                    {
                        void * t947 = gm_l0;
                        void * t948 = gm_l1;
                        gm_trl2khmuphncd t949 = GM_LD(gm_trl2khmuphncd, ((uint8_t *)&gm_l117));
                        gm_f_if_expr_bsdi44h((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t947, t948, &t949);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb88:;
                {
                    uint8_t t950 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t951 = (uint8_t)(t950 == ((uint8_t)48ULL));
                    if (!t951) {
                        goto gm_lb89;
                    }
                    {
                        memmove(((uint8_t *)&F.l118), ((((uint8_t *)t109) + 8) + 8), 40);
                    }
                    {
                        void * t952 = gm_l0;
                        void * t953 = gm_l1;
                        gm_t710lsrq1m8gk t954 = GM_LD(gm_t710lsrq1m8gk, ((uint8_t *)&F.l118));
                        gm_f_loop_expr_k6v92f2((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t952, t953, &t954);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb89:;
                {
                    uint8_t t955 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t956 = (uint8_t)(t955 == ((uint8_t)49ULL));
                    if (!t956) {
                        goto gm_lb90;
                    }
                    {
                        memmove(((uint8_t *)&gm_l119), ((((uint8_t *)t109) + 8) + 8), 24);
                    }
                    {
                        void * t957 = gm_l0;
                        gm_te9hrk0u35rev t958 = GM_LD(gm_te9hrk0u35rev, ((uint8_t *)&gm_l119));
                        gm_f_local_target_vvq8lnf((void *)&gm_l161, t957, t958);
                    }
                    uint8_t t959 = (uint8_t)((((uint8_t *)&gm_l161))[20] != 0);
                    if (t959) {
                        memmove(((uint8_t *)&gm_l123), ((uint8_t *)&gm_l161), 20);
                    } else {
                        {
                            memset(&F.l120, 0, sizeof F.l120);
                        }
                        {
                            {
                                uint8_t t960 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l119) + 16)) != 0);
                                if (!t960) {
                                    goto gm_lb92;
                                }
                                void * t961 = GM_LD(void *, (((uint8_t *)&gm_l119) + 16));
                                gm_l121 = t961;
                                void * t962 = gm_l0;
                                void * t963 = gm_l121;
                                gm_f_expr_tp86bm9((void *)&F.l122, (void *)NULL, cx, NULL, t962, t963);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        {
                                            void * t964 = gm_l2;
                                            void * t965 = gm_l121;
                                            gm_t88rcucg1b7uk t966 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t965));
                                            gm_f_layout_a5ovnrm((void *)&gm_l162, (void *)NULL, cx, NULL, t964, t966);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint64_t t967 = GM_LD(uint64_t, ((uint8_t *)&gm_l162));
                                        uint8_t t968 = (t967 > ((uint64_t)0ULL));
                                        if (!t968) {
                                            goto gm_lb94;
                                        }
                                        void * t969 = gm_l0;
                                        void * t970 = gm_l121;
                                        uint8_t t971 = gm_f_diverges_p3okmol(t969, t970);
                                        uint8_t t972 = (uint8_t)!t971;
                                        if (!t972) {
                                            goto gm_lb94;
                                        }
                                        {
                                            gm_t7b7esi3n9r90 t973 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l122));
                                            GM_ST(uint8_t, (uint8_t *)&F.l120 + 49, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.l120 + 50, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.l120 + 52, 0);
                                            GM_ST(uint64_t, (uint8_t *)&F.l120 + 56, 0);
                                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l120), t973);
                                            ((uint8_t *)&F.l120)[48] = 1;
                                        }
                                        goto gm_lb93;
                                    }
gm_lb94:;
                                }
gm_lb93:;
                                goto gm_lb91;
                            }
gm_lb92:;
                        }
gm_lb91:;
                        {
                            void * t974 = gm_l0;
                            gm_te9hrk0u35rev t975 = GM_LD(gm_te9hrk0u35rev, ((uint8_t *)&gm_l119));
                            gm_t7pnmbsgd9mnq t976;
                            GM_ST(uint8_t, (uint8_t *)&t976 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t976 + 2, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t976 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_te9hrk0u35rev, ((uint8_t *)&t976 + 4), t975);
                            gm_tf8kfhcnval78 t977 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l120));
                            gm_t7dcjsiqi95h3 t978;
                            GM_ST(gm_t7pnmbsgd9mnq, ((uint8_t *)&t978 + 0), t976);
                            GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t978 + 16), t977);
                            void * t979 = gm_l1;
                            gm_tl874t2atnlh3 t980 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t979) + 72));
                            gm_t8658kcqovtpe t981;
                            memset(&t981, 0, sizeof t981);
                            GM_ST(uint8_t, ((uint8_t *)&t981 + 0), ((uint8_t)39ULL));
                            GM_ST(gm_t7dcjsiqi95h3, ((uint8_t *)&t981 + 16), t978);
                            gm_b0_1 t982 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t974, &t981, t980);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t983 = gm_l1;
                            gm_t88rcucg1b7uk t984 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t983));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t984));
                            goto gm_fdone;
                        }
                    }
                    {
                        memmove(((uint8_t *)&gm_l123), ((uint8_t *)&gm_l123), 20);
                    }
                    uint32_t t985 = GM_LD(uint32_t, ((uint8_t *)&gm_l123));
                    gm_l124 = t985;
                    {
                        {
                            uint8_t t986 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l119) + 16)) != 0);
                            if (!t986) {
                                goto gm_lb96;
                            }
                            void * t987 = GM_LD(void *, (((uint8_t *)&gm_l119) + 16));
                            gm_l125 = t987;
                            void * t988 = gm_l0;
                            void * t989 = gm_l125;
                            gm_f_expr_tp86bm9((void *)&F.l126, (void *)NULL, cx, NULL, t988, t989);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                {
                                    void * t990 = gm_l0;
                                    uint32_t t991 = gm_l124;
                                    gm_t9805qtonbsag t992 = gm_f_result_of_9m0s9vd(t990, t991);
                                    gm_l163 = t992;
                                    uint8_t t993 = (uint8_t)((((uint8_t *)&gm_l163))[4] != 0);
                                    if (!t993) {
                                        goto gm_lb98;
                                    }
                                    uint32_t t994 = GM_LD(uint32_t, ((uint8_t *)&gm_l163));
                                    gm_l127 = t994;
                                    {
                                        void * t995 = gm_l0;
                                        uint32_t t996 = gm_l127;
                                        gm_tlg23kb3oj23s t997;
                                        gm_f_local_place_qnf3mb2((void *)&t997, t996);
                                        gm_t7b7esi3n9r90 t998 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l126));
                                        gm_t6fp3q71vjrmk t999;
                                        GM_ST(uint64_t, (uint8_t *)&t999 + 56, 0);
                                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t999 + 0), t997);
                                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t999 + 64), t998);
                                        void * t1000 = gm_l1;
                                        gm_tl874t2atnlh3 t1001 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1000) + 72));
                                        gm_t8658kcqovtpe t1002;
                                        memset(&t1002, 0, sizeof t1002);
                                        GM_ST(uint8_t, ((uint8_t *)&t1002 + 0), ((uint8_t)25ULL));
                                        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t1002 + 16), t999);
                                        gm_b0_1 t1003 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t995, &t1002, t1001);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb97;
                                }
gm_lb98:;
                            }
gm_lb97:;
                            goto gm_lb95;
                        }
gm_lb96:;
                    }
gm_lb95:;
                    {
                        void * t1004 = gm_l0;
                        uint32_t t1005 = GM_LD(uint32_t, (((uint8_t *)&gm_l123) + 4));
                        void * t1006 = gm_l1;
                        gm_tl874t2atnlh3 t1007 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1006) + 72));
                        gm_t8658kcqovtpe t1008;
                        memset(&t1008, 0, sizeof t1008);
                        GM_ST(uint8_t, ((uint8_t *)&t1008 + 0), ((uint8_t)30ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t1008 + 16), t1005);
                        gm_b0_1 t1009 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t1004, &t1008, t1007);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1010 = gm_l1;
                        gm_t88rcucg1b7uk t1011 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1010));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1011));
                        goto gm_fdone;
                    }
                }
gm_lb90:;
            }
            {
                {
                    uint8_t t1012 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t1013 = (uint8_t)(t1012 == ((uint8_t)50ULL));
                    if (!t1013) {
                        goto gm_lb99;
                    }
                    gm_te9hrk0u35rev t1014 = GM_LD(gm_te9hrk0u35rev, ((((uint8_t *)t109) + 8) + 8));
                    gm_l128 = t1014;
                    {
                        void * t1015 = gm_l0;
                        gm_te9hrk0u35rev t1016 = gm_l128;
                        gm_f_local_target_vvq8lnf((void *)&gm_l164, t1015, t1016);
                    }
                    uint8_t t1017 = (uint8_t)((((uint8_t *)&gm_l164))[20] != 0);
                    if (t1017) {
                        memmove(((uint8_t *)&gm_l129), ((uint8_t *)&gm_l164), 20);
                    } else {
                        {
                            void * t1018 = gm_l0;
                            gm_te9hrk0u35rev t1019 = gm_l128;
                            gm_tf8kfhcnval78 t1020;
                            memset(&t1020, 0, sizeof t1020);
                            gm_t7pnmbsgd9mnq t1021;
                            GM_ST(uint8_t, (uint8_t *)&t1021 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1021 + 2, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1021 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_te9hrk0u35rev, ((uint8_t *)&t1021 + 4), t1019);
                            gm_t7dcjsiqi95h3 t1022;
                            GM_ST(gm_t7pnmbsgd9mnq, ((uint8_t *)&t1022 + 0), t1021);
                            GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t1022 + 16), t1020);
                            void * t1023 = gm_l1;
                            gm_tl874t2atnlh3 t1024 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1023) + 72));
                            gm_t8658kcqovtpe t1025;
                            memset(&t1025, 0, sizeof t1025);
                            GM_ST(uint8_t, ((uint8_t *)&t1025 + 0), ((uint8_t)39ULL));
                            GM_ST(gm_t7dcjsiqi95h3, ((uint8_t *)&t1025 + 16), t1022);
                            gm_b0_1 t1026 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t1018, &t1025, t1024);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t1027 = gm_l1;
                            gm_t88rcucg1b7uk t1028 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1027));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1028));
                            goto gm_fdone;
                        }
                    }
                    {
                        void * t1029 = gm_l0;
                        uint32_t t1030 = GM_LD(uint32_t, (((uint8_t *)&gm_l129) + 8));
                        void * t1031 = gm_l1;
                        gm_tl874t2atnlh3 t1032 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1031) + 72));
                        gm_t8658kcqovtpe t1033;
                        memset(&t1033, 0, sizeof t1033);
                        GM_ST(uint8_t, ((uint8_t *)&t1033 + 0), ((uint8_t)30ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t1033 + 16), t1030);
                        gm_b0_1 t1034 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t1029, &t1033, t1032);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1035 = gm_l1;
                        gm_t88rcucg1b7uk t1036 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1035));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1036));
                        goto gm_fdone;
                    }
                }
gm_lb99:;
                {
                    uint8_t t1037 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t1038 = (uint8_t)(t1037 == ((uint8_t)51ULL));
                    if (!t1038) {
                        goto gm_lb100;
                    }
                    uint32_t t1039 = GM_LD(uint32_t, ((((uint8_t *)t109) + 8) + 8));
                    gm_l130 = t1039;
                    void * t1040 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l131 = t1040;
                    {
                        void * t1041 = gm_l0;
                        void * t1042 = gm_l131;
                        gm_f_expr_tp86bm9((void *)&F.l132, (void *)NULL, cx, NULL, t1041, t1042);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint32_t t1043 = gm_l130;
                    uint8_t t1044 = (!(t1043 == ((uint32_t)0ULL)));
                    if (t1044) {
                        {
                            {
                                {
                                    void * t1045 = gm_l2;
                                    void * t1046 = gm_l131;
                                    gm_t88rcucg1b7uk t1047 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1046));
                                    gm_f_layout_a5ovnrm((void *)&gm_l165, (void *)NULL, cx, NULL, t1045, t1047);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint64_t t1048 = GM_LD(uint64_t, ((uint8_t *)&gm_l165));
                                uint8_t t1049 = (t1048 > ((uint64_t)0ULL));
                                if (!t1049) {
                                    goto gm_lb102;
                                }
                                void * t1050 = gm_l0;
                                void * t1051 = gm_l131;
                                uint8_t t1052 = gm_f_diverges_p3okmol(t1050, t1051);
                                uint8_t t1053 = (uint8_t)!t1052;
                                if (!t1053) {
                                    goto gm_lb102;
                                }
                                {
                                    gm_t7b7esi3n9r90 t1054 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l132));
                                    GM_ST(uint8_t, (uint8_t *)&F.l133 + 49, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.l133 + 50, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.l133 + 52, 0);
                                    GM_ST(uint64_t, (uint8_t *)&F.l133 + 56, 0);
                                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l133), t1054);
                                    ((uint8_t *)&F.l133)[48] = 1;
                                }
                                goto gm_lb101;
                            }
gm_lb102:;
                            memset(&F.l133, 0, sizeof F.l133);
                        }
gm_lb101:;
                        {
                            void * t1055 = gm_l0;
                            uint32_t t1056 = gm_l130;
                            gm_t7pnmbsgd9mnq t1057;
                            GM_ST(uint8_t, (uint8_t *)&t1057 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1057 + 2, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1057 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1057 + 0), ((uint8_t)2ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t1057 + 4), t1056);
                            gm_tf8kfhcnval78 t1058 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l133));
                            gm_t7dcjsiqi95h3 t1059;
                            GM_ST(gm_t7pnmbsgd9mnq, ((uint8_t *)&t1059 + 0), t1057);
                            GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t1059 + 16), t1058);
                            void * t1060 = gm_l1;
                            gm_tl874t2atnlh3 t1061 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1060) + 72));
                            gm_t8658kcqovtpe t1062;
                            memset(&t1062, 0, sizeof t1062);
                            GM_ST(uint8_t, ((uint8_t *)&t1062 + 0), ((uint8_t)39ULL));
                            GM_ST(gm_t7dcjsiqi95h3, ((uint8_t *)&t1062 + 16), t1059);
                            gm_b0_1 t1063 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t1055, &t1062, t1061);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t1064 = gm_l1;
                            gm_t88rcucg1b7uk t1065 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1064));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1065));
                            goto gm_fdone;
                        }
                    }
                    {
                        void * t1066 = gm_l0;
                        gm_t7b7esi3n9r90 t1067 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l132));
                        gm_tf8kfhcnval78 t1068;
                        GM_ST(uint8_t, (uint8_t *)&t1068 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t1068 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t1068 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t1068 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1068), t1067);
                        ((uint8_t *)&t1068)[48] = 1;
                        void * t1069 = gm_l1;
                        gm_tl874t2atnlh3 t1070 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1069) + 72));
                        gm_t8658kcqovtpe t1071;
                        memset(&t1071, 0, sizeof t1071);
                        GM_ST(uint8_t, ((uint8_t *)&t1071 + 0), ((uint8_t)32ULL));
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t1071 + 16), t1068);
                        gm_b0_1 t1072 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t1066, &t1071, t1070);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1073 = gm_l1;
                        gm_t88rcucg1b7uk t1074 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1073));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1074));
                        goto gm_fdone;
                    }
                }
gm_lb100:;
            }
            {
                {
                    uint8_t t1075 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t1076 = (uint8_t)(t1075 == ((uint8_t)52ULL));
                    if (!t1076) {
                        goto gm_lb103;
                    }
                    void * t1077 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l134 = t1077;
                    {
                        void * t1078 = gm_l0;
                        void * t1079 = gm_l134;
                        gm_f_expr_tp86bm9((void *)&F.l135, (void *)NULL, cx, NULL, t1078, t1079);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1080 = gm_l0;
                        gm_t7b7esi3n9r90 t1081 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l135));
                        void * t1082 = gm_l1;
                        gm_tl874t2atnlh3 t1083 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1082) + 72));
                        gm_t8658kcqovtpe t1084;
                        memset(&t1084, 0, sizeof t1084);
                        GM_ST(uint8_t, ((uint8_t *)&t1084 + 0), ((uint8_t)34ULL));
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1084 + 16), t1081);
                        gm_b0_1 t1085 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t1080, &t1084, t1083);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1086 = gm_l1;
                        gm_t88rcucg1b7uk t1087 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1086));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1087));
                        goto gm_fdone;
                    }
                }
gm_lb103:;
                {
                    uint8_t t1088 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t1089 = (uint8_t)(t1088 == ((uint8_t)44ULL));
                    if (!t1089) {
                        goto gm_lb104;
                    }
                    void * t1090 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l136 = t1090;
                    gm_b16_8 t1091 = GM_LD(gm_b16_8, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l137 = t1091;
                    void * t1092 = gm_l0;
                    void * t1093 = gm_l1;
                    void * t1094 = gm_l136;
                    gm_b16_8 t1095 = gm_l137;
                    gm_f_match_expr_rfas5u2((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t1092, t1093, t1094, t1095);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb104:;
                {
                    void * t1096 = gm_l0;
                    void * t1097 = gm_l1;
                    gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t1096, t1097);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb105:;
                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 205, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l138), 48);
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
__attribute__((aligned(4))) void gm_f_expr_tp86bm9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_expr_tp86bm9 F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    void * gm_l2; /* s */
    uint64_t gm_l4; /* v */
    gm_b16_8 gm_l5; /* bytes */
    gm_b16_8 gm_l6; /* bytes */
    uint32_t gm_l7; /* d */
    void * gm_l8; /* x */
    uint32_t gm_l10; /* d */
    gm_tao63pk3r18v5 gm_l11; /* sl */
    gm_t3dcoc7077t1q gm_l12; /* x */
    void * gm_l13; /* x */
    uint8_t gm_l14; /* is_result */
    uint32_t gm_l16; /* present */
    gm_t083kd7b1kkag gm_l17; /* x */
    void * gm_l18; /* t */
    uint32_t gm_l19; /* d */
    void * gm_l20; /* x */
    uint32_t gm_l22; /* l */
    uint32_t gm_l23; /* d */
    void * gm_l24; /* elem */
    void * gm_l25; /* container */
    uint8_t gm_l26; /* negated */
    uint32_t gm_l29; /* d */
    void * gm_l30; /* k */
    void * gm_l31; /* v */
    void * gm_l34; /* k */
    void * gm_l37; /* w */
    gm_tiilmfd16v3fc gm_l38; /* eff */
    uint32_t gm_l39; /* op */
    void * gm_l40; /* f */
    void * gm_l43; /* t */
    gm_b16_8 gm_l44; /* args */
    double gm_l45; /* x */
    uint8_t gm_l46; /* b */
    uint32_t gm_l48; /* d */
    gm_tl874t2atnlh3 gm_l49; /* span */
    void * gm_l51; /* base */
    uint32_t gm_l52; /* index */
    uint32_t gm_l54; /* d */
    void * gm_l56; /* x */
    void * gm_l58; /* x */
    void * gm_l60; /* x */
    uint32_t gm_l62; /* d */
    uint32_t gm_l63; /* f */
    uint32_t gm_l64; /* d */
    uint32_t gm_l65; /* f */
    uint32_t gm_l66; /* d */
    uint32_t gm_l67; /* h */
    uint32_t gm_l68; /* d */
    gm_t9qkh0rsooc8d gm_l69; /* op */
    void * gm_l70; /* x */
    uint32_t gm_l72; /* d */
    gm_ts6oqppjh0ba3 gm_l73; /* op */
    void * gm_l74; /* l */
    void * gm_l75; /* r */
    uint32_t gm_l78; /* d */
    void * gm_l79; /* l */
    void * gm_l80; /* r */
    uint8_t gm_l81; /* negated */
    uint32_t gm_l84; /* d */
    uint8_t gm_l85; /* is_and */
    void * gm_l86; /* l */
    void * gm_l87; /* r */
    gm_tmn7n0n9raou5 gm_l88; /* kind */
    void * gm_l89; /* x */
    uint32_t gm_l91; /* d */
    gm_t8588ma2cr9d7 gm_l92; /* op */
    gm_b16_8 gm_l93; /* args */
    gm_b16_8 gm_l94; /* vals */
    uint32_t gm_l95; /* d */
    gm_b16_8 gm_l97; /* args */
    uint32_t gm_l98; /* f */
    gm_tiilmfd16v3fc gm_l99; /* eff */
    uint32_t gm_l100; /* op */
    void * gm_l101; /* x */
    gm_b16_8 gm_l103; /* vals */
    uint32_t gm_l104; /* d */
    gm_b16_8 gm_l105; /* xs */
    gm_b16_8 gm_l106; /* xs */
    gm_b16_8 gm_l107; /* vals */
    uint32_t gm_l108; /* d */
    gm_ttggq7ng4kp3p gm_l109; /* v */
    void * gm_l111; /* p */
    uint32_t gm_l112; /* d */
    void * gm_l113; /* x */
    uint32_t gm_l115; /* d */
    void * gm_l116; /* b */
    gm_trl2khmuphncd gm_l117; /* x */
    gm_teo9d4mncjfdu gm_l119; /* x */
    void * gm_l121; /* y */
    gm_tp4rm55bg84ue gm_l123; /* labels */
    uint32_t gm_l124; /* tl */
    void * gm_l125; /* v */
    uint32_t gm_l127; /* r */
    gm_te9hrk0u35rev gm_l128; /* t */
    gm_tp4rm55bg84ue gm_l129; /* labels */
    uint32_t gm_l130; /* levels */
    void * gm_l131; /* x */
    void * gm_l134; /* x */
    void * gm_l136; /* scrutinee */
    gm_b16_8 gm_l137; /* arms */
    GM_STACK_CHECK(&F, 20439u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t7b7esi3n9r90 gm_l138;
    gm_t53at80pfdus3 gm_l139;
    gm_tbccvikg6b96e gm_l140;
    gm_tf5srh4mp4b3i gm_l141;
    gm_t7b7esi3n9r90 gm_l142;
    gm_tf8kfhcnval78 gm_l143;
    uint8_t gm_l144;
    gm_tfonjjajjj3jq gm_l145;
    gm_tbccvikg6b96e gm_l146;
    uint64_t gm_l147;
    gm_tf8kfhcnval78 gm_l148;
    gm_tf8kfhcnval78 gm_l149;
    gm_tfonjjajjj3jq gm_l150;
    gm_tbccvikg6b96e gm_l151;
    gm_tfonjjajjj3jq gm_l152;
    gm_tfonjjajjj3jq gm_l153;
    gm_tfonjjajjj3jq gm_l154;
    uint8_t gm_l155;
    gm_t53at80pfdus3 gm_l156;
    uint8_t gm_l157;
    gm_tbccvikg6b96e gm_l158;
    uint8_t gm_l159;
    gm_tbccvikg6b96e gm_l160;
    gm_t7isn7qnmqh8i gm_l161;
    gm_tbccvikg6b96e gm_l162;
    gm_t9805qtonbsag gm_l163;
    gm_t7isn7qnmqh8i gm_l164;
    gm_tbccvikg6b96e gm_l165;
    {
        void * t107 = gm_l0;
        void * t108 = GM_LD(void *, ((uint8_t *)t107));
        gm_l2 = t108;
        void * t109 = gm_l1;
        {
            {
                {
                    uint8_t t110 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)0ULL));
                    if (!t111) {
                        goto gm_lb2;
                    }
                    {
                        memmove(((uint8_t *)&F.l3), ((((uint8_t *)t109) + 8) + 8), 48);
                    }
                    {
                        void * t112 = gm_l2;
                        void * t113 = (void *)(((uint8_t *)t112) + 8);
                        void * t114 = gm_l1;
                        gm_t88rcucg1b7uk t115 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t114));
                        gm_f_kind_jcnt4hm((void *)&gm_l139, t113, GM_CONV(gm_csguankko4lmhd, t115));
                    }
                    {
                        {
                            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&gm_l139) + 0));
                            uint8_t t117 = (uint8_t)(t116 == ((uint8_t)3ULL));
                            if (!t117) {
                                goto gm_lb4;
                            }
                            {
                                void * t118 = gm_l0;
                                void * t119 = gm_l1;
                                gm_tngtuiuskn938 t120;
                                gm_f_from_int_ofjuoqh_sso7d0d((void *)&t120, (void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l3)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                double t121 = gm_f_to_f64_4avhrht_sso7d0d((void *)NULL, cx, NULL, &t120);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_float_value_o4b87lc_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t118, t119, t121);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
                        }
gm_lb4:;
                        {
                            goto gm_lb3;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 207, 13);
                    }
gm_lb3:;
                    void * t122 = gm_l2;
                    void * t123 = (void *)(((uint8_t *)t122) + 8);
                    void * t124 = gm_l1;
                    gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t124));
                    uint8_t t126 = gm_f_is_integer_8d4f9ek(t123, GM_CONV(gm_csguankko4lmhd, t125));
                    uint8_t t127 = (uint8_t)!t126;
                    if (t127) {
                        void * t128 = gm_l0;
                        void * t129 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t128, t129);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t130 = gm_l2;
                        void * t131 = gm_l1;
                        gm_t88rcucg1b7uk t132 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t131));
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l140, (void *)NULL, cx, NULL, t130, t132);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t133 = GM_LD(uint64_t, ((uint8_t *)&gm_l140));
                    uint8_t t134 = (t133 > ((uint64_t)8ULL));
                    if (t134) {
                        void * t135 = gm_l1;
                        gm_t88rcucg1b7uk t136 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t135));
                        unsigned __int128 t137 = gm_f_bits128_jigkui4(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l3)));
                        gm_tl5jbgvjjt15g t138;
                        GM_ST(uint32_t, (uint8_t *)&t138 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t138 + 8, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t138 + 0), t136);
                        GM_ST(unsigned __int128, ((uint8_t *)&t138 + 16), t137);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)2ULL));
                        GM_ST(gm_tl5jbgvjjt15g, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t138);
                        goto gm_fdone;
                    }
                    {
                        gm_tf5srh4mp4b3i t139 = gm_f_int_bits_6bio9a8(&(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l3)));
                        gm_l141 = t139;
                    }
                    uint8_t t140 = (uint8_t)((((uint8_t *)&gm_l141))[8] != 0);
                    if (t140) {
                        uint64_t t141 = GM_LD(uint64_t, ((uint8_t *)&gm_l141));
                        gm_l4 = t141;
                    } else {
                        void * t142 = gm_l0;
                        void * t143 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t142, t143);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t144 = gm_l0;
                        void * t145 = gm_l1;
                        gm_t88rcucg1b7uk t146 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t145));
                        uint64_t t147 = gm_l4;
                        gm_f_word_1sfojus_sso7d0d((void *)&gm_l143, (void *)NULL, cx, NULL, t144, t146, t147);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t148 = (uint8_t)((((uint8_t *)&gm_l143))[48] != 0);
                    if (t148) {
                        memmove(((uint8_t *)&gm_l142), ((uint8_t *)&gm_l143), 48);
                    } else {
                        void * t149 = gm_l0;
                        void * t150 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&gm_l142, (void *)NULL, cx, NULL, t149, t150);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memmove(gm_out, ((uint8_t *)&gm_l142), 48);
                        goto gm_fdone;
                    }
                }
gm_lb2:;
            }
            {
                {
                    {
                        {
                            uint8_t t151 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t152 = (uint8_t)(t151 == ((uint8_t)4ULL));
                            if (!t152) {
                                goto gm_lb8;
                            }
                            gm_b16_8 t153 = GM_LD(gm_b16_8, ((((uint8_t *)t109) + 8) + 8));
                            gm_l5 = t153;
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            uint8_t t154 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t155 = (uint8_t)(t154 == ((uint8_t)5ULL));
                            if (!t155) {
                                goto gm_lb9;
                            }
                            gm_b16_8 t156 = GM_LD(gm_b16_8, ((((uint8_t *)t109) + 8) + 8));
                            gm_l5 = t156;
                            goto gm_lb7;
                        }
gm_lb9:;
                        goto gm_lb6;
                    }
gm_lb7:;
                    void * t157 = gm_l0;
                    void * t158 = gm_l1;
                    gm_t88rcucg1b7uk t159 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t158));
                    uint32_t t160 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t157, t159);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l7 = t160;
                    {
                        void * t161 = gm_l0;
                        uint32_t t162 = gm_l7;
                        gm_b16_8 t163 = gm_l5;
                        void * t164 = gm_l1;
                        {
                            {
                                uint8_t t165 = GM_LD(uint8_t, ((((uint8_t *)t164) + 8) + 0));
                                uint8_t t166 = (uint8_t)(t165 == ((uint8_t)5ULL));
                                if (!t166) {
                                    goto gm_lb11;
                                }
                                gm_l144 = ((uint8_t)1);
                                goto gm_lb10;
                            }
gm_lb11:;
                            {
                                gm_l144 = ((uint8_t)0);
                                goto gm_lb10;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 218, 36);
                        }
gm_lb10:;
                        uint8_t t167 = gm_l144;
                        gm_trt0mvq732stt t168;
                        GM_ST(uint32_t, (uint8_t *)&t168 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t168 + 25, 0);
                        GM_ST(uint16_t, (uint8_t *)&t168 + 26, 0);
                        GM_ST(uint32_t, (uint8_t *)&t168 + 28, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t168 + 0), t162);
                        GM_ST(gm_b16_8, ((uint8_t *)&t168 + 8), t163);
                        GM_ST(uint8_t, ((uint8_t *)&t168 + 24), t167);
                        void * t169 = gm_l1;
                        gm_tl874t2atnlh3 t170 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t169) + 72));
                        gm_t8658kcqovtpe t171;
                        memset(&t171, 0, sizeof t171);
                        GM_ST(uint8_t, ((uint8_t *)&t171 + 0), ((uint8_t)10ULL));
                        GM_ST(gm_trt0mvq732stt, ((uint8_t *)&t171 + 16), t168);
                        gm_b0_1 t172 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t161, &t171, t170);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t173 = gm_l7;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t173);
                        goto gm_fdone;
                    }
                }
gm_lb6:;
                {
                    uint8_t t174 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t175 = (uint8_t)(t174 == ((uint8_t)7ULL));
                    if (!t175) {
                        goto gm_lb13;
                    }
                    void * t176 = gm_l1;
                    gm_t88rcucg1b7uk t177 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t176));
                    memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)4ULL));
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t177);
                    goto gm_fdone;
                }
gm_lb13:;
                {
                    uint8_t t178 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t179 = (uint8_t)(t178 == ((uint8_t)37ULL));
                    if (!t179) {
                        goto gm_lb14;
                    }
                    void * t180 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l8 = t180;
                    {
                        void * t181 = gm_l0;
                        void * t182 = gm_l8;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l9, (void *)NULL, cx, NULL, t181, t182);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t183 = gm_l0;
                    void * t184 = gm_l1;
                    gm_t88rcucg1b7uk t185 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t184));
                    uint32_t t186 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t183, t185);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t186;
                    {
                        void * t187 = gm_l0;
                        uint32_t t188 = gm_l10;
                        gm_t7b7esi3n9r90 t189 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l9));
                        gm_tf4lk4crue8vt t190;
                        GM_ST(uint32_t, (uint8_t *)&t190 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t190 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t190 + 0), t188);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t190 + 16), t189);
                        void * t191 = gm_l1;
                        gm_tl874t2atnlh3 t192 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t191) + 72));
                        gm_t8658kcqovtpe t193;
                        memset(&t193, 0, sizeof t193);
                        GM_ST(uint8_t, ((uint8_t *)&t193 + 0), ((uint8_t)11ULL));
                        GM_ST(gm_tf4lk4crue8vt, ((uint8_t *)&t193 + 16), t190);
                        gm_b0_1 t194 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t187, &t193, t192);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t195 = gm_l10;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t195);
                        goto gm_fdone;
                    }
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t196 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t197 = (uint8_t)(t196 == ((uint8_t)21ULL));
                    if (!t197) {
                        goto gm_lb15;
                    }
                    {
                        memmove(((uint8_t *)&gm_l11), ((((uint8_t *)t109) + 8) + 8), 32);
                    }
                    {
                        void * t198 = gm_l0;
                        void * t199 = gm_l1;
                        gm_tao63pk3r18v5 t200 = GM_LD(gm_tao63pk3r18v5, ((uint8_t *)&gm_l11));
                        gm_f_slice_dup5j25_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t198, t199, &t200);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb15:;
                {
                    uint8_t t201 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t202 = (uint8_t)(t201 == ((uint8_t)41ULL));
                    if (!t202) {
                        goto gm_lb16;
                    }
                    {
                        memmove(((uint8_t *)&gm_l12), ((((uint8_t *)t109) + 8) + 8), 24);
                    }
                    {
                        void * t203 = gm_l0;
                        void * t204 = gm_l1;
                        gm_t3dcoc7077t1q t205 = GM_LD(gm_t3dcoc7077t1q, ((uint8_t *)&gm_l12));
                        gm_f_else_expr_lrum9ir_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t203, t204, &t205);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb16:;
                {
                    uint8_t t206 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t207 = (uint8_t)(t206 == ((uint8_t)40ULL));
                    if (!t207) {
                        goto gm_lb17;
                    }
                    void * t208 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l13 = t208;
                    uint8_t t209 = GM_LD(uint8_t, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l14 = t209;
                    {
                        void * t210 = gm_l0;
                        void * t211 = gm_l13;
                        gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l145, (void *)NULL, cx, NULL, t210, t211);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t212 = (uint8_t)((((uint8_t *)&gm_l145))[56] != 0);
                    if (t212) {
                        memmove(((uint8_t *)&F.l15), ((uint8_t *)&gm_l145), 56);
                    } else {
                        void * t213 = gm_l0;
                        void * t214 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t213, t214);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    void * t215 = gm_l0;
                    void * t216 = gm_l2;
                    void * t217 = (void *)(((uint8_t *)t216) + 8);
                    gm_t88rcucg1b7uk t218 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t217);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t219 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t215, t218);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l16 = t219;
                    {
                        void * t220 = gm_l0;
                        uint32_t t221 = gm_l16;
                        uint8_t t222 = gm_l14;
                        gm_tlg23kb3oj23s t223 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l15));
                        gm_t3349g713hmcr t224;
                        GM_ST(uint32_t, (uint8_t *)&t224 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t224 + 65, 0);
                        GM_ST(uint16_t, (uint8_t *)&t224 + 66, 0);
                        GM_ST(uint32_t, (uint8_t *)&t224 + 68, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t224 + 0), t221);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t224 + 8), t223);
                        GM_ST(uint8_t, ((uint8_t *)&t224 + 64), t222);
                        void * t225 = gm_l1;
                        gm_tl874t2atnlh3 t226 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t225) + 72));
                        gm_t8658kcqovtpe t227;
                        memset(&t227, 0, sizeof t227);
                        GM_ST(uint8_t, ((uint8_t *)&t227 + 0), ((uint8_t)23ULL));
                        GM_ST(gm_t3349g713hmcr, ((uint8_t *)&t227 + 16), t224);
                        gm_b0_1 t228 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t220, &t227, t226);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t229 = gm_l0;
                        uint32_t t230 = gm_l16;
                        uint8_t t231 = gm_l14;
                        gm_t7b7esi3n9r90 t232;
                        memset(&t232, 0, sizeof t232);
                        GM_ST(uint8_t, ((uint8_t *)&t232 + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t232 + 16), t230);
                        gm_tlg23kb3oj23s t233 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l15));
                        gm_t6j9ipvj0d6k5 t234;
                        GM_ST(uint8_t, (uint8_t *)&t234 + 105, 0);
                        GM_ST(uint16_t, (uint8_t *)&t234 + 106, 0);
                        GM_ST(uint32_t, (uint8_t *)&t234 + 108, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t234 + 0), t232);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t234 + 48), t233);
                        GM_ST(uint8_t, ((uint8_t *)&t234 + 104), t231);
                        gm_tkj0hg83g38nr t235;
                        memset(&t235, 0, sizeof t235);
                        GM_ST(uint8_t, ((uint8_t *)&t235 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t6j9ipvj0d6k5, ((uint8_t *)&t235 + 16), t234);
                        void * t236 = gm_l1;
                        gm_tl874t2atnlh3 t237 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t236) + 72));
                        gm_t8658kcqovtpe t238;
                        GM_ST(uint8_t, (uint8_t *)&t238 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t238 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t238 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t238 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t238 + 0), ((uint8_t)26ULL));
                        GM_ST(gm_tkj0hg83g38nr, ((uint8_t *)&t238 + 16), t235);
                        gm_b0_1 t239 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t229, &t238, t237);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t240 = gm_l2;
                        void * t241 = gm_l1;
                        gm_t88rcucg1b7uk t242 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t241));
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l146, (void *)NULL, cx, NULL, t240, t242);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t243 = GM_LD(uint64_t, ((uint8_t *)&gm_l146));
                    uint8_t t244 = ((t243 == ((uint64_t)0ULL)));
                    if (t244) {
                        void * t245 = gm_l1;
                        gm_t88rcucg1b7uk t246 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t245));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t246));
                        goto gm_fdone;
                    }
                    {
                        void * t247 = gm_l0;
                        void * t248 = gm_l0;
                        void * t249 = gm_l13;
                        gm_t88rcucg1b7uk t250 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t249));
                        gm_tlg23kb3oj23s t251 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l15));
                        uint64_t t252 = gm_f_payload_off_o6q9s7n_sso7d0d((void *)NULL, cx, NULL, t248, t250);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t253 = gm_l1;
                        gm_t88rcucg1b7uk t254 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t253));
                        gm_tlcm4lvu3g1a8 t255;
                        GM_ST(uint32_t, (uint8_t *)&t255 + 12, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t255 + 0), t252);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t255 + 8), t254);
                        gm_tfqmtuprvunod t256;
                        memset(&t256, 0, sizeof t256);
                        GM_ST(uint8_t, ((uint8_t *)&t256 + 0), ((uint8_t)4ULL));
                        GM_ST(gm_tlcm4lvu3g1a8, ((uint8_t *)&t256 + 16), t255);
                        gm_tlg23kb3oj23s t257;
                        gm_f_project_6hpd48e_sso7d0d((void *)&t257, (void *)NULL, cx, NULL, &t251, &t256);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t258 = gm_l1;
                        gm_t88rcucg1b7uk t259 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t258));
                        void * t260 = gm_l1;
                        gm_tl874t2atnlh3 t261 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t260) + 72));
                        gm_f_load_go4fgkp_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t247, &t257, t259, t261);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t262 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t263 = (uint8_t)(t262 == ((uint8_t)42ULL));
                    if (!t263) {
                        goto gm_lb18;
                    }
                    {
                        memmove(((uint8_t *)&gm_l17), ((((uint8_t *)t109) + 8) + 8), 24);
                    }
                    {
                        void * t264 = gm_l0;
                        void * t265 = gm_l1;
                        gm_t083kd7b1kkag t266 = GM_LD(gm_t083kd7b1kkag, ((uint8_t *)&gm_l17));
                        gm_f_try_expr_2gjs5f7_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t264, t265, &t266);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb18:;
                {
                    uint8_t t267 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t268 = (uint8_t)(t267 == ((uint8_t)57ULL));
                    if (!t268) {
                        goto gm_lb19;
                    }
                    void * t269 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l18 = t269;
                    void * t270 = gm_l0;
                    void * t271 = gm_l1;
                    gm_t88rcucg1b7uk t272 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t271));
                    uint32_t t273 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t270, t272);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t273;
                    {
                        void * t274 = gm_l0;
                        uint32_t t275 = gm_l19;
                        void * t276 = gm_l18;
                        gm_ttggq7ng4kp3p t277;
                        GM_ST(uint32_t, (uint8_t *)&t277 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t277 + 0), t275);
                        GM_ST(void *, ((uint8_t *)&t277 + 8), t276);
                        void * t278 = gm_l1;
                        gm_tl874t2atnlh3 t279 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t278) + 72));
                        gm_t8658kcqovtpe t280;
                        memset(&t280, 0, sizeof t280);
                        GM_ST(uint8_t, ((uint8_t *)&t280 + 0), ((uint8_t)19ULL));
                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t280 + 16), t277);
                        gm_b0_1 t281 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t274, &t280, t279);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t282 = gm_l19;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t282);
                        goto gm_fdone;
                    }
                }
gm_lb19:;
                {
                    uint8_t t283 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t284 = (uint8_t)(t283 == ((uint8_t)25ULL));
                    if (!t284) {
                        goto gm_lb20;
                    }
                    void * t285 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l20 = t285;
                    {
                        void * t286 = gm_l0;
                        void * t287 = gm_l20;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l21, (void *)NULL, cx, NULL, t286, t287);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t288 = gm_l0;
                    void * t289 = gm_l20;
                    gm_t88rcucg1b7uk t290 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t289));
                    uint32_t t291 = gm_f_synthetic_t3b2kd0_sso7d0d((void *)NULL, cx, NULL, t288, t290);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t291;
                    void * t292 = gm_l0;
                    void * t293 = GM_LD(void *, (((uint8_t *)t292) + 16));
                    uint64_t t294 = GM_LD(uint64_t, ((((uint8_t *)t292) + 16) + 8));
                    uint32_t t295 = gm_l22;
                    if ((uintptr_t)t295 >= (uintptr_t)(t294)) gm_trap_index((uintptr_t)t295, t294, gm_srccujoh2vgr9aq, 247, 13);
                    GM_ST(uint8_t, ((((uint8_t *)t293) + (uintptr_t)t295 * 32) + 25), ((uint8_t)1));
                    {
                        void * t296 = gm_l0;
                        uint32_t t297 = gm_l22;
                        gm_tlg23kb3oj23s t298;
                        gm_f_local_place_qnf3mb2((void *)&t298, t297);
                        gm_t7b7esi3n9r90 t299 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l21));
                        gm_t6fp3q71vjrmk t300;
                        GM_ST(uint64_t, (uint8_t *)&t300 + 56, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t300 + 0), t298);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t300 + 64), t299);
                        void * t301 = gm_l20;
                        gm_tl874t2atnlh3 t302 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t301) + 72));
                        gm_t8658kcqovtpe t303;
                        memset(&t303, 0, sizeof t303);
                        GM_ST(uint8_t, ((uint8_t *)&t303 + 0), ((uint8_t)25ULL));
                        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t303 + 16), t300);
                        gm_b0_1 t304 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t296, &t303, t302);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t305 = gm_l0;
                    void * t306 = gm_l1;
                    gm_t88rcucg1b7uk t307 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t306));
                    uint32_t t308 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t305, t307);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l23 = t308;
                    {
                        void * t309 = gm_l0;
                        uint32_t t310 = gm_l23;
                        uint32_t t311 = gm_l22;
                        gm_tlg23kb3oj23s t312;
                        gm_f_local_place_qnf3mb2((void *)&t312, t311);
                        gm_tlpcrb3vu6o2d t313;
                        GM_ST(uint32_t, (uint8_t *)&t313 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t313 + 0), t310);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t313 + 8), t312);
                        void * t314 = gm_l1;
                        gm_tl874t2atnlh3 t315 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t314) + 72));
                        gm_t8658kcqovtpe t316;
                        memset(&t316, 0, sizeof t316);
                        GM_ST(uint8_t, ((uint8_t *)&t316 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_tlpcrb3vu6o2d, ((uint8_t *)&t316 + 16), t313);
                        gm_b0_1 t317 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t309, &t316, t315);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t318 = gm_l23;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t318);
                        goto gm_fdone;
                    }
                }
gm_lb20:;
            }
            {
                {
                    uint8_t t319 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t320 = (uint8_t)(t319 == ((uint8_t)45ULL));
                    if (!t320) {
                        goto gm_lb21;
                    }
                    void * t321 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l24 = t321;
                    void * t322 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l25 = t322;
                    uint8_t t323 = GM_LD(uint8_t, (((((uint8_t *)t109) + 8) + 8) + 16));
                    gm_l26 = t323;
                    {
                        void * t324 = gm_l0;
                        void * t325 = gm_l24;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l27, (void *)NULL, cx, NULL, t324, t325);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t326 = gm_l0;
                        void * t327 = gm_l25;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l28, (void *)NULL, cx, NULL, t326, t327);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t328 = gm_l0;
                    void * t329 = gm_l1;
                    gm_t88rcucg1b7uk t330 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t329));
                    uint32_t t331 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t328, t330);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l29 = t331;
                    {
                        void * t332 = gm_l0;
                        uint32_t t333 = gm_l29;
                        uint8_t t334 = gm_l26;
                        gm_t7b7esi3n9r90 t335 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l27));
                        gm_t7b7esi3n9r90 t336 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l28));
                        gm_tr6ll1dg9imrl t337;
                        GM_ST(uint8_t, (uint8_t *)&t337 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t337 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t337 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t337 + 0), t333);
                        GM_ST(uint8_t, ((uint8_t *)&t337 + 4), t334);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t337 + 16), t335);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t337 + 64), t336);
                        void * t338 = gm_l1;
                        gm_tl874t2atnlh3 t339 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t338) + 72));
                        gm_t8658kcqovtpe t340;
                        memset(&t340, 0, sizeof t340);
                        GM_ST(uint8_t, ((uint8_t *)&t340 + 0), ((uint8_t)20ULL));
                        GM_ST(gm_tr6ll1dg9imrl, ((uint8_t *)&t340 + 16), t337);
                        gm_b0_1 t341 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t332, &t340, t339);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t342 = gm_l29;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t342);
                        goto gm_fdone;
                    }
                }
gm_lb21:;
                {
                    uint8_t t343 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t344 = (uint8_t)(t343 == ((uint8_t)53ULL));
                    if (!t344) {
                        goto gm_lb22;
                    }
                    void * t345 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l30 = t345;
                    void * t346 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l31 = t346;
                    {
                        void * t347 = gm_l0;
                        void * t348 = gm_l30;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l32, (void *)NULL, cx, NULL, t347, t348);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t349 = gm_l0;
                        void * t350 = gm_l31;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l33, (void *)NULL, cx, NULL, t349, t350);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t351 = gm_l0;
                        gm_t7b7esi3n9r90 t352 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l32));
                        gm_t7b7esi3n9r90 t353 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l33));
                        gm_tthvfhsvm2g0s t354;
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t354 + 0), t352);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t354 + 48), t353);
                        void * t355 = gm_l1;
                        gm_tl874t2atnlh3 t356 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t355) + 72));
                        gm_t8658kcqovtpe t357;
                        memset(&t357, 0, sizeof t357);
                        GM_ST(uint8_t, ((uint8_t *)&t357 + 0), ((uint8_t)40ULL));
                        GM_ST(gm_tthvfhsvm2g0s, ((uint8_t *)&t357 + 16), t354);
                        gm_b0_1 t358 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t351, &t357, t356);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t359 = gm_l1;
                        gm_t88rcucg1b7uk t360 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t359));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t360));
                        goto gm_fdone;
                    }
                }
gm_lb22:;
                {
                    uint8_t t361 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t362 = (uint8_t)(t361 == ((uint8_t)54ULL));
                    if (!t362) {
                        goto gm_lb23;
                    }
                    void * t363 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l34 = t363;
                    {
                        void * t364 = gm_l0;
                        void * t365 = gm_l34;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l35, (void *)NULL, cx, NULL, t364, t365);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t366 = gm_l0;
                        gm_t7b7esi3n9r90 t367 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l35));
                        void * t368 = gm_l1;
                        gm_tl874t2atnlh3 t369 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t368) + 72));
                        gm_t8658kcqovtpe t370;
                        memset(&t370, 0, sizeof t370);
                        GM_ST(uint8_t, ((uint8_t *)&t370 + 0), ((uint8_t)41ULL));
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t370 + 16), t367);
                        gm_b0_1 t371 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t366, &t370, t369);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t372 = gm_l1;
                        gm_t88rcucg1b7uk t373 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t372));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t373));
                        goto gm_fdone;
                    }
                }
gm_lb23:;
            }
            {
                {
                    uint8_t t374 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t375 = (uint8_t)(t374 == ((uint8_t)59ULL));
                    if (!t375) {
                        goto gm_lb24;
                    }
                    {
                        memmove(((uint8_t *)&F.l36), ((((uint8_t *)t109) + 8) + 8), 40);
                    }
                    {
                        void * t376 = gm_l0;
                        void * t377 = gm_l1;
                        gm_t710lsrq1m8gk t378 = GM_LD(gm_t710lsrq1m8gk, ((uint8_t *)&F.l36));
                        gm_f_with_expr_g16bcnu_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t376, t377, &t378);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb24:;
                {
                    uint8_t t379 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t380 = (uint8_t)(t379 == ((uint8_t)55ULL));
                    if (!t380) {
                        goto gm_lb25;
                    }
                    void * t381 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l37 = t381;
                    void * t382 = gm_l37;
                    {
                        {
                            uint8_t t383 = GM_LD(uint8_t, (((uint8_t *)t382) + 0));
                            uint8_t t384 = (uint8_t)(t383 == ((uint8_t)0ULL));
                            if (!t384) {
                                goto gm_lb27;
                            }
                            {
                                memmove(((uint8_t *)&gm_l38), (((uint8_t *)t382) + 8), 24);
                            }
                            uint32_t t385 = GM_LD(uint32_t, ((((uint8_t *)t382) + 8) + 24));
                            gm_l39 = t385;
                            {
                                uint32_t t386 = gm_l39;
                                gm_tiilmfd16v3fc t387 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l38));
                                gm_t419mo45g7j0a t388;
                                GM_ST(uint32_t, (uint8_t *)&t388 + 28, 0);
                                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t388 + 0), t387);
                                GM_ST(uint32_t, ((uint8_t *)&t388 + 24), t386);
                                GM_ST(uint8_t, (uint8_t *)&F.l41 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l41 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l41 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l41 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l41 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l41 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l41 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_t419mo45g7j0a, ((uint8_t *)&F.l41 + 16), t388);
                            }
                            goto gm_lb26;
                        }
gm_lb27:;
                        {
                            uint8_t t389 = GM_LD(uint8_t, (((uint8_t *)t382) + 0));
                            uint8_t t390 = (uint8_t)(t389 == ((uint8_t)1ULL));
                            if (!t390) {
                                goto gm_lb28;
                            }
                            void * t391 = GM_LD(void *, (((uint8_t *)t382) + 8));
                            gm_l40 = t391;
                            {
                                void * t392 = gm_l0;
                                void * t393 = gm_l40;
                                gm_t7b7esi3n9r90 t394;
                                gm_f_expr_tp86bm9_sso7d0d((void *)&t394, (void *)NULL, cx, NULL, t392, t393);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l41 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l41 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l41 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l41 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l41 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l41 + 16), t394);
                            }
                            goto gm_lb26;
                        }
gm_lb28:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 273, 26);
                    }
gm_lb26:;
                    {
                        memset(&F.l42, 0, sizeof F.l42);
                    }
                    {
                        {
                            void * t395 = gm_l37;
                            uint8_t t396 = (uint8_t)(GM_LD(void *, (((uint8_t *)t395) + 88)) != 0);
                            if (!t396) {
                                goto gm_lb30;
                            }
                            void * t397 = GM_LD(void *, (((uint8_t *)t395) + 88));
                            gm_l43 = t397;
                            {
                                void * t398 = gm_l0;
                                void * t399 = gm_l43;
                                gm_t7b7esi3n9r90 t400;
                                gm_f_expr_tp86bm9_sso7d0d((void *)&t400, (void *)NULL, cx, NULL, t398, t399);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l42 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l42 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l42 + 52, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l42 + 56, 0);
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l42), t400);
                                ((uint8_t *)&F.l42)[48] = 1;
                            }
                            goto gm_lb29;
                        }
gm_lb30:;
                    }
gm_lb29:;
                    void * t401 = gm_l0;
                    void * t402 = gm_l37;
                    gm_b16_8 t403 = GM_LD(gm_b16_8, (((uint8_t *)t402) + 72));
                    gm_b16_8 t404 = gm_f_exprs_r7m130e_sso7d0d((void *)NULL, cx, NULL, t401, t403);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l44 = t404;
                    {
                        void * t405 = gm_l0;
                        void * t406 = gm_l37;
                        gm_b16_8 t407 = GM_LD(gm_b16_8, (((uint8_t *)t406) + 40));
                        void * t408 = gm_l37;
                        gm_b16_8 t409 = GM_LD(gm_b16_8, (((uint8_t *)t408) + 56));
                        gm_b16_8 t410 = gm_l44;
                        gm_t9i04n6j2d1gi t411 = GM_LD(gm_t9i04n6j2d1gi, ((uint8_t *)&F.l41));
                        gm_tf8kfhcnval78 t412 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l42));
                        gm_tihh2qes0hpd4 t413;
                        GM_ST(gm_t9i04n6j2d1gi, ((uint8_t *)&t413 + 0), t411);
                        GM_ST(gm_b16_8, ((uint8_t *)&t413 + 64), t407);
                        GM_ST(gm_b16_8, ((uint8_t *)&t413 + 80), t409);
                        GM_ST(gm_b16_8, ((uint8_t *)&t413 + 96), t410);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t413 + 112), t412);
                        void * t414 = gm_l1;
                        gm_tl874t2atnlh3 t415 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t414) + 72));
                        gm_t8658kcqovtpe t416;
                        GM_ST(uint8_t, (uint8_t *)&t416 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t416 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t416 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t416 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t416 + 192, 0);
                        GM_ST(uint64_t, (uint8_t *)&t416 + 200, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t416 + 0), ((uint8_t)13ULL));
                        GM_ST(gm_tihh2qes0hpd4, ((uint8_t *)&t416 + 16), t413);
                        gm_b0_1 t417 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t405, &t416, t415);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t418 = gm_l1;
                        gm_t88rcucg1b7uk t419 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t418));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t419));
                        goto gm_fdone;
                    }
                }
gm_lb25:;
            }
            {
                {
                    uint8_t t420 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t421 = (uint8_t)(t420 == ((uint8_t)1ULL));
                    if (!t421) {
                        goto gm_lb31;
                    }
                    double t422 = GM_LD(double, ((((uint8_t *)t109) + 8) + 8));
                    gm_l45 = t422;
                    void * t423 = gm_l0;
                    void * t424 = gm_l1;
                    double t425 = gm_l45;
                    gm_f_float_value_o4b87lc_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t423, t424, t425);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb31:;
                {
                    uint8_t t426 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t427 = (uint8_t)(t426 == ((uint8_t)3ULL));
                    if (!t427) {
                        goto gm_lb32;
                    }
                    uint8_t t428 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 8));
                    gm_l46 = t428;
                    void * t429 = gm_l1;
                    gm_t88rcucg1b7uk t430 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t429));
                    uint8_t t431 = gm_l46;
                    if (t431) {
                        gm_l147 = ((uint64_t)1ULL);
                    } else {
                        gm_l147 = ((uint64_t)0ULL);
                    }
                    uint64_t t432 = gm_l147;
                    gm_tfbnciphf3261 t433;
                    GM_ST(uint32_t, (uint8_t *)&t433 + 4, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t433 + 0), t430);
                    GM_ST(uint64_t, ((uint8_t *)&t433 + 8), t432);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tfbnciphf3261, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t433);
                    goto gm_fdone;
                }
gm_lb32:;
                {
                    uint8_t t434 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t435 = (uint8_t)(t434 == ((uint8_t)6ULL));
                    if (!t435) {
                        goto gm_lb33;
                    }
                    {
                        {
                            {
                                void * t436 = gm_l0;
                                void * t437 = gm_l1;
                                gm_t88rcucg1b7uk t438 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t437));
                                gm_f_word_1sfojus_sso7d0d((void *)&gm_l148, (void *)NULL, cx, NULL, t436, t438, ((uint64_t)0ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t439 = (uint8_t)((((uint8_t *)&gm_l148))[48] != 0);
                            if (!t439) {
                                goto gm_lb35;
                            }
                            {
                                memmove(((uint8_t *)&F.l47), ((uint8_t *)&gm_l148), 48);
                            }
                            {
                                memmove(gm_out, ((uint8_t *)&F.l47), 48);
                                goto gm_fdone;
                            }
                        }
gm_lb35:;
                    }
gm_lb34:;
                    void * t440 = gm_l0;
                    void * t441 = gm_l1;
                    gm_t88rcucg1b7uk t442 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t441));
                    uint32_t t443 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t440, t442);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l48 = t443;
                    {
                        void * t444 = gm_l0;
                        uint32_t t445 = gm_l48;
                        gm_tf8kfhcnval78 t446;
                        memset(&t446, 0, sizeof t446);
                        gm_t9qkh0rsooc8d t447;
                        GM_ST(uint8_t, ((uint8_t *)&t447 + 0), ((uint8_t)0ULL));
                        gm_tg85uffmq8b38 t448;
                        GM_ST(uint8_t, (uint8_t *)&t448 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t448 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t448 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t448 + 0), t445);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t448 + 4), t447);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t448 + 16), t446);
                        void * t449 = gm_l1;
                        gm_tl874t2atnlh3 t450 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t449) + 72));
                        gm_t8658kcqovtpe t451;
                        memset(&t451, 0, sizeof t451);
                        GM_ST(uint8_t, ((uint8_t *)&t451 + 0), ((uint8_t)15ULL));
                        GM_ST(gm_tg85uffmq8b38, ((uint8_t *)&t451 + 16), t448);
                        gm_b0_1 t452 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t444, &t451, t450);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t453 = gm_l48;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t453);
                        goto gm_fdone;
                    }
                }
gm_lb33:;
                {
                    {
                        {
                            uint8_t t454 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t455 = (uint8_t)(t454 == ((uint8_t)15ULL));
                            if (!t455) {
                                goto gm_lb38;
                            }
                            goto gm_lb37;
                        }
gm_lb38:;
                        {
                            uint8_t t456 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t457 = (uint8_t)(t456 == ((uint8_t)16ULL));
                            if (!t457) {
                                goto gm_lb39;
                            }
                            goto gm_lb37;
                        }
gm_lb39:;
                        {
                            uint8_t t458 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t459 = (uint8_t)(t458 == ((uint8_t)17ULL));
                            if (!t459) {
                                goto gm_lb40;
                            }
                            goto gm_lb37;
                        }
gm_lb40:;
                        {
                            uint8_t t460 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t461 = (uint8_t)(t460 == ((uint8_t)14ULL));
                            if (!t461) {
                                goto gm_lb41;
                            }
                            goto gm_lb37;
                        }
gm_lb41:;
                        {
                            uint8_t t462 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t463 = (uint8_t)(t462 == ((uint8_t)18ULL));
                            if (!t463) {
                                goto gm_lb42;
                            }
                            goto gm_lb37;
                        }
gm_lb42:;
                        {
                            uint8_t t464 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t465 = (uint8_t)(t464 == ((uint8_t)19ULL));
                            if (!t465) {
                                goto gm_lb43;
                            }
                            goto gm_lb37;
                        }
gm_lb43:;
                        {
                            uint8_t t466 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t467 = (uint8_t)(t466 == ((uint8_t)20ULL));
                            if (!t467) {
                                goto gm_lb44;
                            }
                            goto gm_lb37;
                        }
gm_lb44:;
                        goto gm_lb36;
                    }
gm_lb37:;
                    {
                        {
                            void * t468 = gm_l1;
                            uint8_t t469 = GM_LD(uint8_t, ((((uint8_t *)t468) + 8) + 0));
                            uint8_t t470 = (uint8_t)(t469 == ((uint8_t)14ULL));
                            if (!t470) {
                                goto gm_lb46;
                            }
                            gm_tl874t2atnlh3 t471 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t468) + 8) + 8) + 16));
                            gm_l49 = t471;
                            {
                                void * t472 = gm_l0;
                                gm_tl874t2atnlh3 t473 = gm_l49;
                                void * t474 = gm_l1;
                                gm_t88rcucg1b7uk t475 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t474));
                                gm_f_const_word_jjfe4s1_sso7d0d((void *)&gm_l149, (void *)NULL, cx, NULL, t472, t473, t475);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t476 = (uint8_t)((((uint8_t *)&gm_l149))[48] != 0);
                            if (!t476) {
                                goto gm_lb46;
                            }
                            {
                                memmove(((uint8_t *)&F.l50), ((uint8_t *)&gm_l149), 48);
                            }
                            {
                                memmove(gm_out, ((uint8_t *)&F.l50), 48);
                                goto gm_fdone;
                            }
                        }
gm_lb46:;
                    }
gm_lb45:;
                    {
                        {
                            void * t477 = gm_l1;
                            uint8_t t478 = GM_LD(uint8_t, ((((uint8_t *)t477) + 8) + 0));
                            uint8_t t479 = (uint8_t)(t478 == ((uint8_t)19ULL));
                            if (!t479) {
                                goto gm_lb48;
                            }
                            void * t480 = GM_LD(void *, ((((uint8_t *)t477) + 8) + 8));
                            gm_l51 = t480;
                            uint32_t t481 = GM_LD(uint32_t, (((((uint8_t *)t477) + 8) + 8) + 8));
                            gm_l52 = t481;
                            void * t482 = gm_l0;
                            void * t483 = gm_l51;
                            gm_t88rcucg1b7uk t484 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t483));
                            uint8_t t485 = gm_f_is_bits_pbijkuf(t482, GM_CONV(gm_csguankko4lmhd, t484));
                            if (!t485) {
                                goto gm_lb48;
                            }
                            {
                                void * t486 = gm_l0;
                                void * t487 = gm_l51;
                                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l53, (void *)NULL, cx, NULL, t486, t487);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t488 = gm_l0;
                            void * t489 = gm_l1;
                            gm_t88rcucg1b7uk t490 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t489));
                            uint32_t t491 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t488, t490);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l54 = t491;
                            {
                                void * t492 = gm_l0;
                                uint32_t t493 = gm_l54;
                                uint32_t t494 = gm_l52;
                                gm_t7b7esi3n9r90 t495 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l53));
                                gm_tcpisgbff1dqv t496;
                                GM_ST(uint32_t, (uint8_t *)&t496 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t496 + 8, 0);
                                GM_ST(uint32_t, (uint8_t *)&t496 + 68, 0);
                                GM_ST(uint64_t, (uint8_t *)&t496 + 72, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t496 + 0), t493);
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t496 + 16), t495);
                                GM_ST(uint32_t, ((uint8_t *)&t496 + 64), t494);
                                void * t497 = gm_l1;
                                gm_tl874t2atnlh3 t498 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t497) + 72));
                                gm_t8658kcqovtpe t499;
                                memset(&t499, 0, sizeof t499);
                                GM_ST(uint8_t, ((uint8_t *)&t499 + 0), ((uint8_t)21ULL));
                                GM_ST(gm_tcpisgbff1dqv, ((uint8_t *)&t499 + 16), t496);
                                gm_b0_1 t500 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t492, &t499, t498);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                uint32_t t501 = gm_l54;
                                memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                                GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                                GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t501);
                                goto gm_fdone;
                            }
                        }
gm_lb48:;
                    }
gm_lb47:;
                    {
                        void * t502 = gm_l0;
                        void * t503 = gm_l1;
                        gm_f_place_oohr45n_sso7d0d((void *)&gm_l150, (void *)NULL, cx, NULL, t502, t503);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t504 = (uint8_t)((((uint8_t *)&gm_l150))[56] != 0);
                    if (t504) {
                        memmove(((uint8_t *)&F.l55), ((uint8_t *)&gm_l150), 56);
                    } else {
                        void * t505 = gm_l0;
                        void * t506 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t505, t506);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t507 = gm_l2;
                        void * t508 = gm_l1;
                        gm_t88rcucg1b7uk t509 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t508));
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l151, (void *)NULL, cx, NULL, t507, t509);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t510 = GM_LD(uint64_t, ((uint8_t *)&gm_l151));
                    uint8_t t511 = ((t510 == ((uint64_t)0ULL)));
                    if (t511) {
                        void * t512 = gm_l1;
                        gm_t88rcucg1b7uk t513 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t512));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t513));
                        goto gm_fdone;
                    }
                    {
                        void * t514 = gm_l0;
                        void * t515 = gm_l1;
                        gm_t88rcucg1b7uk t516 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t515));
                        void * t517 = gm_l1;
                        gm_tl874t2atnlh3 t518 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t517) + 72));
                        gm_tlg23kb3oj23s t519 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l55));
                        gm_f_load_go4fgkp_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t514, &t519, t516, t518);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb36:;
            }
            {
                {
                    uint8_t t520 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t521 = (uint8_t)(t520 == ((uint8_t)22ULL));
                    if (!t521) {
                        goto gm_lb49;
                    }
                    void * t522 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l56 = t522;
                    {
                        void * t523 = gm_l0;
                        void * t524 = gm_l56;
                        gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l152, (void *)NULL, cx, NULL, t523, t524);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t525 = (uint8_t)((((uint8_t *)&gm_l152))[56] != 0);
                    if (t525) {
                        memmove(((uint8_t *)&F.l57), ((uint8_t *)&gm_l152), 56);
                    } else {
                        void * t526 = gm_l0;
                        void * t527 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t526, t527);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t528 = gm_l0;
                        void * t529 = gm_l0;
                        gm_tlg23kb3oj23s t530 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l57));
                        uint64_t t531 = gm_f_ptr_size_lig81gu_sso7d0d((void *)NULL, cx, NULL, t529);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tb31k5l794t7p t532;
                        GM_ST(uint32_t, (uint8_t *)&t532 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t532 + 0), ((uint32_t)1ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t532 + 8), t531);
                        gm_tfqmtuprvunod t533;
                        memset(&t533, 0, sizeof t533);
                        GM_ST(uint8_t, ((uint8_t *)&t533 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t533 + 16), t532);
                        gm_tlg23kb3oj23s t534;
                        gm_f_project_6hpd48e_sso7d0d((void *)&t534, (void *)NULL, cx, NULL, &t530, &t533);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t535 = gm_l1;
                        gm_t88rcucg1b7uk t536 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t535));
                        void * t537 = gm_l1;
                        gm_tl874t2atnlh3 t538 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t537) + 72));
                        gm_f_load_go4fgkp_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t528, &t534, t536, t538);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb49:;
                {
                    uint8_t t539 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t540 = (uint8_t)(t539 == ((uint8_t)23ULL));
                    if (!t540) {
                        goto gm_lb50;
                    }
                    void * t541 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l58 = t541;
                    {
                        void * t542 = gm_l0;
                        void * t543 = gm_l58;
                        gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l153, (void *)NULL, cx, NULL, t542, t543);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t544 = (uint8_t)((((uint8_t *)&gm_l153))[56] != 0);
                    if (t544) {
                        memmove(((uint8_t *)&F.l59), ((uint8_t *)&gm_l153), 56);
                    } else {
                        void * t545 = gm_l0;
                        void * t546 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t545, t546);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t547 = gm_l0;
                        gm_tb31k5l794t7p t548;
                        GM_ST(uint32_t, (uint8_t *)&t548 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t548 + 0), ((uint32_t)0ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t548 + 8), ((uint64_t)0ULL));
                        gm_tfqmtuprvunod t549;
                        memset(&t549, 0, sizeof t549);
                        GM_ST(uint8_t, ((uint8_t *)&t549 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t549 + 16), t548);
                        gm_tlg23kb3oj23s t550;
                        gm_f_project_6hpd48e_sso7d0d((void *)&t550, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l59)), &t549);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t551 = gm_l1;
                        gm_t88rcucg1b7uk t552 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t551));
                        void * t553 = gm_l1;
                        gm_tl874t2atnlh3 t554 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t553) + 72));
                        gm_f_load_go4fgkp_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t547, &t550, t552, t554);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb50:;
                {
                    uint8_t t555 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t556 = (uint8_t)(t555 == ((uint8_t)24ULL));
                    if (!t556) {
                        goto gm_lb51;
                    }
                    void * t557 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l60 = t557;
                    {
                        void * t558 = gm_l0;
                        void * t559 = gm_l60;
                        gm_f_place_oohr45n_sso7d0d((void *)&gm_l154, (void *)NULL, cx, NULL, t558, t559);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t560 = (uint8_t)((((uint8_t *)&gm_l154))[56] != 0);
                    if (t560) {
                        memmove(((uint8_t *)&F.l61), ((uint8_t *)&gm_l154), 56);
                    } else {
                        void * t561 = gm_l0;
                        void * t562 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t561, t562);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    void * t563 = gm_l0;
                    void * t564 = (void *)((uint8_t *)&F.l61);
                    gm_f_mark_addressed_t8qojin(t563, t564);
                    void * t565 = gm_l0;
                    void * t566 = gm_l1;
                    gm_t88rcucg1b7uk t567 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t566));
                    uint32_t t568 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t565, t567);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l62 = t568;
                    {
                        void * t569 = gm_l0;
                        uint32_t t570 = gm_l62;
                        gm_tlg23kb3oj23s t571 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l61));
                        gm_tlpcrb3vu6o2d t572;
                        GM_ST(uint32_t, (uint8_t *)&t572 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t572 + 0), t570);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t572 + 8), t571);
                        void * t573 = gm_l1;
                        gm_tl874t2atnlh3 t574 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t573) + 72));
                        gm_t8658kcqovtpe t575;
                        memset(&t575, 0, sizeof t575);
                        GM_ST(uint8_t, ((uint8_t *)&t575 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_tlpcrb3vu6o2d, ((uint8_t *)&t575 + 16), t572);
                        gm_b0_1 t576 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t569, &t575, t574);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t577 = gm_l62;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t577);
                        goto gm_fdone;
                    }
                }
gm_lb51:;
            }
            {
                {
                    uint8_t t578 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t579 = (uint8_t)(t578 == ((uint8_t)26ULL));
                    if (!t579) {
                        goto gm_lb52;
                    }
                    uint32_t t580 = GM_LD(uint32_t, ((((uint8_t *)t109) + 8) + 8));
                    gm_l63 = t580;
                    void * t581 = gm_l0;
                    void * t582 = gm_l1;
                    gm_t88rcucg1b7uk t583 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t582));
                    uint32_t t584 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t581, t583);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l64 = t584;
                    {
                        void * t585 = gm_l0;
                        uint32_t t586 = gm_l64;
                        uint32_t t587 = gm_l63;
                        void * t588 = gm_l2;
                        void * t589 = (void *)(((uint8_t *)t588) + 8);
                        void * t590 = gm_l1;
                        gm_t88rcucg1b7uk t591 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t590));
                        gm_f_kind_jcnt4hm((void *)&gm_l156, t589, GM_CONV(gm_csguankko4lmhd, t591));
                        {
                            {
                                uint8_t t592 = GM_LD(uint8_t, (((uint8_t *)&gm_l156) + 0));
                                uint8_t t593 = (uint8_t)(t592 == ((uint8_t)15ULL));
                                if (!t593) {
                                    goto gm_lb54;
                                }
                                gm_l155 = ((uint8_t)1);
                                goto gm_lb53;
                            }
gm_lb54:;
                            {
                                gm_l155 = ((uint8_t)0);
                                goto gm_lb53;
                            }
gm_lb55:;
                            gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 322, 34);
                        }
gm_lb53:;
                        uint8_t t594 = gm_l155;
                        gm_tilqfqdpj446h t595;
                        GM_ST(uint8_t, (uint8_t *)&t595 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t595 + 10, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t595 + 0), t586);
                        GM_ST(uint32_t, ((uint8_t *)&t595 + 4), t587);
                        GM_ST(uint8_t, ((uint8_t *)&t595 + 8), t594);
                        void * t596 = gm_l1;
                        gm_tl874t2atnlh3 t597 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t596) + 72));
                        gm_t8658kcqovtpe t598;
                        memset(&t598, 0, sizeof t598);
                        GM_ST(uint8_t, ((uint8_t *)&t598 + 0), ((uint8_t)16ULL));
                        GM_ST(gm_tilqfqdpj446h, ((uint8_t *)&t598 + 16), t595);
                        gm_b0_1 t599 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t585, &t598, t597);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t600 = gm_l64;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t600);
                        goto gm_fdone;
                    }
                }
gm_lb52:;
                {
                    uint8_t t601 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t602 = (uint8_t)(t601 == ((uint8_t)27ULL));
                    if (!t602) {
                        goto gm_lb56;
                    }
                    uint32_t t603 = GM_LD(uint32_t, ((((uint8_t *)t109) + 8) + 8));
                    gm_l65 = t603;
                    void * t604 = gm_l0;
                    void * t605 = gm_l1;
                    gm_t88rcucg1b7uk t606 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t605));
                    uint32_t t607 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t604, t606);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l66 = t607;
                    {
                        void * t608 = gm_l0;
                        uint32_t t609 = gm_l66;
                        uint32_t t610 = gm_l65;
                        gm_tcc1rq4n1avb2 t611;
                        GM_ST(uint32_t, ((uint8_t *)&t611 + 0), t609);
                        GM_ST(uint32_t, ((uint8_t *)&t611 + 4), t610);
                        void * t612 = gm_l1;
                        gm_tl874t2atnlh3 t613 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t612) + 72));
                        gm_t8658kcqovtpe t614;
                        memset(&t614, 0, sizeof t614);
                        GM_ST(uint8_t, ((uint8_t *)&t614 + 0), ((uint8_t)17ULL));
                        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t614 + 16), t611);
                        gm_b0_1 t615 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t608, &t614, t613);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t616 = gm_l66;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t616);
                        goto gm_fdone;
                    }
                }
gm_lb56:;
                {
                    uint8_t t617 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t618 = (uint8_t)(t617 == ((uint8_t)28ULL));
                    if (!t618) {
                        goto gm_lb57;
                    }
                    uint32_t t619 = GM_LD(uint32_t, ((((uint8_t *)t109) + 8) + 8));
                    gm_l67 = t619;
                    void * t620 = gm_l0;
                    void * t621 = gm_l1;
                    gm_t88rcucg1b7uk t622 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t621));
                    uint32_t t623 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t620, t622);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l68 = t623;
                    {
                        void * t624 = gm_l0;
                        uint32_t t625 = gm_l68;
                        uint32_t t626 = gm_l67;
                        gm_tcc1rq4n1avb2 t627;
                        GM_ST(uint32_t, ((uint8_t *)&t627 + 0), t625);
                        GM_ST(uint32_t, ((uint8_t *)&t627 + 4), t626);
                        void * t628 = gm_l1;
                        gm_tl874t2atnlh3 t629 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t628) + 72));
                        gm_t8658kcqovtpe t630;
                        memset(&t630, 0, sizeof t630);
                        GM_ST(uint8_t, ((uint8_t *)&t630 + 0), ((uint8_t)18ULL));
                        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t630 + 16), t627);
                        gm_b0_1 t631 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t624, &t630, t629);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t632 = gm_l68;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t632);
                        goto gm_fdone;
                    }
                }
gm_lb57:;
            }
            {
                {
                    uint8_t t633 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t634 = (uint8_t)(t633 == ((uint8_t)29ULL));
                    if (!t634) {
                        goto gm_lb58;
                    }
                    gm_t9qkh0rsooc8d t635 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t109) + 8) + 8));
                    gm_l69 = t635;
                    void * t636 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l70 = t636;
                    {
                        void * t637 = gm_l0;
                        void * t638 = gm_l70;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l71, (void *)NULL, cx, NULL, t637, t638);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t639 = gm_l0;
                    void * t640 = gm_l1;
                    gm_t88rcucg1b7uk t641 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t640));
                    uint32_t t642 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t639, t641);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l72 = t642;
                    {
                        void * t643 = gm_l0;
                        uint32_t t644 = gm_l72;
                        gm_t9qkh0rsooc8d t645 = gm_l69;
                        gm_t7b7esi3n9r90 t646 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l71));
                        gm_tbto4k5jg9fve t647;
                        GM_ST(uint8_t, (uint8_t *)&t647 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t647 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t647 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t647 + 0), t644);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t647 + 4), t645);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t647 + 16), t646);
                        void * t648 = gm_l1;
                        gm_tl874t2atnlh3 t649 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t648) + 72));
                        gm_t8658kcqovtpe t650;
                        memset(&t650, 0, sizeof t650);
                        GM_ST(uint8_t, ((uint8_t *)&t650 + 0), ((uint8_t)4ULL));
                        GM_ST(gm_tbto4k5jg9fve, ((uint8_t *)&t650 + 16), t647);
                        gm_b0_1 t651 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t643, &t650, t649);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t652 = gm_l72;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t652);
                        goto gm_fdone;
                    }
                }
gm_lb58:;
                {
                    uint8_t t653 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t654 = (uint8_t)(t653 == ((uint8_t)30ULL));
                    if (!t654) {
                        goto gm_lb59;
                    }
                    gm_ts6oqppjh0ba3 t655 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t109) + 8) + 8));
                    gm_l73 = t655;
                    void * t656 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l74 = t656;
                    void * t657 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 16));
                    gm_l75 = t657;
                    {
                        void * t658 = gm_l0;
                        void * t659 = gm_l74;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l76, (void *)NULL, cx, NULL, t658, t659);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t660 = gm_l0;
                        void * t661 = gm_l75;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l77, (void *)NULL, cx, NULL, t660, t661);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t662 = gm_l0;
                    void * t663 = gm_l1;
                    gm_t88rcucg1b7uk t664 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t663));
                    uint32_t t665 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t662, t664);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l78 = t665;
                    {
                        void * t666 = gm_l0;
                        uint32_t t667 = gm_l78;
                        gm_ts6oqppjh0ba3 t668 = gm_l73;
                        gm_t7b7esi3n9r90 t669 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l76));
                        gm_t7b7esi3n9r90 t670 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l77));
                        gm_t1ctgp8j1v2as t671;
                        GM_ST(uint16_t, (uint8_t *)&t671 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t671 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t671 + 0), t667);
                        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t671 + 4), t668);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t671 + 16), t669);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t671 + 64), t670);
                        void * t672 = gm_l1;
                        gm_tl874t2atnlh3 t673 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t672) + 72));
                        gm_t8658kcqovtpe t674;
                        memset(&t674, 0, sizeof t674);
                        GM_ST(uint8_t, ((uint8_t *)&t674 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_t1ctgp8j1v2as, ((uint8_t *)&t674 + 16), t671);
                        gm_b0_1 t675 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t666, &t674, t673);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t676 = gm_l78;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t676);
                        goto gm_fdone;
                    }
                }
gm_lb59:;
                {
                    uint8_t t677 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t678 = (uint8_t)(t677 == ((uint8_t)43ULL));
                    if (!t678) {
                        goto gm_lb60;
                    }
                    void * t679 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l79 = t679;
                    void * t680 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l80 = t680;
                    uint8_t t681 = GM_LD(uint8_t, (((((uint8_t *)t109) + 8) + 8) + 16));
                    gm_l81 = t681;
                    {
                        void * t682 = gm_l0;
                        void * t683 = gm_l79;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l82, (void *)NULL, cx, NULL, t682, t683);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t684 = gm_l0;
                        void * t685 = gm_l80;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l83, (void *)NULL, cx, NULL, t684, t685);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t686 = gm_l0;
                    void * t687 = gm_l1;
                    gm_t88rcucg1b7uk t688 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t687));
                    uint32_t t689 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t686, t688);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l84 = t689;
                    {
                        void * t690 = gm_l0;
                        uint32_t t691 = gm_l84;
                        uint8_t t692 = gm_l81;
                        gm_t7b7esi3n9r90 t693 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l82));
                        gm_t7b7esi3n9r90 t694 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l83));
                        gm_tr6ll1dg9imrl t695;
                        GM_ST(uint8_t, (uint8_t *)&t695 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t695 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t695 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t695 + 0), t691);
                        GM_ST(uint8_t, ((uint8_t *)&t695 + 4), t692);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t695 + 16), t693);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t695 + 64), t694);
                        void * t696 = gm_l1;
                        gm_tl874t2atnlh3 t697 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t696) + 72));
                        gm_t8658kcqovtpe t698;
                        memset(&t698, 0, sizeof t698);
                        GM_ST(uint8_t, ((uint8_t *)&t698 + 0), ((uint8_t)5ULL));
                        GM_ST(gm_tr6ll1dg9imrl, ((uint8_t *)&t698 + 16), t695);
                        gm_b0_1 t699 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t690, &t698, t697);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t700 = gm_l84;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t700);
                        goto gm_fdone;
                    }
                }
gm_lb60:;
            }
            {
                {
                    uint8_t t701 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t702 = (uint8_t)(t701 == ((uint8_t)31ULL));
                    if (!t702) {
                        goto gm_lb61;
                    }
                    uint8_t t703 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 8));
                    gm_l85 = t703;
                    void * t704 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l86 = t704;
                    void * t705 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 16));
                    gm_l87 = t705;
                    void * t706 = gm_l0;
                    void * t707 = gm_l1;
                    uint8_t t708 = gm_l85;
                    void * t709 = gm_l86;
                    void * t710 = gm_l87;
                    gm_f_logic_9o6bp90_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t706, t707, t708, t709, t710);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb61:;
                {
                    uint8_t t711 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t712 = (uint8_t)(t711 == ((uint8_t)32ULL));
                    if (!t712) {
                        goto gm_lb62;
                    }
                    gm_tmn7n0n9raou5 t713 = GM_LD(gm_tmn7n0n9raou5, ((((uint8_t *)t109) + 8) + 8));
                    gm_l88 = t713;
                    void * t714 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l89 = t714;
                    gm_tmn7n0n9raou5 t715 = gm_l88;
                    uint8_t t716 = GM_LD(uint8_t, (((uint8_t *)&t715) + 0));
                    uint8_t t717 = (uint8_t)((t716 == ((uint8_t)14ULL)));
                    gm_tmn7n0n9raou5 t718;
                    GM_ST(uint8_t, (uint8_t *)&t718 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t718 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t718 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t718 + 0), ((uint8_t)14ULL));
                    if (t717) {
                        void * t719 = gm_l0;
                        void * t720 = gm_l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t719, t720);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t721 = gm_l0;
                        void * t722 = gm_l89;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l90, (void *)NULL, cx, NULL, t721, t722);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_tmn7n0n9raou5 t723 = gm_l88;
                    uint8_t t724 = GM_LD(uint8_t, (((uint8_t *)&t723) + 0));
                    uint8_t t725 = (uint8_t)((t724 == ((uint8_t)7ULL)));
                    gm_tmn7n0n9raou5 t726;
                    GM_ST(uint8_t, (uint8_t *)&t726 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t726 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t726 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t726 + 0), ((uint8_t)7ULL));
                    if (t725) {
                        void * t727 = gm_l1;
                        gm_t88rcucg1b7uk t728 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t727));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t728));
                        goto gm_fdone;
                    }
                    void * t729 = gm_l0;
                    void * t730 = gm_l1;
                    gm_t88rcucg1b7uk t731 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t730));
                    uint32_t t732 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t729, t731);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l91 = t732;
                    {
                        void * t733 = gm_l0;
                        uint32_t t734 = gm_l91;
                        gm_tmn7n0n9raou5 t735 = gm_l88;
                        gm_t7b7esi3n9r90 t736 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l90));
                        gm_t5hdm76ui2uro t737;
                        GM_ST(uint32_t, (uint8_t *)&t737 + 12, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t737 + 0), t734);
                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t737 + 4), t735);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t737 + 16), t736);
                        void * t738 = gm_l1;
                        gm_tl874t2atnlh3 t739 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t738) + 72));
                        gm_t8658kcqovtpe t740;
                        memset(&t740, 0, sizeof t740);
                        GM_ST(uint8_t, ((uint8_t *)&t740 + 0), ((uint8_t)6ULL));
                        GM_ST(gm_t5hdm76ui2uro, ((uint8_t *)&t740 + 16), t737);
                        gm_b0_1 t741 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t733, &t740, t739);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t742 = gm_l91;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t742);
                        goto gm_fdone;
                    }
                }
gm_lb62:;
                {
                    uint8_t t743 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t744 = (uint8_t)(t743 == ((uint8_t)33ULL));
                    if (!t744) {
                        goto gm_lb63;
                    }
                    gm_t8588ma2cr9d7 t745 = GM_LD(gm_t8588ma2cr9d7, ((((uint8_t *)t109) + 8) + 8));
                    gm_l92 = t745;
                    gm_b16_8 t746 = GM_LD(gm_b16_8, (((((uint8_t *)t109) + 8) + 8) + 16));
                    gm_l93 = t746;
                    {
                        {
                            uint8_t t747 = GM_LD(uint8_t, (((uint8_t *)&gm_l92) + 0));
                            uint8_t t748 = (uint8_t)(t747 == ((uint8_t)65ULL));
                            if (!t748) {
                                goto gm_lb65;
                            }
                            void * t749 = gm_l0;
                            void * t750 = gm_l1;
                            gm_b16_8 t751 = gm_l93;
                            gm_b0_1 t752 = gm_f_assert__nol4kp3_sso7d0d((void *)NULL, cx, NULL, t749, t750, t751);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t753 = gm_l1;
                            gm_t88rcucg1b7uk t754 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t753));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t754));
                            goto gm_fdone;
                        }
gm_lb65:;
                        {
                            uint8_t t755 = GM_LD(uint8_t, (((uint8_t *)&gm_l92) + 0));
                            uint8_t t756 = (uint8_t)(t755 == ((uint8_t)85ULL));
                            if (!t756) {
                                goto gm_lb66;
                            }
                            void * t757 = gm_l1;
                            gm_t88rcucg1b7uk t758 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t757));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t758));
                            goto gm_fdone;
                        }
gm_lb66:;
                        {
                            {
                                {
                                    uint8_t t759 = GM_LD(uint8_t, (((uint8_t *)&gm_l92) + 0));
                                    uint8_t t760 = (uint8_t)(t759 == ((uint8_t)37ULL));
                                    if (!t760) {
                                        goto gm_lb69;
                                    }
                                    goto gm_lb68;
                                }
gm_lb69:;
                                {
                                    uint8_t t761 = GM_LD(uint8_t, (((uint8_t *)&gm_l92) + 0));
                                    uint8_t t762 = (uint8_t)(t761 == ((uint8_t)38ULL));
                                    if (!t762) {
                                        goto gm_lb70;
                                    }
                                    goto gm_lb68;
                                }
gm_lb70:;
                                {
                                    uint8_t t763 = GM_LD(uint8_t, (((uint8_t *)&gm_l92) + 0));
                                    uint8_t t764 = (uint8_t)(t763 == ((uint8_t)39ULL));
                                    if (!t764) {
                                        goto gm_lb71;
                                    }
                                    goto gm_lb68;
                                }
gm_lb71:;
                                {
                                    uint8_t t765 = GM_LD(uint8_t, (((uint8_t *)&gm_l92) + 0));
                                    uint8_t t766 = (uint8_t)(t765 == ((uint8_t)40ULL));
                                    if (!t766) {
                                        goto gm_lb72;
                                    }
                                    goto gm_lb68;
                                }
gm_lb72:;
                                goto gm_lb67;
                            }
gm_lb68:;
                            void * t767 = gm_l0;
                            void * t768 = gm_l1;
                            gm_t8588ma2cr9d7 t769 = gm_l92;
                            gm_b16_8 t770 = gm_l93;
                            gm_f_get_d0bmskj_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t767, t768, t769, t770);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
gm_lb67:;
                        {
                            goto gm_lb64;
                        }
gm_lb73:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 365, 13);
                    }
gm_lb64:;
                    void * t771 = gm_l0;
                    gm_b16_8 t772 = gm_l93;
                    gm_b16_8 t773 = gm_f_exprs_r7m130e_sso7d0d((void *)NULL, cx, NULL, t771, t772);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l94 = t773;
                    {
                        void * t774 = gm_l2;
                        void * t775 = gm_l1;
                        gm_t88rcucg1b7uk t776 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t775));
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l158, (void *)NULL, cx, NULL, t774, t776);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t777 = GM_LD(uint64_t, ((uint8_t *)&gm_l158));
                    uint8_t t778 = ((t777 == ((uint64_t)0ULL)));
                    if (t778) {
                        gm_l157 = ((uint8_t)1);
                    } else {
                        void * t779 = gm_l0;
                        void * t780 = gm_l1;
                        uint8_t t781 = gm_f_diverges_p3okmol(t779, t780);
                        gm_l157 = t781;
                    }
                    uint8_t t782 = gm_l157;
                    if (t782) {
                        {
                            void * t783 = gm_l0;
                            gm_t9805qtonbsag t784;
                            memset(&t784, 0, sizeof t784);
                            gm_t8588ma2cr9d7 t785 = gm_l92;
                            gm_b16_8 t786 = gm_l94;
                            gm_te4bkgqfi01mk t787;
                            GM_ST(uint32_t, (uint8_t *)&t787 + 20, 0);
                            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t787 + 0), t784);
                            GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t787 + 8), t785);
                            GM_ST(gm_b16_8, ((uint8_t *)&t787 + 24), t786);
                            void * t788 = gm_l1;
                            gm_tl874t2atnlh3 t789 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t788) + 72));
                            gm_t8658kcqovtpe t790;
                            memset(&t790, 0, sizeof t790);
                            GM_ST(uint8_t, ((uint8_t *)&t790 + 0), ((uint8_t)7ULL));
                            GM_ST(gm_te4bkgqfi01mk, ((uint8_t *)&t790 + 16), t787);
                            gm_b0_1 t791 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t783, &t790, t789);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t792 = gm_l1;
                            gm_t88rcucg1b7uk t793 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t792));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t793));
                            goto gm_fdone;
                        }
                    }
                    void * t794 = gm_l0;
                    void * t795 = gm_l1;
                    gm_t88rcucg1b7uk t796 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t795));
                    uint32_t t797 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t794, t796);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l95 = t797;
                    {
                        void * t798 = gm_l0;
                        uint32_t t799 = gm_l95;
                        gm_t9805qtonbsag t800;
                        GM_ST(uint8_t, (uint8_t *)&t800 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t800 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t800), t799);
                        ((uint8_t *)&t800)[4] = 1;
                        gm_t8588ma2cr9d7 t801 = gm_l92;
                        gm_b16_8 t802 = gm_l94;
                        gm_te4bkgqfi01mk t803;
                        GM_ST(uint32_t, (uint8_t *)&t803 + 20, 0);
                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t803 + 0), t800);
                        GM_ST(gm_t8588ma2cr9d7, ((uint8_t *)&t803 + 8), t801);
                        GM_ST(gm_b16_8, ((uint8_t *)&t803 + 24), t802);
                        void * t804 = gm_l1;
                        gm_tl874t2atnlh3 t805 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t804) + 72));
                        gm_t8658kcqovtpe t806;
                        memset(&t806, 0, sizeof t806);
                        GM_ST(uint8_t, ((uint8_t *)&t806 + 0), ((uint8_t)7ULL));
                        GM_ST(gm_te4bkgqfi01mk, ((uint8_t *)&t806 + 16), t803);
                        gm_b0_1 t807 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t798, &t806, t805);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t808 = gm_l95;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t808);
                        goto gm_fdone;
                    }
                }
gm_lb63:;
            }
            {
                {
                    uint8_t t809 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t810 = (uint8_t)(t809 == ((uint8_t)34ULL));
                    if (!t810) {
                        goto gm_lb74;
                    }
                    {
                        memmove(((uint8_t *)&F.l96), ((((uint8_t *)t109) + 8) + 8), 40);
                    }
                    gm_b16_8 t811 = GM_LD(gm_b16_8, (((((uint8_t *)t109) + 8) + 8) + 40));
                    gm_l97 = t811;
                    {
                        {
                            uint8_t t812 = GM_LD(uint8_t, (((uint8_t *)&F.l96) + 0));
                            uint8_t t813 = (uint8_t)(t812 == ((uint8_t)0ULL));
                            if (!t813) {
                                goto gm_lb76;
                            }
                            uint32_t t814 = GM_LD(uint32_t, (((uint8_t *)&F.l96) + 8));
                            gm_l98 = t814;
                            uint32_t t815 = gm_l98;
                            memset(&F.l102, 0, sizeof F.l102);
                            GM_ST(uint8_t, ((uint8_t *)&F.l102 + 0), ((uint8_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&F.l102 + 16), t815);
                            goto gm_lb75;
                        }
gm_lb76:;
                        {
                            uint8_t t816 = GM_LD(uint8_t, (((uint8_t *)&F.l96) + 0));
                            uint8_t t817 = (uint8_t)(t816 == ((uint8_t)1ULL));
                            if (!t817) {
                                goto gm_lb77;
                            }
                            {
                                memmove(((uint8_t *)&gm_l99), (((uint8_t *)&F.l96) + 8), 24);
                            }
                            uint32_t t818 = GM_LD(uint32_t, ((((uint8_t *)&F.l96) + 8) + 24));
                            gm_l100 = t818;
                            {
                                uint32_t t819 = gm_l100;
                                gm_tiilmfd16v3fc t820 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l99));
                                gm_t419mo45g7j0a t821;
                                GM_ST(uint32_t, (uint8_t *)&t821 + 28, 0);
                                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t821 + 0), t820);
                                GM_ST(uint32_t, ((uint8_t *)&t821 + 24), t819);
                                GM_ST(uint8_t, (uint8_t *)&F.l102 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l102 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l102 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l102 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l102 + 48, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l102 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l102 + 0), ((uint8_t)2ULL));
                                GM_ST(gm_t419mo45g7j0a, ((uint8_t *)&F.l102 + 16), t821);
                            }
                            goto gm_lb75;
                        }
gm_lb77:;
                        {
                            uint8_t t822 = GM_LD(uint8_t, (((uint8_t *)&F.l96) + 0));
                            uint8_t t823 = (uint8_t)(t822 == ((uint8_t)2ULL));
                            if (!t823) {
                                goto gm_lb78;
                            }
                            void * t824 = GM_LD(void *, (((uint8_t *)&F.l96) + 8));
                            gm_l101 = t824;
                            {
                                void * t825 = gm_l0;
                                void * t826 = gm_l101;
                                gm_t7b7esi3n9r90 t827;
                                gm_f_expr_tp86bm9_sso7d0d((void *)&t827, (void *)NULL, cx, NULL, t825, t826);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l102 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l102 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l102 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l102 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l102 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l102 + 16), t827);
                            }
                            goto gm_lb75;
                        }
gm_lb78:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 384, 25);
                    }
gm_lb75:;
                    void * t828 = gm_l0;
                    gm_b16_8 t829 = gm_l97;
                    gm_b16_8 t830 = gm_f_exprs_r7m130e_sso7d0d((void *)NULL, cx, NULL, t828, t829);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l103 = t830;
                    {
                        void * t831 = gm_l2;
                        void * t832 = gm_l1;
                        gm_t88rcucg1b7uk t833 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t832));
                        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l160, (void *)NULL, cx, NULL, t831, t833);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t834 = GM_LD(uint64_t, ((uint8_t *)&gm_l160));
                    uint8_t t835 = ((t834 == ((uint64_t)0ULL)));
                    if (t835) {
                        gm_l159 = ((uint8_t)1);
                    } else {
                        void * t836 = gm_l0;
                        void * t837 = gm_l1;
                        uint8_t t838 = gm_f_diverges_p3okmol(t836, t837);
                        gm_l159 = t838;
                    }
                    uint8_t t839 = gm_l159;
                    if (t839) {
                        {
                            void * t840 = gm_l0;
                            gm_t9805qtonbsag t841;
                            memset(&t841, 0, sizeof t841);
                            gm_b16_8 t842 = gm_l103;
                            gm_tllthq21h2f0k t843 = GM_LD(gm_tllthq21h2f0k, ((uint8_t *)&F.l102));
                            gm_t116nudii5c54 t844;
                            GM_ST(uint64_t, (uint8_t *)&t844 + 8, 0);
                            GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t844 + 0), t841);
                            GM_ST(gm_tllthq21h2f0k, ((uint8_t *)&t844 + 16), t843);
                            GM_ST(gm_b16_8, ((uint8_t *)&t844 + 80), t842);
                            void * t845 = gm_l1;
                            gm_tl874t2atnlh3 t846 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t845) + 72));
                            gm_t8658kcqovtpe t847;
                            memset(&t847, 0, sizeof t847);
                            GM_ST(uint8_t, ((uint8_t *)&t847 + 0), ((uint8_t)8ULL));
                            GM_ST(gm_t116nudii5c54, ((uint8_t *)&t847 + 16), t844);
                            gm_b0_1 t848 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t840, &t847, t846);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t849 = gm_l0;
                        void * t850 = gm_l1;
                        uint8_t t851 = gm_f_diverges_p3okmol(t849, t850);
                        if (t851) {
                            void * t852 = gm_l0;
                            void * t853 = gm_l1;
                            gm_tl874t2atnlh3 t854 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t853) + 72));
                            gm_t8658kcqovtpe t855;
                            memset(&t855, 0, sizeof t855);
                            GM_ST(uint8_t, ((uint8_t *)&t855 + 0), ((uint8_t)43ULL));
                            gm_b0_1 t856 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t852, &t855, t854);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t857 = gm_l1;
                            gm_t88rcucg1b7uk t858 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t857));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t858));
                            goto gm_fdone;
                        }
                    }
                    void * t859 = gm_l0;
                    void * t860 = gm_l1;
                    gm_t88rcucg1b7uk t861 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t860));
                    uint32_t t862 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t859, t861);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l104 = t862;
                    {
                        void * t863 = gm_l0;
                        uint32_t t864 = gm_l104;
                        gm_t9805qtonbsag t865;
                        GM_ST(uint8_t, (uint8_t *)&t865 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t865 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t865), t864);
                        ((uint8_t *)&t865)[4] = 1;
                        gm_b16_8 t866 = gm_l103;
                        gm_tllthq21h2f0k t867 = GM_LD(gm_tllthq21h2f0k, ((uint8_t *)&F.l102));
                        gm_t116nudii5c54 t868;
                        GM_ST(uint64_t, (uint8_t *)&t868 + 8, 0);
                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t868 + 0), t865);
                        GM_ST(gm_tllthq21h2f0k, ((uint8_t *)&t868 + 16), t867);
                        GM_ST(gm_b16_8, ((uint8_t *)&t868 + 80), t866);
                        void * t869 = gm_l1;
                        gm_tl874t2atnlh3 t870 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t869) + 72));
                        gm_t8658kcqovtpe t871;
                        memset(&t871, 0, sizeof t871);
                        GM_ST(uint8_t, ((uint8_t *)&t871 + 0), ((uint8_t)8ULL));
                        GM_ST(gm_t116nudii5c54, ((uint8_t *)&t871 + 16), t868);
                        gm_b0_1 t872 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t863, &t871, t870);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t873 = gm_l104;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t873);
                        goto gm_fdone;
                    }
                }
gm_lb74:;
            }
            {
                {
                    {
                        {
                            uint8_t t874 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t875 = (uint8_t)(t874 == ((uint8_t)35ULL));
                            if (!t875) {
                                goto gm_lb81;
                            }
                            gm_b16_8 t876 = GM_LD(gm_b16_8, ((((uint8_t *)t109) + 8) + 8));
                            gm_l105 = t876;
                            goto gm_lb80;
                        }
gm_lb81:;
                        {
                            uint8_t t877 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                            uint8_t t878 = (uint8_t)(t877 == ((uint8_t)36ULL));
                            if (!t878) {
                                goto gm_lb82;
                            }
                            gm_b16_8 t879 = GM_LD(gm_b16_8, ((((uint8_t *)t109) + 8) + 8));
                            gm_l105 = t879;
                            goto gm_lb80;
                        }
gm_lb82:;
                        goto gm_lb79;
                    }
gm_lb80:;
                    void * t880 = gm_l0;
                    gm_b16_8 t881 = gm_l105;
                    gm_b16_8 t882 = gm_f_exprs_r7m130e_sso7d0d((void *)NULL, cx, NULL, t880, t881);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l107 = t882;
                    void * t883 = gm_l0;
                    void * t884 = gm_l1;
                    gm_t88rcucg1b7uk t885 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t884));
                    uint32_t t886 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t883, t885);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l108 = t886;
                    {
                        void * t887 = gm_l0;
                        uint32_t t888 = gm_l108;
                        gm_b16_8 t889 = gm_l107;
                        gm_tiilmfd16v3fc t890;
                        GM_ST(uint32_t, (uint8_t *)&t890 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t890 + 0), t888);
                        GM_ST(gm_b16_8, ((uint8_t *)&t890 + 8), t889);
                        void * t891 = gm_l1;
                        gm_tl874t2atnlh3 t892 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t891) + 72));
                        gm_t8658kcqovtpe t893;
                        memset(&t893, 0, sizeof t893);
                        GM_ST(uint8_t, ((uint8_t *)&t893 + 0), ((uint8_t)9ULL));
                        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t893 + 16), t890);
                        gm_b0_1 t894 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t887, &t893, t892);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t895 = gm_l108;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t895);
                        goto gm_fdone;
                    }
                }
gm_lb79:;
                {
                    uint8_t t896 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t897 = (uint8_t)(t896 == ((uint8_t)38ULL));
                    if (!t897) {
                        goto gm_lb83;
                    }
                    gm_ttggq7ng4kp3p t898 = GM_LD(gm_ttggq7ng4kp3p, ((((uint8_t *)t109) + 8) + 8));
                    gm_l109 = t898;
                    {
                        memset(&F.l110, 0, sizeof F.l110);
                    }
                    {
                        {
                            uint8_t t899 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l109) + 8)) != 0);
                            if (!t899) {
                                goto gm_lb85;
                            }
                            void * t900 = GM_LD(void *, (((uint8_t *)&gm_l109) + 8));
                            gm_l111 = t900;
                            {
                                void * t901 = gm_l0;
                                void * t902 = gm_l111;
                                gm_t7b7esi3n9r90 t903;
                                gm_f_expr_tp86bm9_sso7d0d((void *)&t903, (void *)NULL, cx, NULL, t901, t902);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&F.l110 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l110 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l110 + 52, 0);
                                GM_ST(uint64_t, (uint8_t *)&F.l110 + 56, 0);
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l110), t903);
                                ((uint8_t *)&F.l110)[48] = 1;
                            }
                            goto gm_lb84;
                        }
gm_lb85:;
                    }
gm_lb84:;
                    void * t904 = gm_l0;
                    void * t905 = gm_l1;
                    gm_t88rcucg1b7uk t906 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t905));
                    uint32_t t907 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t904, t906);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l112 = t907;
                    {
                        void * t908 = gm_l0;
                        uint32_t t909 = gm_l112;
                        uint32_t t910 = GM_LD(uint32_t, ((uint8_t *)&gm_l109));
                        gm_tf8kfhcnval78 t911 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l110));
                        gm_tvv8lnu6a3ppj t912;
                        GM_ST(uint64_t, (uint8_t *)&t912 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t912 + 0), t909);
                        GM_ST(uint32_t, ((uint8_t *)&t912 + 4), t910);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t912 + 16), t911);
                        void * t913 = gm_l1;
                        gm_tl874t2atnlh3 t914 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t913) + 72));
                        gm_t8658kcqovtpe t915;
                        memset(&t915, 0, sizeof t915);
                        GM_ST(uint8_t, ((uint8_t *)&t915 + 0), ((uint8_t)14ULL));
                        GM_ST(gm_tvv8lnu6a3ppj, ((uint8_t *)&t915 + 16), t912);
                        gm_b0_1 t916 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t908, &t915, t914);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t917 = gm_l112;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t917);
                        goto gm_fdone;
                    }
                }
gm_lb83:;
            }
            {
                {
                    uint8_t t918 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t919 = (uint8_t)(t918 == ((uint8_t)39ULL));
                    if (!t919) {
                        goto gm_lb86;
                    }
                    void * t920 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l113 = t920;
                    {
                        void * t921 = gm_l0;
                        void * t922 = gm_l113;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l114, (void *)NULL, cx, NULL, t921, t922);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t923 = gm_l0;
                    void * t924 = gm_l1;
                    gm_t88rcucg1b7uk t925 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t924));
                    uint32_t t926 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t923, t925);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l115 = t926;
                    {
                        void * t927 = gm_l0;
                        uint32_t t928 = gm_l115;
                        gm_t7b7esi3n9r90 t929 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l114));
                        gm_tf8kfhcnval78 t930;
                        GM_ST(uint8_t, (uint8_t *)&t930 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t930 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t930 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t930 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t930), t929);
                        ((uint8_t *)&t930)[48] = 1;
                        gm_t9qkh0rsooc8d t931;
                        GM_ST(uint8_t, ((uint8_t *)&t931 + 0), ((uint8_t)3ULL));
                        gm_tg85uffmq8b38 t932;
                        GM_ST(uint8_t, (uint8_t *)&t932 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t932 + 6, 0);
                        GM_ST(uint64_t, (uint8_t *)&t932 + 8, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t932 + 0), t928);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t932 + 4), t931);
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t932 + 16), t930);
                        void * t933 = gm_l1;
                        gm_tl874t2atnlh3 t934 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t933) + 72));
                        gm_t8658kcqovtpe t935;
                        memset(&t935, 0, sizeof t935);
                        GM_ST(uint8_t, ((uint8_t *)&t935 + 0), ((uint8_t)15ULL));
                        GM_ST(gm_tg85uffmq8b38, ((uint8_t *)&t935 + 16), t932);
                        gm_b0_1 t936 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t927, &t935, t934);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        uint32_t t937 = gm_l115;
                        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
                        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
                        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t937);
                        goto gm_fdone;
                    }
                }
gm_lb86:;
                {
                    uint8_t t938 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t939 = (uint8_t)(t938 == ((uint8_t)46ULL));
                    if (!t939) {
                        goto gm_lb87;
                    }
                    void * t940 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l116 = t940;
                    void * t941 = gm_l0;
                    void * t942 = gm_l116;
                    void * t943 = gm_l1;
                    gm_t88rcucg1b7uk t944 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t943));
                    gm_f_block_iujbbjb_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t941, t942, t944);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb87:;
                {
                    uint8_t t945 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t946 = (uint8_t)(t945 == ((uint8_t)47ULL));
                    if (!t946) {
                        goto gm_lb88;
                    }
                    {
                        memmove(((uint8_t *)&gm_l117), ((((uint8_t *)t109) + 8) + 8), 32);
                    }
                    {
                        void * t947 = gm_l0;
                        void * t948 = gm_l1;
                        gm_trl2khmuphncd t949 = GM_LD(gm_trl2khmuphncd, ((uint8_t *)&gm_l117));
                        gm_f_if_expr_bsdi44h_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t947, t948, &t949);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb88:;
                {
                    uint8_t t950 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t951 = (uint8_t)(t950 == ((uint8_t)48ULL));
                    if (!t951) {
                        goto gm_lb89;
                    }
                    {
                        memmove(((uint8_t *)&F.l118), ((((uint8_t *)t109) + 8) + 8), 40);
                    }
                    {
                        void * t952 = gm_l0;
                        void * t953 = gm_l1;
                        gm_t710lsrq1m8gk t954 = GM_LD(gm_t710lsrq1m8gk, ((uint8_t *)&F.l118));
                        gm_f_loop_expr_k6v92f2_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t952, t953, &t954);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb89:;
                {
                    uint8_t t955 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t956 = (uint8_t)(t955 == ((uint8_t)49ULL));
                    if (!t956) {
                        goto gm_lb90;
                    }
                    {
                        memmove(((uint8_t *)&gm_l119), ((((uint8_t *)t109) + 8) + 8), 24);
                    }
                    {
                        void * t957 = gm_l0;
                        gm_te9hrk0u35rev t958 = GM_LD(gm_te9hrk0u35rev, ((uint8_t *)&gm_l119));
                        gm_f_local_target_vvq8lnf((void *)&gm_l161, t957, t958);
                    }
                    uint8_t t959 = (uint8_t)((((uint8_t *)&gm_l161))[20] != 0);
                    if (t959) {
                        memmove(((uint8_t *)&gm_l123), ((uint8_t *)&gm_l161), 20);
                    } else {
                        {
                            memset(&F.l120, 0, sizeof F.l120);
                        }
                        {
                            {
                                uint8_t t960 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l119) + 16)) != 0);
                                if (!t960) {
                                    goto gm_lb92;
                                }
                                void * t961 = GM_LD(void *, (((uint8_t *)&gm_l119) + 16));
                                gm_l121 = t961;
                                void * t962 = gm_l0;
                                void * t963 = gm_l121;
                                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l122, (void *)NULL, cx, NULL, t962, t963);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        {
                                            void * t964 = gm_l2;
                                            void * t965 = gm_l121;
                                            gm_t88rcucg1b7uk t966 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t965));
                                            gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l162, (void *)NULL, cx, NULL, t964, t966);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint64_t t967 = GM_LD(uint64_t, ((uint8_t *)&gm_l162));
                                        uint8_t t968 = (t967 > ((uint64_t)0ULL));
                                        if (!t968) {
                                            goto gm_lb94;
                                        }
                                        void * t969 = gm_l0;
                                        void * t970 = gm_l121;
                                        uint8_t t971 = gm_f_diverges_p3okmol(t969, t970);
                                        uint8_t t972 = (uint8_t)!t971;
                                        if (!t972) {
                                            goto gm_lb94;
                                        }
                                        {
                                            gm_t7b7esi3n9r90 t973 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l122));
                                            GM_ST(uint8_t, (uint8_t *)&F.l120 + 49, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.l120 + 50, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.l120 + 52, 0);
                                            GM_ST(uint64_t, (uint8_t *)&F.l120 + 56, 0);
                                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l120), t973);
                                            ((uint8_t *)&F.l120)[48] = 1;
                                        }
                                        goto gm_lb93;
                                    }
gm_lb94:;
                                }
gm_lb93:;
                                goto gm_lb91;
                            }
gm_lb92:;
                        }
gm_lb91:;
                        {
                            void * t974 = gm_l0;
                            gm_te9hrk0u35rev t975 = GM_LD(gm_te9hrk0u35rev, ((uint8_t *)&gm_l119));
                            gm_t7pnmbsgd9mnq t976;
                            GM_ST(uint8_t, (uint8_t *)&t976 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t976 + 2, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t976 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_te9hrk0u35rev, ((uint8_t *)&t976 + 4), t975);
                            gm_tf8kfhcnval78 t977 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l120));
                            gm_t7dcjsiqi95h3 t978;
                            GM_ST(gm_t7pnmbsgd9mnq, ((uint8_t *)&t978 + 0), t976);
                            GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t978 + 16), t977);
                            void * t979 = gm_l1;
                            gm_tl874t2atnlh3 t980 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t979) + 72));
                            gm_t8658kcqovtpe t981;
                            memset(&t981, 0, sizeof t981);
                            GM_ST(uint8_t, ((uint8_t *)&t981 + 0), ((uint8_t)39ULL));
                            GM_ST(gm_t7dcjsiqi95h3, ((uint8_t *)&t981 + 16), t978);
                            gm_b0_1 t982 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t974, &t981, t980);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t983 = gm_l1;
                            gm_t88rcucg1b7uk t984 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t983));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t984));
                            goto gm_fdone;
                        }
                    }
                    {
                        memmove(((uint8_t *)&gm_l123), ((uint8_t *)&gm_l123), 20);
                    }
                    uint32_t t985 = GM_LD(uint32_t, ((uint8_t *)&gm_l123));
                    gm_l124 = t985;
                    {
                        {
                            uint8_t t986 = (uint8_t)(GM_LD(void *, (((uint8_t *)&gm_l119) + 16)) != 0);
                            if (!t986) {
                                goto gm_lb96;
                            }
                            void * t987 = GM_LD(void *, (((uint8_t *)&gm_l119) + 16));
                            gm_l125 = t987;
                            void * t988 = gm_l0;
                            void * t989 = gm_l125;
                            gm_f_expr_tp86bm9_sso7d0d((void *)&F.l126, (void *)NULL, cx, NULL, t988, t989);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                {
                                    void * t990 = gm_l0;
                                    uint32_t t991 = gm_l124;
                                    gm_t9805qtonbsag t992 = gm_f_result_of_9m0s9vd(t990, t991);
                                    gm_l163 = t992;
                                    uint8_t t993 = (uint8_t)((((uint8_t *)&gm_l163))[4] != 0);
                                    if (!t993) {
                                        goto gm_lb98;
                                    }
                                    uint32_t t994 = GM_LD(uint32_t, ((uint8_t *)&gm_l163));
                                    gm_l127 = t994;
                                    {
                                        void * t995 = gm_l0;
                                        uint32_t t996 = gm_l127;
                                        gm_tlg23kb3oj23s t997;
                                        gm_f_local_place_qnf3mb2((void *)&t997, t996);
                                        gm_t7b7esi3n9r90 t998 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l126));
                                        gm_t6fp3q71vjrmk t999;
                                        GM_ST(uint64_t, (uint8_t *)&t999 + 56, 0);
                                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t999 + 0), t997);
                                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t999 + 64), t998);
                                        void * t1000 = gm_l1;
                                        gm_tl874t2atnlh3 t1001 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1000) + 72));
                                        gm_t8658kcqovtpe t1002;
                                        memset(&t1002, 0, sizeof t1002);
                                        GM_ST(uint8_t, ((uint8_t *)&t1002 + 0), ((uint8_t)25ULL));
                                        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t1002 + 16), t999);
                                        gm_b0_1 t1003 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t995, &t1002, t1001);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb97;
                                }
gm_lb98:;
                            }
gm_lb97:;
                            goto gm_lb95;
                        }
gm_lb96:;
                    }
gm_lb95:;
                    {
                        void * t1004 = gm_l0;
                        uint32_t t1005 = GM_LD(uint32_t, (((uint8_t *)&gm_l123) + 4));
                        void * t1006 = gm_l1;
                        gm_tl874t2atnlh3 t1007 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1006) + 72));
                        gm_t8658kcqovtpe t1008;
                        memset(&t1008, 0, sizeof t1008);
                        GM_ST(uint8_t, ((uint8_t *)&t1008 + 0), ((uint8_t)30ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t1008 + 16), t1005);
                        gm_b0_1 t1009 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t1004, &t1008, t1007);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1010 = gm_l1;
                        gm_t88rcucg1b7uk t1011 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1010));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1011));
                        goto gm_fdone;
                    }
                }
gm_lb90:;
            }
            {
                {
                    uint8_t t1012 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t1013 = (uint8_t)(t1012 == ((uint8_t)50ULL));
                    if (!t1013) {
                        goto gm_lb99;
                    }
                    gm_te9hrk0u35rev t1014 = GM_LD(gm_te9hrk0u35rev, ((((uint8_t *)t109) + 8) + 8));
                    gm_l128 = t1014;
                    {
                        void * t1015 = gm_l0;
                        gm_te9hrk0u35rev t1016 = gm_l128;
                        gm_f_local_target_vvq8lnf((void *)&gm_l164, t1015, t1016);
                    }
                    uint8_t t1017 = (uint8_t)((((uint8_t *)&gm_l164))[20] != 0);
                    if (t1017) {
                        memmove(((uint8_t *)&gm_l129), ((uint8_t *)&gm_l164), 20);
                    } else {
                        {
                            void * t1018 = gm_l0;
                            gm_te9hrk0u35rev t1019 = gm_l128;
                            gm_tf8kfhcnval78 t1020;
                            memset(&t1020, 0, sizeof t1020);
                            gm_t7pnmbsgd9mnq t1021;
                            GM_ST(uint8_t, (uint8_t *)&t1021 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1021 + 2, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1021 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_te9hrk0u35rev, ((uint8_t *)&t1021 + 4), t1019);
                            gm_t7dcjsiqi95h3 t1022;
                            GM_ST(gm_t7pnmbsgd9mnq, ((uint8_t *)&t1022 + 0), t1021);
                            GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t1022 + 16), t1020);
                            void * t1023 = gm_l1;
                            gm_tl874t2atnlh3 t1024 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1023) + 72));
                            gm_t8658kcqovtpe t1025;
                            memset(&t1025, 0, sizeof t1025);
                            GM_ST(uint8_t, ((uint8_t *)&t1025 + 0), ((uint8_t)39ULL));
                            GM_ST(gm_t7dcjsiqi95h3, ((uint8_t *)&t1025 + 16), t1022);
                            gm_b0_1 t1026 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t1018, &t1025, t1024);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t1027 = gm_l1;
                            gm_t88rcucg1b7uk t1028 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1027));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1028));
                            goto gm_fdone;
                        }
                    }
                    {
                        void * t1029 = gm_l0;
                        uint32_t t1030 = GM_LD(uint32_t, (((uint8_t *)&gm_l129) + 8));
                        void * t1031 = gm_l1;
                        gm_tl874t2atnlh3 t1032 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1031) + 72));
                        gm_t8658kcqovtpe t1033;
                        memset(&t1033, 0, sizeof t1033);
                        GM_ST(uint8_t, ((uint8_t *)&t1033 + 0), ((uint8_t)30ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t1033 + 16), t1030);
                        gm_b0_1 t1034 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t1029, &t1033, t1032);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1035 = gm_l1;
                        gm_t88rcucg1b7uk t1036 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1035));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1036));
                        goto gm_fdone;
                    }
                }
gm_lb99:;
                {
                    uint8_t t1037 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t1038 = (uint8_t)(t1037 == ((uint8_t)51ULL));
                    if (!t1038) {
                        goto gm_lb100;
                    }
                    uint32_t t1039 = GM_LD(uint32_t, ((((uint8_t *)t109) + 8) + 8));
                    gm_l130 = t1039;
                    void * t1040 = GM_LD(void *, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l131 = t1040;
                    {
                        void * t1041 = gm_l0;
                        void * t1042 = gm_l131;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l132, (void *)NULL, cx, NULL, t1041, t1042);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint32_t t1043 = gm_l130;
                    uint8_t t1044 = (!(t1043 == ((uint32_t)0ULL)));
                    if (t1044) {
                        {
                            {
                                {
                                    void * t1045 = gm_l2;
                                    void * t1046 = gm_l131;
                                    gm_t88rcucg1b7uk t1047 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1046));
                                    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l165, (void *)NULL, cx, NULL, t1045, t1047);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint64_t t1048 = GM_LD(uint64_t, ((uint8_t *)&gm_l165));
                                uint8_t t1049 = (t1048 > ((uint64_t)0ULL));
                                if (!t1049) {
                                    goto gm_lb102;
                                }
                                void * t1050 = gm_l0;
                                void * t1051 = gm_l131;
                                uint8_t t1052 = gm_f_diverges_p3okmol(t1050, t1051);
                                uint8_t t1053 = (uint8_t)!t1052;
                                if (!t1053) {
                                    goto gm_lb102;
                                }
                                {
                                    gm_t7b7esi3n9r90 t1054 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l132));
                                    GM_ST(uint8_t, (uint8_t *)&F.l133 + 49, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.l133 + 50, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.l133 + 52, 0);
                                    GM_ST(uint64_t, (uint8_t *)&F.l133 + 56, 0);
                                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l133), t1054);
                                    ((uint8_t *)&F.l133)[48] = 1;
                                }
                                goto gm_lb101;
                            }
gm_lb102:;
                            memset(&F.l133, 0, sizeof F.l133);
                        }
gm_lb101:;
                        {
                            void * t1055 = gm_l0;
                            uint32_t t1056 = gm_l130;
                            gm_t7pnmbsgd9mnq t1057;
                            GM_ST(uint8_t, (uint8_t *)&t1057 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1057 + 2, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1057 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1057 + 0), ((uint8_t)2ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t1057 + 4), t1056);
                            gm_tf8kfhcnval78 t1058 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l133));
                            gm_t7dcjsiqi95h3 t1059;
                            GM_ST(gm_t7pnmbsgd9mnq, ((uint8_t *)&t1059 + 0), t1057);
                            GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t1059 + 16), t1058);
                            void * t1060 = gm_l1;
                            gm_tl874t2atnlh3 t1061 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1060) + 72));
                            gm_t8658kcqovtpe t1062;
                            memset(&t1062, 0, sizeof t1062);
                            GM_ST(uint8_t, ((uint8_t *)&t1062 + 0), ((uint8_t)39ULL));
                            GM_ST(gm_t7dcjsiqi95h3, ((uint8_t *)&t1062 + 16), t1059);
                            gm_b0_1 t1063 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t1055, &t1062, t1061);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t1064 = gm_l1;
                            gm_t88rcucg1b7uk t1065 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1064));
                            gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1065));
                            goto gm_fdone;
                        }
                    }
                    {
                        void * t1066 = gm_l0;
                        gm_t7b7esi3n9r90 t1067 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l132));
                        gm_tf8kfhcnval78 t1068;
                        GM_ST(uint8_t, (uint8_t *)&t1068 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t1068 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t1068 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t1068 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1068), t1067);
                        ((uint8_t *)&t1068)[48] = 1;
                        void * t1069 = gm_l1;
                        gm_tl874t2atnlh3 t1070 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1069) + 72));
                        gm_t8658kcqovtpe t1071;
                        memset(&t1071, 0, sizeof t1071);
                        GM_ST(uint8_t, ((uint8_t *)&t1071 + 0), ((uint8_t)32ULL));
                        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t1071 + 16), t1068);
                        gm_b0_1 t1072 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t1066, &t1071, t1070);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1073 = gm_l1;
                        gm_t88rcucg1b7uk t1074 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1073));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1074));
                        goto gm_fdone;
                    }
                }
gm_lb100:;
            }
            {
                {
                    uint8_t t1075 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t1076 = (uint8_t)(t1075 == ((uint8_t)52ULL));
                    if (!t1076) {
                        goto gm_lb103;
                    }
                    void * t1077 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l134 = t1077;
                    {
                        void * t1078 = gm_l0;
                        void * t1079 = gm_l134;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l135, (void *)NULL, cx, NULL, t1078, t1079);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1080 = gm_l0;
                        gm_t7b7esi3n9r90 t1081 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l135));
                        void * t1082 = gm_l1;
                        gm_tl874t2atnlh3 t1083 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t1082) + 72));
                        gm_t8658kcqovtpe t1084;
                        memset(&t1084, 0, sizeof t1084);
                        GM_ST(uint8_t, ((uint8_t *)&t1084 + 0), ((uint8_t)34ULL));
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1084 + 16), t1081);
                        gm_b0_1 t1085 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t1080, &t1084, t1083);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t1086 = gm_l1;
                        gm_t88rcucg1b7uk t1087 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1086));
                        gm_f_zero_sln4lkh((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), GM_CONV(gm_csguankko4lmhd, t1087));
                        goto gm_fdone;
                    }
                }
gm_lb103:;
                {
                    uint8_t t1088 = GM_LD(uint8_t, ((((uint8_t *)t109) + 8) + 0));
                    uint8_t t1089 = (uint8_t)(t1088 == ((uint8_t)44ULL));
                    if (!t1089) {
                        goto gm_lb104;
                    }
                    void * t1090 = GM_LD(void *, ((((uint8_t *)t109) + 8) + 8));
                    gm_l136 = t1090;
                    gm_b16_8 t1091 = GM_LD(gm_b16_8, (((((uint8_t *)t109) + 8) + 8) + 8));
                    gm_l137 = t1091;
                    void * t1092 = gm_l0;
                    void * t1093 = gm_l1;
                    void * t1094 = gm_l136;
                    gm_b16_8 t1095 = gm_l137;
                    gm_f_match_expr_rfas5u2_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t1092, t1093, t1094, t1095);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb104:;
                {
                    void * t1096 = gm_l0;
                    void * t1097 = gm_l1;
                    gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t1096, t1097);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb105:;
                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 205, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l138), 48);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_exprs_r7m130e(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_exprs_r7m130e F;
    void * gm_l0; /* lw */
    gm_b16_8 gm_l1; /* xs */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 281u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t7;
    gm_f_list_0202sdh((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t7;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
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
                        void * t13 = (void *)((uint8_t *)&F.l2);
                        void * t14 = gm_l0;
                        void * t15 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t17 = gm_l5;
                        void * t18 = (void *)(((uint8_t *)t15) + (uintptr_t)t17 * 88);
                        gm_t7b7esi3n9r90 t19;
                        gm_f_expr_tp86bm9((void *)&t19, (void *)NULL, cx, NULL, t14, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t20 = gm_f_push_0pgacsj((void *)NULL, cx, NULL, t13, &t19);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 470, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t21 = gm_l4;
            uint64_t t22 = (uint64_t)((uint64_t)t21 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t22;
        }
    }
gm_lb1:;
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    F.ret = t23;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_exprs_r7m130e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_exprs_r7m130e F;
    void * gm_l0; /* lw */
    gm_b16_8 gm_l1; /* xs */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    GM_STACK_CHECK(&F, 281u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t7;
    gm_f_list_0202sdh_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t7;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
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
                        void * t13 = (void *)((uint8_t *)&F.l2);
                        void * t14 = gm_l0;
                        void * t15 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t17 = gm_l5;
                        void * t18 = (void *)(((uint8_t *)t15) + (uintptr_t)t17 * 88);
                        gm_t7b7esi3n9r90 t19;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&t19, (void *)NULL, cx, NULL, t14, t18);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b0_1 t20 = gm_f_push_0pgacsj_sso7d0d((void *)NULL, cx, NULL, t13, &t19);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 470, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t21 = gm_l4;
            uint64_t t22 = (uint64_t)((uint64_t)t21 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t22;
        }
    }
gm_lb1:;
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    F.ret = t23;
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
inline __attribute__((aligned(4))) void gm_f_float_value_o4b87lc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, double a2) {
    struct gm_fr_float_value_o4b87lc F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    double gm_l2; /* x */
    GM_STACK_CHECK(&F, 337u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t7b7esi3n9r90 gm_l3;
    gm_t53at80pfdus3 gm_l4;
    {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        void * t9 = (void *)(((uint8_t *)t8) + 8);
        void * t10 = gm_l1;
        gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t10));
        gm_f_kind_jcnt4hm((void *)&gm_l4, t9, GM_CONV(gm_csguankko4lmhd, t11));
    }
    {
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)3ULL));
            if (!t13) {
                goto gm_lb2;
            }
            uint16_t t14 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t15 = ((t14 == ((uint16_t)16ULL)));
            if (!t15) {
                goto gm_lb2;
            }
            void * t16 = gm_l1;
            gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t16));
            double t18 = gm_l2;
            uint16_t t19 = gm_f_f16_bits_2us9irg(t18);
            uint64_t t20 = (uint64_t)t19;
            gm_tfbnciphf3261 t21;
            GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t21 + 0), t17);
            GM_ST(uint64_t, ((uint8_t *)&t21 + 8), t20);
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l3 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&gm_l3 + 16), t21);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)3ULL));
            if (!t23) {
                goto gm_lb3;
            }
            uint16_t t24 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t25 = ((t24 == ((uint16_t)32ULL)));
            if (!t25) {
                goto gm_lb3;
            }
            void * t26 = gm_l1;
            gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t26));
            double t28 = gm_l2;
            float t29 = (float)((double)t28);
            uint32_t t30;
            memset(&t30, 0, sizeof t30); memcpy(&t30, ((uint8_t *)&t29), sizeof t30 < 4 ? sizeof t30 : 4);
            uint64_t t31 = (uint64_t)t30;
            gm_tfbnciphf3261 t32;
            GM_ST(uint32_t, (uint8_t *)&t32 + 4, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t32 + 0), t27);
            GM_ST(uint64_t, ((uint8_t *)&t32 + 8), t31);
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l3 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&gm_l3 + 16), t32);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)3ULL));
            if (!t34) {
                goto gm_lb4;
            }
            uint16_t t35 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t36 = ((t35 == ((uint16_t)64ULL)));
            if (!t36) {
                goto gm_lb4;
            }
            void * t37 = gm_l1;
            gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t37));
            double t39 = gm_l2;
            uint64_t t40;
            memset(&t40, 0, sizeof t40); memcpy(&t40, ((uint8_t *)&t39), sizeof t40 < 8 ? sizeof t40 : 8);
            gm_tfbnciphf3261 t41;
            GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t41 + 0), t38);
            GM_ST(uint64_t, ((uint8_t *)&t41 + 8), t40);
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l3 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&gm_l3 + 16), t41);
            goto gm_lb1;
        }
gm_lb4:;
        {
            void * t42 = gm_l0;
            void * t43 = gm_l1;
            gm_f_escape_avsr9t6((void *)&gm_l3, (void *)NULL, cx, NULL, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 151, 70);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l3), 48);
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
inline __attribute__((aligned(4))) void gm_f_float_value_o4b87lc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, double a2) {
    struct gm_fr_float_value_o4b87lc F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    double gm_l2; /* x */
    GM_STACK_CHECK(&F, 337u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t7b7esi3n9r90 gm_l3;
    gm_t53at80pfdus3 gm_l4;
    {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        void * t9 = (void *)(((uint8_t *)t8) + 8);
        void * t10 = gm_l1;
        gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t10));
        gm_f_kind_jcnt4hm((void *)&gm_l4, t9, GM_CONV(gm_csguankko4lmhd, t11));
    }
    {
        {
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t13 = (uint8_t)(t12 == ((uint8_t)3ULL));
            if (!t13) {
                goto gm_lb2;
            }
            uint16_t t14 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t15 = ((t14 == ((uint16_t)16ULL)));
            if (!t15) {
                goto gm_lb2;
            }
            void * t16 = gm_l1;
            gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t16));
            double t18 = gm_l2;
            uint16_t t19 = gm_f_f16_bits_2us9irg(t18);
            uint64_t t20 = (uint64_t)t19;
            gm_tfbnciphf3261 t21;
            GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t21 + 0), t17);
            GM_ST(uint64_t, ((uint8_t *)&t21 + 8), t20);
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l3 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&gm_l3 + 16), t21);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)3ULL));
            if (!t23) {
                goto gm_lb3;
            }
            uint16_t t24 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t25 = ((t24 == ((uint16_t)32ULL)));
            if (!t25) {
                goto gm_lb3;
            }
            void * t26 = gm_l1;
            gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t26));
            double t28 = gm_l2;
            float t29 = (float)((double)t28);
            uint32_t t30;
            memset(&t30, 0, sizeof t30); memcpy(&t30, ((uint8_t *)&t29), sizeof t30 < 4 ? sizeof t30 : 4);
            uint64_t t31 = (uint64_t)t30;
            gm_tfbnciphf3261 t32;
            GM_ST(uint32_t, (uint8_t *)&t32 + 4, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t32 + 0), t27);
            GM_ST(uint64_t, ((uint8_t *)&t32 + 8), t31);
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l3 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&gm_l3 + 16), t32);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)3ULL));
            if (!t34) {
                goto gm_lb4;
            }
            uint16_t t35 = GM_LD(uint16_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t36 = ((t35 == ((uint16_t)64ULL)));
            if (!t36) {
                goto gm_lb4;
            }
            void * t37 = gm_l1;
            gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t37));
            double t39 = gm_l2;
            uint64_t t40;
            memset(&t40, 0, sizeof t40); memcpy(&t40, ((uint8_t *)&t39), sizeof t40 < 8 ? sizeof t40 : 8);
            gm_tfbnciphf3261 t41;
            GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t41 + 0), t38);
            GM_ST(uint64_t, ((uint8_t *)&t41 + 8), t40);
            GM_ST(uint8_t, (uint8_t *)&gm_l3 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&gm_l3 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&gm_l3 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l3 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&gm_l3 + 16), t41);
            goto gm_lb1;
        }
gm_lb4:;
        {
            void * t42 = gm_l0;
            void * t43 = gm_l1;
            gm_f_escape_avsr9t6_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 151, 70);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l3), 48);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_24nvriq(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_24nvriq F;
    gm_b16_8 gm_l1; /* fail */
    GM_STACK_CHECK(&F, 492u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)((&F.h)->up))->l0));
        void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)((&F.h)->up))->l2));
        uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)((&F.h)->up))->l2) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t4, gm_srccujoh2vgr9aq, 478, 23);
        void * t5 = (void *)(((uint8_t *)t3) + (uintptr_t)((uint64_t)0ULL) * 88);
        gm_f_expr_tp86bm9((void *)&F.l0, (void *)NULL, cx, NULL, t2, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t6 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)((&F.h)->up))->l0));
    gm_closure t7 = ((gm_closure){(void *)gm_f_fn_7esd1bh, (void *)&F.h, cx});
    gm_b16_8 t8 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t8;
    {
        void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)((&F.h)->up))->l0));
        gm_t7b7esi3n9r90 t10 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l0));
        gm_b16_8 t11 = gm_f_empty_slice_uvn29bg();
        gm_b16_8 t12 = gm_l1;
        gm_t1s3s9ds8udn4 t13;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t13 + 0), t10);
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 48), t11);
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 64), t12);
        void * t14 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t15 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t14) + 72));
        gm_t8658kcqovtpe t16;
        memset(&t16, 0, sizeof t16);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)29ULL));
        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t16 + 16), t13);
        gm_b0_1 t17 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t9, &t16, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_4qu7df3(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_4qu7df3 F;
    uint32_t gm_l1; /* w */
    GM_STACK_CHECK(&F, 1414u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tf8kfhcnval78 gm_l2;
    {
        {
            {
                void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
                void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
                gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t5));
                gm_f_word_1sfojus((void *)&gm_l2, (void *)NULL, cx, NULL, t4, t6, ((uint64_t)0ULL));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l2))[48] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l0), ((uint8_t *)&gm_l2), 48);
            }
            {
                void * t8 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
                uint32_t t9 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l21));
                gm_tlg23kb3oj23s t10;
                gm_f_local_place_qnf3mb2((void *)&t10, t9);
                gm_t7b7esi3n9r90 t11 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l0));
                gm_t6fp3q71vjrmk t12;
                GM_ST(uint64_t, (uint8_t *)&t12 + 56, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t12 + 0), t10);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t12 + 64), t11);
                void * t13 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
                gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t13) + 72));
                gm_t8658kcqovtpe t15;
                memset(&t15, 0, sizeof t15);
                GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)25ULL));
                GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t15 + 16), t12);
                gm_b0_1 t16 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t8, &t15, t14);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t17 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
    void * t18 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
    gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t18));
    uint32_t t20 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t17, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t20;
    {
        void * t21 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
        uint32_t t22 = gm_l1;
        gm_tf8kfhcnval78 t23;
        memset(&t23, 0, sizeof t23);
        gm_t9qkh0rsooc8d t24;
        GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)0ULL));
        gm_tg85uffmq8b38 t25;
        GM_ST(uint8_t, (uint8_t *)&t25 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t25 + 6, 0);
        GM_ST(uint64_t, (uint8_t *)&t25 + 8, 0);
        GM_ST(uint32_t, ((uint8_t *)&t25 + 0), t22);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t25 + 4), t24);
        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t25 + 16), t23);
        void * t26 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t27 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t26) + 72));
        gm_t8658kcqovtpe t28;
        memset(&t28, 0, sizeof t28);
        GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)15ULL));
        GM_ST(gm_tg85uffmq8b38, ((uint8_t *)&t28 + 16), t25);
        gm_b0_1 t29 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t21, &t28, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t30 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
        uint32_t t31 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l21));
        gm_tlg23kb3oj23s t32;
        gm_f_local_place_qnf3mb2((void *)&t32, t31);
        uint32_t t33 = gm_l1;
        gm_t7b7esi3n9r90 t34;
        memset(&t34, 0, sizeof t34);
        GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t34 + 16), t33);
        gm_t6fp3q71vjrmk t35;
        GM_ST(uint64_t, (uint8_t *)&t35 + 56, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t35 + 0), t32);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t35 + 64), t34);
        void * t36 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t37 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t36) + 72));
        gm_t8658kcqovtpe t38;
        memset(&t38, 0, sizeof t38);
        GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)25ULL));
        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t38 + 16), t35);
        gm_b0_1 t39 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t30, &t38, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_7esd1bh(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_7esd1bh F;
    GM_STACK_CHECK(&F, 389u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        memset(&F.l0, 0, sizeof F.l0);
    }
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)(((&F.h)->up)->up))->l2) + 8));
    uint8_t t3 = (t2 > ((uint64_t)1ULL));
    if (t3) {
        void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)(((&F.h)->up)->up))->l0));
        void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)(((&F.h)->up)->up))->l2));
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)(((&F.h)->up)->up))->l2) + 8));
        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t6, gm_srccujoh2vgr9aq, 481, 46);
        void * t7 = (void *)(((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 88);
        gm_t7b7esi3n9r90 t8;
        gm_f_expr_tp86bm9((void *)&t8, (void *)NULL, cx, NULL, t4, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&F.l0 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&F.l0 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&F.l0 + 52, 0);
        GM_ST(uint64_t, (uint8_t *)&F.l0 + 56, 0);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&F.l0), t8);
        ((uint8_t *)&F.l0)[48] = 1;
    }
    {
        void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)(((&F.h)->up)->up))->l0));
        gm_tf8kfhcnval78 t10 = GM_LD(gm_tf8kfhcnval78, ((uint8_t *)&F.l0));
        void * t11 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_assert__nol4kp3 *)(((&F.h)->up)->up))->l1));
        gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t11) + 72));
        gm_t8658kcqovtpe t13;
        memset(&t13, 0, sizeof t13);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)35ULL));
        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t13 + 16), t10);
        gm_b0_1 t14 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t9, &t13, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_7n9e1gg(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_7n9e1gg F;
    void * gm_l0; /* n */
    void * gm_l1; /* x */
    void * gm_l2; /* x */
    gm_tao63pk3r18v5 gm_l3; /* sl */
    GM_STACK_CHECK(&F, 214u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    gm_t53at80pfdus3 gm_l5;
    void * t12 = gm_l0;
    {
        {
            {
                {
                    uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
                    uint8_t t14 = (uint8_t)(t13 == ((uint8_t)24ULL));
                    if (!t14) {
                        goto gm_lb4;
                    }
                    void * t15 = GM_LD(void *, ((((uint8_t *)t12) + 8) + 8));
                    gm_l1 = t15;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
                    uint8_t t17 = (uint8_t)(t16 == ((uint8_t)25ULL));
                    if (!t17) {
                        goto gm_lb5;
                    }
                    void * t18 = GM_LD(void *, ((((uint8_t *)t12) + 8) + 8));
                    gm_l1 = t18;
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            void * t19 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_escape_avsr9t6 *)((&F.h)->up))->l0));
            void * t20 = gm_l1;
            gm_f_mark_root_b973vvi(t19, t20);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)21ULL));
            if (!t22) {
                goto gm_lb6;
            }
            {
                memmove(((uint8_t *)&gm_l3), ((((uint8_t *)t12) + 8) + 8), 32);
            }
            {
                void * t23 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_escape_avsr9t6 *)((&F.h)->up))->l0));
                void * t24 = GM_LD(void *, ((uint8_t *)t23));
                void * t25 = (void *)(((uint8_t *)t24) + 8);
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l3));
                gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t26));
                gm_f_kind_jcnt4hm((void *)&gm_l5, t25, GM_CONV(gm_csguankko4lmhd, t27));
            }
            {
                {
                    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)11ULL));
                    if (!t29) {
                        goto gm_lb8;
                    }
                    gm_l4 = ((uint8_t)1);
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    gm_l4 = ((uint8_t)0);
                    goto gm_lb7;
                }
gm_lb9:;
                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 137, 30);
            }
gm_lb7:;
            uint8_t t30 = gm_l4;
            if (t30) {
                void * t31 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_escape_avsr9t6 *)((&F.h)->up))->l0));
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l3));
                gm_f_mark_root_b973vvi(t31, t32);
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            goto gm_lb1;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 135, 9);
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_fn_8a2c12b(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_8a2c12b F;
    uint32_t gm_l0; /* p */
    uint32_t gm_l3; /* d */
    uint32_t gm_l4; /* w */
    GM_STACK_CHECK(&F, 2001u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbccvikg6b96e gm_l5;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l12))[4] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l12));
            gm_l0 = t5;
            {
                uint32_t t6 = gm_l0;
                uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l9));
                gm_t7b7esi3n9r90 t8 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l19));
                gm_t592joge1j4uv t9;
                GM_ST(uint64_t, (uint8_t *)&t9 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t9 + 0), t8);
                GM_ST(uint64_t, ((uint8_t *)&t9 + 48), t7);
                gm_tu78tssgij60g t10;
                memset(&t10, 0, sizeof t10);
                GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)4ULL));
                GM_ST(uint32_t, ((uint8_t *)&t10 + 8), t6);
                gm_tfqmtuprvunod t11;
                GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t11 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t11 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t11 + 16), t9);
                gm_b16_8 t12 = gm_f_one_n667r26((void *)NULL, cx, NULL, &t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&F.l1 + 0), t10);
                GM_ST(gm_b16_8, ((uint8_t *)&F.l1 + 40), t12);
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint64_t t13 = GM_LD(uint64_t, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l9));
            gm_t7b7esi3n9r90 t14 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l19));
            gm_t592joge1j4uv t15;
            GM_ST(uint64_t, (uint8_t *)&t15 + 56, 0);
            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t15 + 0), t14);
            GM_ST(uint64_t, ((uint8_t *)&t15 + 48), t13);
            gm_tlg23kb3oj23s t16 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l11));
            gm_tfqmtuprvunod t17;
            GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t17 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t17 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t17 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t17 + 16), t15);
            gm_f_project_6hpd48e((void *)&F.l1, (void *)NULL, cx, NULL, &t16, &t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
gm_lb1:;
    {
        gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l7));
        memset(&F.l2, 0, sizeof F.l2);
        GM_ST(uint8_t, ((uint8_t *)&F.l2 + 0), ((uint8_t)3ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&F.l2 + 16), t18);
    }
    gm_t8588ma2cr9d7 t19 = GM_LD(gm_t8588ma2cr9d7, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l2));
    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&t19) + 0));
    uint8_t t21 = (uint8_t)((t20 == ((uint8_t)38ULL)));
    gm_t8588ma2cr9d7 t22;
    GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t22 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)38ULL));
    if (t21) {
        void * t23 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
        gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l6));
        uint32_t t25 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t25;
        {
            void * t26 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
            uint32_t t27 = gm_l3;
            gm_tlg23kb3oj23s t28 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l1));
            gm_tlpcrb3vu6o2d t29;
            GM_ST(uint32_t, (uint8_t *)&t29 + 4, 0);
            GM_ST(uint32_t, ((uint8_t *)&t29 + 0), t27);
            GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t29 + 8), t28);
            void * t30 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
            gm_tl874t2atnlh3 t31 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t30) + 72));
            gm_t8658kcqovtpe t32;
            memset(&t32, 0, sizeof t32);
            GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)2ULL));
            GM_ST(gm_tlpcrb3vu6o2d, ((uint8_t *)&t32 + 16), t29);
            gm_b0_1 t33 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t26, &t32, t31);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            uint32_t t34 = gm_l3;
            memset(&F.l2, 0, sizeof F.l2);
            GM_ST(uint8_t, ((uint8_t *)&F.l2 + 0), ((uint8_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&F.l2 + 16), t34);
        }
    } else {
        void * t35 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l4));
        gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l7));
        gm_f_layout_a5ovnrm((void *)&gm_l5, (void *)NULL, cx, NULL, t35, t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t37 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
        uint8_t t38 = (t37 > ((uint64_t)0ULL));
        if (t38) {
            void * t39 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
            gm_t88rcucg1b7uk t40 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l7));
            void * t41 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
            gm_tl874t2atnlh3 t42 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t41) + 72));
            gm_tlg23kb3oj23s t43 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l1));
            gm_f_load_go4fgkp((void *)&F.l2, (void *)NULL, cx, NULL, t39, &t43, t40, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    void * t44 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
    void * t45 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
    gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t45));
    uint32_t t47 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t44, t46);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t47;
    {
        void * t48 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
        uint32_t t49 = gm_l4;
        gm_t7b7esi3n9r90 t50 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l2));
        gm_tf8kfhcnval78 t51;
        GM_ST(uint8_t, (uint8_t *)&t51 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t51 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t51 + 52, 0);
        GM_ST(uint64_t, (uint8_t *)&t51 + 56, 0);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t51), t50);
        ((uint8_t *)&t51)[48] = 1;
        gm_t9qkh0rsooc8d t52;
        GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)1ULL));
        gm_tg85uffmq8b38 t53;
        GM_ST(uint8_t, (uint8_t *)&t53 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t53 + 6, 0);
        GM_ST(uint64_t, (uint8_t *)&t53 + 8, 0);
        GM_ST(uint32_t, ((uint8_t *)&t53 + 0), t49);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t53 + 4), t52);
        GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t53 + 16), t51);
        void * t54 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t55 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t54) + 72));
        gm_t8658kcqovtpe t56;
        memset(&t56, 0, sizeof t56);
        GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)15ULL));
        GM_ST(gm_tg85uffmq8b38, ((uint8_t *)&t56 + 16), t53);
        gm_b0_1 t57 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t48, &t56, t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t58 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l0));
        uint32_t t59 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l21));
        gm_tlg23kb3oj23s t60;
        gm_f_local_place_qnf3mb2((void *)&t60, t59);
        uint32_t t61 = gm_l4;
        gm_t7b7esi3n9r90 t62;
        memset(&t62, 0, sizeof t62);
        GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t62 + 16), t61);
        gm_t6fp3q71vjrmk t63;
        GM_ST(uint64_t, (uint8_t *)&t63 + 56, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t63 + 0), t60);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t63 + 64), t62);
        void * t64 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_get_d0bmskj *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t65 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t64) + 72));
        gm_t8658kcqovtpe t66;
        memset(&t66, 0, sizeof t66);
        GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)25ULL));
        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t66 + 16), t63);
        gm_b0_1 t67 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t58, &t66, t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_cr10fsl(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_cr10fsl F;
    GM_STACK_CHECK(&F, 472u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l0));
        void * t3 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l4));
        gm_f_expr_tp86bm9((void *)&F.l0, (void *)NULL, cx, NULL, t2, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l0));
        uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l5));
        gm_tlg23kb3oj23s t6;
        gm_f_local_place_qnf3mb2((void *)&t6, t5);
        gm_t7b7esi3n9r90 t7 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l0));
        gm_t6fp3q71vjrmk t8;
        GM_ST(uint64_t, (uint8_t *)&t8 + 56, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t8 + 0), t6);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t8 + 64), t7);
        void * t9 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l4));
        gm_tl874t2atnlh3 t10 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t9) + 72));
        gm_t8658kcqovtpe t11;
        memset(&t11, 0, sizeof t11);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)25ULL));
        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t11 + 16), t8);
        gm_b0_1 t12 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t4, &t11, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_naf1v23(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_naf1v23 F;
    void * gm_l0; /* n */
    uint32_t gm_l1; /* levels */
    uint32_t gm_l2; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            void * t6 = gm_l0;
            uint8_t t7 = GM_LD(uint8_t, ((((uint8_t *)t6) + 8) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)16ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint32_t t9 = GM_LD(uint32_t, ((((uint8_t *)t6) + 8) + 8));
            gm_l1 = t9;
            uint32_t t10 = GM_LD(uint32_t, (((((uint8_t *)t6) + 8) + 8) + 4));
            gm_l2 = t10;
            {
                {
                    uint32_t t11 = gm_l1;
                    uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_mark_captured_lpp77bm *)((&F.h)->up))->l2));
                    uint8_t t13 = ((t11 == t12));
                    if (!t13) {
                        goto gm_lb4;
                    }
                    uint32_t t14 = gm_l2;
                    uint64_t t15 = (uint64_t)t14;
                    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_mark_captured_lpp77bm *)((&F.h)->up))->l4) + 8));
                    uint8_t t17 = (t15 < t16);
                    if (!t17) {
                        goto gm_lb4;
                    }
                    void * t18 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_mark_captured_lpp77bm *)((&F.h)->up))->l4));
                    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_mark_captured_lpp77bm *)((&F.h)->up))->l4) + 8));
                    uint32_t t20 = gm_l2;
                    if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srccujoh2vgr9aq, 710, 68);
                    GM_ST(uint8_t, ((((uint8_t *)t18) + (uintptr_t)t20 * 32) + 26), ((uint8_t)1));
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_qp0voj9(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_qp0voj9 F;
    GM_STACK_CHECK(&F, 501u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t gm_l0;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l0));
        uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l5));
        gm_tlg23kb3oj23s t4;
        gm_f_local_place_qnf3mb2((void *)&t4, t3);
        void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l1));
        gm_t88rcucg1b7uk t6 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t5));
        uint8_t t7 = GM_LD(uint8_t, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l2));
        if (t7) {
            gm_l0 = ((uint64_t)0ULL);
        } else {
            gm_l0 = ((uint64_t)1ULL);
        }
        uint64_t t8 = gm_l0;
        gm_tfbnciphf3261 t9;
        GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t9 + 0), t6);
        GM_ST(uint64_t, ((uint8_t *)&t9 + 8), t8);
        gm_t7b7esi3n9r90 t10;
        GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t10 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t10 + 32, 0);
        GM_ST(uint64_t, (uint8_t *)&t10 + 40, 0);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t10 + 16), t9);
        gm_t6fp3q71vjrmk t11;
        GM_ST(uint64_t, (uint8_t *)&t11 + 56, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t11 + 0), t4);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t11 + 64), t10);
        void * t12 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_logic_9o6bp90 *)((&F.h)->up))->l1));
        gm_tl874t2atnlh3 t13 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t12) + 72));
        gm_t8658kcqovtpe t14;
        memset(&t14, 0, sizeof t14);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)25ULL));
        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t14 + 16), t11);
        gm_b0_1 t15 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t2, &t14, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
__attribute__((aligned(4))) void gm_f_get_d0bmskj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t8588ma2cr9d7 a2, gm_b16_8 a3) {
    struct gm_fr_get_d0bmskj F;
    gm_b16_8 gm_l3; /* args */
    gm_t88rcucg1b7uk gm_l5; /* usize_ty */
    gm_t88rcucg1b7uk gm_l8; /* pointee */
    void * gm_l10; /* base */
    uint64_t gm_l14; /* n */
    uint8_t gm_l15; /* is_const */
    gm_t88rcucg1b7uk gm_l16; /* el */
    gm_t88rcucg1b7uk gm_l18; /* pt */
    uint32_t gm_l20; /* d */
    uint32_t gm_l22; /* ok */
    gm_b16_8 gm_l23; /* found */
    gm_b16_8 gm_l24; /* missing */
    GM_STACK_CHECK(&F, 3406u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    gm_t7b7esi3n9r90 gm_l25;
    gm_t53at80pfdus3 gm_l26;
    gm_t53at80pfdus3 gm_l27;
    gm_tbccvikg6b96e gm_l28;
    gm_t53at80pfdus3 gm_l29;
    gm_tlg23kb3oj23s gm_l30;
    gm_tfonjjajjj3jq gm_l31;
    gm_tfonjjajjj3jq gm_l32;
    {
        void * t14 = F.l0;
        void * t15 = GM_LD(void *, ((uint8_t *)t14));
        F.l4 = t15;
        void * t16 = F.l4;
        void * t17 = (void *)(((uint8_t *)t16) + 8);
        gm_t88rcucg1b7uk t18 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t18;
        {
            {
                {
                    void * t19 = F.l4;
                    void * t20 = (void *)(((uint8_t *)t19) + 8);
                    void * t21 = F.l1;
                    gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t21));
                    gm_f_kind_jcnt4hm((void *)&gm_l26, t20, GM_CONV(gm_csguankko4lmhd, t22));
                }
                uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                uint8_t t24 = (uint8_t)(t23 == ((uint8_t)13ULL));
                if (!t24) {
                    goto gm_lb2;
                }
                gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l26) + 8));
                F.l6 = t25;
                gm_t88rcucg1b7uk t26 = F.l6;
                F.l7 = t26;
                gm_t8588ma2cr9d7 t27 = F.l2;
                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&t27) + 0));
                uint8_t t29 = (uint8_t)((t28 == ((uint8_t)38ULL)));
                gm_t8588ma2cr9d7 t30;
                GM_ST(uint8_t, (uint8_t *)&t30 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t30 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t30 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t30 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)38ULL));
                if (t29) {
                    {
                        {
                            void * t31 = F.l4;
                            void * t32 = (void *)(((uint8_t *)t31) + 8);
                            gm_t88rcucg1b7uk t33 = F.l6;
                            gm_f_kind_jcnt4hm((void *)&gm_l27, t32, GM_CONV(gm_csguankko4lmhd, t33));
                            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
                            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)8ULL));
                            if (!t35) {
                                goto gm_lb4;
                            }
                            gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l27) + 8) + 4));
                            gm_l8 = t36;
                            gm_t88rcucg1b7uk t37 = gm_l8;
                            F.l7 = t37;
                            goto gm_lb3;
                        }
gm_lb4:;
                    }
gm_lb3:;
                }
                {
                    void * t38 = F.l4;
                    gm_t88rcucg1b7uk t39 = F.l7;
                    gm_f_layout_a5ovnrm((void *)&gm_l28, (void *)NULL, cx, NULL, t38, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t40 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                F.l9 = t40;
                void * t41 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t42)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t42, gm_srccujoh2vgr9aq, 500, 14);
                void * t43 = (void *)(((uint8_t *)t41) + (uintptr_t)((uint64_t)0ULL) * 88);
                gm_l10 = t43;
                {
                    gm_tlg23kb3oj23s t44;
                    gm_f_local_place_qnf3mb2((void *)&t44, ((uint32_t)0ULL));
                    F.l11 = t44;
                }
                gm_t9805qtonbsag t45;
                memset(&t45, 0, sizeof t45);
                F.l12 = t45;
                {
                    gm_t88rcucg1b7uk t46 = gm_l5;
                    gm_tfbnciphf3261 t47;
                    GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t47 + 0), t46);
                    GM_ST(uint64_t, ((uint8_t *)&t47 + 8), ((uint64_t)0ULL));
                    GM_ST(uint8_t, (uint8_t *)&F.l13 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l13 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l13 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l13 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l13 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l13 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&F.l13 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tfbnciphf3261, ((uint8_t *)&F.l13 + 16), t47);
                }
                {
                    void * t48 = F.l4;
                    void * t49 = (void *)(((uint8_t *)t48) + 8);
                    void * t50 = gm_l10;
                    gm_t88rcucg1b7uk t51 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t50));
                    gm_f_kind_jcnt4hm((void *)&gm_l29, t49, GM_CONV(gm_csguankko4lmhd, t51));
                }
                {
                    {
                        uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                        uint8_t t53 = (uint8_t)(t52 == ((uint8_t)11ULL));
                        if (!t53) {
                            goto gm_lb6;
                        }
                        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                        gm_l14 = t54;
                        {
                            void * t55 = F.l0;
                            void * t56 = gm_l10;
                            gm_f_operand_place_cdle4ls((void *)&gm_l31, (void *)NULL, cx, NULL, t55, t56);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t57 = (uint8_t)((((uint8_t *)&gm_l31))[56] != 0);
                        if (t57) {
                            memmove(((uint8_t *)&gm_l30), ((uint8_t *)&gm_l31), 56);
                        } else {
                            void * t58 = F.l0;
                            void * t59 = F.l1;
                            gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t58, t59);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l11), ((uint8_t *)&gm_l30), 56);
                        }
                        gm_t8588ma2cr9d7 t60 = F.l2;
                        uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&t60) + 0));
                        uint8_t t62 = (uint8_t)((t61 == ((uint8_t)38ULL)));
                        gm_t8588ma2cr9d7 t63;
                        GM_ST(uint8_t, (uint8_t *)&t63 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t63 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t63 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t63 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)38ULL));
                        if (t62) {
                            void * t64 = F.l0;
                            void * t65 = (void *)((uint8_t *)&F.l11);
                            gm_f_mark_addressed_t8qojin(t64, t65);
                        }
                        {
                            gm_t88rcucg1b7uk t66 = gm_l5;
                            uint64_t t67 = gm_l14;
                            gm_tfbnciphf3261 t68;
                            GM_ST(uint32_t, (uint8_t *)&t68 + 4, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t68 + 0), t66);
                            GM_ST(uint64_t, ((uint8_t *)&t68 + 8), t67);
                            GM_ST(uint8_t, (uint8_t *)&F.l13 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l13 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l13 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l13 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l13 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l13 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&F.l13 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&F.l13 + 16), t68);
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                        uint8_t t70 = (uint8_t)(t69 == ((uint8_t)10ULL));
                        if (!t70) {
                            goto gm_lb7;
                        }
                        uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 8));
                        gm_l15 = t71;
                        gm_t88rcucg1b7uk t72 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l29) + 8) + 4));
                        gm_l16 = t72;
                        {
                            void * t73 = F.l0;
                            void * t74 = gm_l10;
                            gm_f_operand_place_cdle4ls((void *)&gm_l32, (void *)NULL, cx, NULL, t73, t74);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t75 = (uint8_t)((((uint8_t *)&gm_l32))[56] != 0);
                        if (t75) {
                            memmove(((uint8_t *)&F.l17), ((uint8_t *)&gm_l32), 56);
                        } else {
                            void * t76 = F.l0;
                            void * t77 = F.l1;
                            gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t76, t77);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
                        {
                            void * t78 = F.l4;
                            void * t79 = (void *)(((uint8_t *)t78) + 8);
                            uint8_t t80 = gm_l15;
                            gm_t88rcucg1b7uk t81 = gm_l16;
                            gm_tbngattl1fo51 t82;
                            GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t82 + 2, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t82 + 0), t80);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t82 + 4), t81);
                            gm_t53at80pfdus3 t83;
                            memset(&t83, 0, sizeof t83);
                            GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)9ULL));
                            GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t83 + 8), t82);
                            gm_t88rcucg1b7uk t84 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t79, &t83);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t84;
                        }
                        {
                            void * t85 = F.l0;
                            void * t86 = F.l0;
                            gm_tb31k5l794t7p t87;
                            GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t87 + 0), ((uint32_t)0ULL));
                            GM_ST(uint64_t, ((uint8_t *)&t87 + 8), ((uint64_t)0ULL));
                            gm_tfqmtuprvunod t88;
                            memset(&t88, 0, sizeof t88);
                            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t88 + 16), t87);
                            gm_tlg23kb3oj23s t89;
                            gm_f_project_6hpd48e((void *)&t89, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l17)), &t88);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t90 = gm_l18;
                            void * t91 = F.l1;
                            gm_tl874t2atnlh3 t92 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t91) + 72));
                            gm_t7b7esi3n9r90 t93;
                            gm_f_load_go4fgkp((void *)&t93, (void *)NULL, cx, NULL, t86, &t89, t90, t92);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t94 = gm_l18;
                            void * t95 = F.l1;
                            gm_tl874t2atnlh3 t96 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t95) + 72));
                            uint32_t t97 = gm_f_in_temp_t7gs0ds((void *)NULL, cx, NULL, t85, &t93, t94, t96);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t9805qtonbsag t98;
                            GM_ST(uint8_t, (uint8_t *)&t98 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t98 + 6, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t98), t97);
                            ((uint8_t *)&t98)[4] = 1;
                            F.l12 = t98;
                        }
                        {
                            void * t99 = F.l0;
                            void * t100 = F.l0;
                            gm_tlg23kb3oj23s t101 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l17));
                            uint64_t t102 = gm_f_ptr_size_lig81gu((void *)NULL, cx, NULL, t100);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tb31k5l794t7p t103;
                            GM_ST(uint32_t, (uint8_t *)&t103 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t103 + 0), ((uint32_t)1ULL));
                            GM_ST(uint64_t, ((uint8_t *)&t103 + 8), t102);
                            gm_tfqmtuprvunod t104;
                            memset(&t104, 0, sizeof t104);
                            GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t104 + 16), t103);
                            gm_tlg23kb3oj23s t105;
                            gm_f_project_6hpd48e((void *)&t105, (void *)NULL, cx, NULL, &t101, &t104);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t106 = gm_l5;
                            void * t107 = F.l1;
                            gm_tl874t2atnlh3 t108 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t107) + 72));
                            gm_f_load_go4fgkp((void *)&F.l13, (void *)NULL, cx, NULL, t99, &t105, t106, t108);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb5;
                    }
gm_lb7:;
                    {
                        void * t109 = F.l0;
                        void * t110 = F.l1;
                        gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t109, t110);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 505, 5);
                }
gm_lb5:;
                {
                    gm_t88rcucg1b7uk t111 = gm_l5;
                    gm_tfbnciphf3261 t112;
                    GM_ST(uint32_t, (uint8_t *)&t112 + 4, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t112 + 0), t111);
                    GM_ST(uint64_t, ((uint8_t *)&t112 + 8), ((uint64_t)0ULL));
                    gm_t7b7esi3n9r90 t113;
                    GM_ST(uint8_t, (uint8_t *)&t113 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t113 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t113 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t113 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t113 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t113 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t113 + 16), t112);
                    F.l19 = t113;
                }
                {
                    {
                        uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                        uint8_t t115 = (uint8_t)(t114 == ((uint8_t)39ULL));
                        if (!t115) {
                            goto gm_lb10;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                        uint8_t t117 = (uint8_t)(t116 == ((uint8_t)40ULL));
                        if (!t117) {
                            goto gm_lb11;
                        }
                        void * t118 = F.l0;
                        gm_t88rcucg1b7uk t119 = gm_l5;
                        uint32_t t120 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t118, t119);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l20 = t120;
                        {
                            void * t121 = F.l0;
                            uint32_t t122 = gm_l20;
                            gm_t9qkh0rsooc8d t123;
                            GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)1ULL));
                            gm_t88rcucg1b7uk t124 = gm_l5;
                            gm_tfbnciphf3261 t125;
                            GM_ST(uint32_t, (uint8_t *)&t125 + 4, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t125 + 0), t124);
                            GM_ST(uint64_t, ((uint8_t *)&t125 + 8), ((uint64_t)1ULL));
                            gm_ts6oqppjh0ba3 t126;
                            GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t126 + 1), t123);
                            gm_t7b7esi3n9r90 t127 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l13));
                            gm_t7b7esi3n9r90 t128;
                            GM_ST(uint8_t, (uint8_t *)&t128 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t128 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t128 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t128 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t128 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t128 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t128 + 16), t125);
                            gm_t1ctgp8j1v2as t129;
                            GM_ST(uint16_t, (uint8_t *)&t129 + 6, 0);
                            GM_ST(uint64_t, (uint8_t *)&t129 + 8, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t129 + 0), t122);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t129 + 4), t126);
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t129 + 16), t127);
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t129 + 64), t128);
                            void * t130 = F.l1;
                            gm_tl874t2atnlh3 t131 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t130) + 72));
                            gm_t8658kcqovtpe t132;
                            memset(&t132, 0, sizeof t132);
                            GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)3ULL));
                            GM_ST(gm_t1ctgp8j1v2as, ((uint8_t *)&t132 + 16), t129);
                            gm_b0_1 t133 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t121, &t132, t131);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            uint32_t t134 = gm_l20;
                            gm_t7b7esi3n9r90 t135;
                            memset(&t135, 0, sizeof t135);
                            GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t135 + 16), t134);
                            F.l19 = t135;
                        }
                        goto gm_lb9;
                    }
gm_lb11:;
                    {
                        void * t136 = F.l0;
                        void * t137 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t138, gm_srccujoh2vgr9aq, 527, 29);
                        void * t139 = (void *)(((uint8_t *)t137) + (uintptr_t)((uint64_t)1ULL) * 88);
                        gm_t7b7esi3n9r90 t140;
                        gm_f_expr_tp86bm9((void *)&t140, (void *)NULL, cx, NULL, t136, t139);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l19 = t140;
                        goto gm_lb9;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 520, 5);
                }
gm_lb9:;
                void * t141 = F.l0;
                void * t142 = F.l1;
                gm_t88rcucg1b7uk t143 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t142));
                uint32_t t144 = gm_f_synthetic_t3b2kd0((void *)NULL, cx, NULL, t141, t143);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l21 = t144;
                void * t145 = F.l0;
                void * t146 = F.l4;
                void * t147 = (void *)(((uint8_t *)t146) + 8);
                gm_t88rcucg1b7uk t148 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t147);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t149 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t145, t148);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t149;
                {
                    void * t150 = F.l0;
                    uint32_t t151 = gm_l22;
                    gm_ts6oqppjh0ba3 t152;
                    GM_ST(uint8_t, (uint8_t *)&t152 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t152 + 0), ((uint8_t)10ULL));
                    gm_t7b7esi3n9r90 t153 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l19));
                    gm_t7b7esi3n9r90 t154 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l13));
                    gm_t1ctgp8j1v2as t155;
                    GM_ST(uint16_t, (uint8_t *)&t155 + 6, 0);
                    GM_ST(uint64_t, (uint8_t *)&t155 + 8, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t155 + 0), t151);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t155 + 4), t152);
                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t155 + 16), t153);
                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t155 + 64), t154);
                    void * t156 = F.l1;
                    gm_tl874t2atnlh3 t157 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t156) + 72));
                    gm_t8658kcqovtpe t158;
                    memset(&t158, 0, sizeof t158);
                    GM_ST(uint8_t, ((uint8_t *)&t158 + 0), ((uint8_t)3ULL));
                    GM_ST(gm_t1ctgp8j1v2as, ((uint8_t *)&t158 + 16), t155);
                    gm_b0_1 t159 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t150, &t158, t157);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t160 = F.l0;
                gm_closure t161 = ((gm_closure){(void *)gm_f_fn_8a2c12b, (void *)&F.h, cx});
                gm_b16_8 t162 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t160, t161);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l23 = t162;
                void * t163 = F.l0;
                gm_closure t164 = ((gm_closure){(void *)gm_f_fn_4qu7df3, (void *)&F.h, cx});
                gm_b16_8 t165 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t163, t164);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l24 = t165;
                {
                    void * t166 = F.l0;
                    uint32_t t167 = gm_l22;
                    gm_b16_8 t168 = gm_l23;
                    gm_b16_8 t169 = gm_l24;
                    gm_t7b7esi3n9r90 t170;
                    memset(&t170, 0, sizeof t170);
                    GM_ST(uint8_t, ((uint8_t *)&t170 + 0), ((uint8_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t170 + 16), t167);
                    gm_t1s3s9ds8udn4 t171;
                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t171 + 0), t170);
                    GM_ST(gm_b16_8, ((uint8_t *)&t171 + 48), t168);
                    GM_ST(gm_b16_8, ((uint8_t *)&t171 + 64), t169);
                    void * t172 = F.l1;
                    gm_tl874t2atnlh3 t173 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t172) + 72));
                    gm_t8658kcqovtpe t174;
                    memset(&t174, 0, sizeof t174);
                    GM_ST(uint8_t, ((uint8_t *)&t174 + 0), ((uint8_t)29ULL));
                    GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t174 + 16), t171);
                    gm_b0_1 t175 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t166, &t174, t173);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t176 = F.l0;
                    uint32_t t177 = F.l21;
                    gm_tlg23kb3oj23s t178;
                    gm_f_local_place_qnf3mb2((void *)&t178, t177);
                    void * t179 = F.l1;
                    gm_t88rcucg1b7uk t180 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t179));
                    void * t181 = F.l1;
                    gm_tl874t2atnlh3 t182 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t181) + 72));
                    gm_f_load_go4fgkp((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t176, &t178, t180, t182);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
                gm_l25 = GM_ZERO(gm_t7b7esi3n9r90);
                goto gm_lb1;
            }
gm_lb2:;
            void * t183 = F.l0;
            void * t184 = F.l1;
            gm_f_escape_avsr9t6((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t183, t184);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
            gm_l25 = GM_ZERO(gm_t7b7esi3n9r90);
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l25), 48);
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
__attribute__((aligned(4))) void gm_f_get_d0bmskj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t8588ma2cr9d7 a2, gm_b16_8 a3) {
    struct gm_fr_get_d0bmskj F;
    gm_b16_8 gm_l3; /* args */
    gm_t88rcucg1b7uk gm_l5; /* usize_ty */
    gm_t88rcucg1b7uk gm_l8; /* pointee */
    void * gm_l10; /* base */
    uint64_t gm_l14; /* n */
    uint8_t gm_l15; /* is_const */
    gm_t88rcucg1b7uk gm_l16; /* el */
    gm_t88rcucg1b7uk gm_l18; /* pt */
    uint32_t gm_l20; /* d */
    uint32_t gm_l22; /* ok */
    gm_b16_8 gm_l23; /* found */
    gm_b16_8 gm_l24; /* missing */
    GM_STACK_CHECK(&F, 3406u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    gm_t7b7esi3n9r90 gm_l25;
    gm_t53at80pfdus3 gm_l26;
    gm_t53at80pfdus3 gm_l27;
    gm_tbccvikg6b96e gm_l28;
    gm_t53at80pfdus3 gm_l29;
    gm_tlg23kb3oj23s gm_l30;
    gm_tfonjjajjj3jq gm_l31;
    gm_tfonjjajjj3jq gm_l32;
    {
        void * t14 = F.l0;
        void * t15 = GM_LD(void *, ((uint8_t *)t14));
        F.l4 = t15;
        void * t16 = F.l4;
        void * t17 = (void *)(((uint8_t *)t16) + 8);
        gm_t88rcucg1b7uk t18 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t18;
        {
            {
                {
                    void * t19 = F.l4;
                    void * t20 = (void *)(((uint8_t *)t19) + 8);
                    void * t21 = F.l1;
                    gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t21));
                    gm_f_kind_jcnt4hm((void *)&gm_l26, t20, GM_CONV(gm_csguankko4lmhd, t22));
                }
                uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                uint8_t t24 = (uint8_t)(t23 == ((uint8_t)13ULL));
                if (!t24) {
                    goto gm_lb2;
                }
                gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l26) + 8));
                F.l6 = t25;
                gm_t88rcucg1b7uk t26 = F.l6;
                F.l7 = t26;
                gm_t8588ma2cr9d7 t27 = F.l2;
                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&t27) + 0));
                uint8_t t29 = (uint8_t)((t28 == ((uint8_t)38ULL)));
                gm_t8588ma2cr9d7 t30;
                GM_ST(uint8_t, (uint8_t *)&t30 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t30 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t30 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t30 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)38ULL));
                if (t29) {
                    {
                        {
                            void * t31 = F.l4;
                            void * t32 = (void *)(((uint8_t *)t31) + 8);
                            gm_t88rcucg1b7uk t33 = F.l6;
                            gm_f_kind_jcnt4hm((void *)&gm_l27, t32, GM_CONV(gm_csguankko4lmhd, t33));
                            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l27) + 0));
                            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)8ULL));
                            if (!t35) {
                                goto gm_lb4;
                            }
                            gm_t88rcucg1b7uk t36 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l27) + 8) + 4));
                            gm_l8 = t36;
                            gm_t88rcucg1b7uk t37 = gm_l8;
                            F.l7 = t37;
                            goto gm_lb3;
                        }
gm_lb4:;
                    }
gm_lb3:;
                }
                {
                    void * t38 = F.l4;
                    gm_t88rcucg1b7uk t39 = F.l7;
                    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l28, (void *)NULL, cx, NULL, t38, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t40 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                F.l9 = t40;
                void * t41 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t42)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t42, gm_srccujoh2vgr9aq, 500, 14);
                void * t43 = (void *)(((uint8_t *)t41) + (uintptr_t)((uint64_t)0ULL) * 88);
                gm_l10 = t43;
                {
                    gm_tlg23kb3oj23s t44;
                    gm_f_local_place_qnf3mb2((void *)&t44, ((uint32_t)0ULL));
                    F.l11 = t44;
                }
                gm_t9805qtonbsag t45;
                memset(&t45, 0, sizeof t45);
                F.l12 = t45;
                {
                    gm_t88rcucg1b7uk t46 = gm_l5;
                    gm_tfbnciphf3261 t47;
                    GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t47 + 0), t46);
                    GM_ST(uint64_t, ((uint8_t *)&t47 + 8), ((uint64_t)0ULL));
                    GM_ST(uint8_t, (uint8_t *)&F.l13 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l13 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l13 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l13 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l13 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l13 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&F.l13 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tfbnciphf3261, ((uint8_t *)&F.l13 + 16), t47);
                }
                {
                    void * t48 = F.l4;
                    void * t49 = (void *)(((uint8_t *)t48) + 8);
                    void * t50 = gm_l10;
                    gm_t88rcucg1b7uk t51 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t50));
                    gm_f_kind_jcnt4hm((void *)&gm_l29, t49, GM_CONV(gm_csguankko4lmhd, t51));
                }
                {
                    {
                        uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                        uint8_t t53 = (uint8_t)(t52 == ((uint8_t)11ULL));
                        if (!t53) {
                            goto gm_lb6;
                        }
                        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                        gm_l14 = t54;
                        {
                            void * t55 = F.l0;
                            void * t56 = gm_l10;
                            gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l31, (void *)NULL, cx, NULL, t55, t56);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t57 = (uint8_t)((((uint8_t *)&gm_l31))[56] != 0);
                        if (t57) {
                            memmove(((uint8_t *)&gm_l30), ((uint8_t *)&gm_l31), 56);
                        } else {
                            void * t58 = F.l0;
                            void * t59 = F.l1;
                            gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t58, t59);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l11), ((uint8_t *)&gm_l30), 56);
                        }
                        gm_t8588ma2cr9d7 t60 = F.l2;
                        uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&t60) + 0));
                        uint8_t t62 = (uint8_t)((t61 == ((uint8_t)38ULL)));
                        gm_t8588ma2cr9d7 t63;
                        GM_ST(uint8_t, (uint8_t *)&t63 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t63 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t63 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t63 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)38ULL));
                        if (t62) {
                            void * t64 = F.l0;
                            void * t65 = (void *)((uint8_t *)&F.l11);
                            gm_f_mark_addressed_t8qojin(t64, t65);
                        }
                        {
                            gm_t88rcucg1b7uk t66 = gm_l5;
                            uint64_t t67 = gm_l14;
                            gm_tfbnciphf3261 t68;
                            GM_ST(uint32_t, (uint8_t *)&t68 + 4, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t68 + 0), t66);
                            GM_ST(uint64_t, ((uint8_t *)&t68 + 8), t67);
                            GM_ST(uint8_t, (uint8_t *)&F.l13 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l13 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l13 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l13 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l13 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l13 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&F.l13 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&F.l13 + 16), t68);
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                        uint8_t t70 = (uint8_t)(t69 == ((uint8_t)10ULL));
                        if (!t70) {
                            goto gm_lb7;
                        }
                        uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 8));
                        gm_l15 = t71;
                        gm_t88rcucg1b7uk t72 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l29) + 8) + 4));
                        gm_l16 = t72;
                        {
                            void * t73 = F.l0;
                            void * t74 = gm_l10;
                            gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l32, (void *)NULL, cx, NULL, t73, t74);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t75 = (uint8_t)((((uint8_t *)&gm_l32))[56] != 0);
                        if (t75) {
                            memmove(((uint8_t *)&F.l17), ((uint8_t *)&gm_l32), 56);
                        } else {
                            void * t76 = F.l0;
                            void * t77 = F.l1;
                            gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t76, t77);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
                        {
                            void * t78 = F.l4;
                            void * t79 = (void *)(((uint8_t *)t78) + 8);
                            uint8_t t80 = gm_l15;
                            gm_t88rcucg1b7uk t81 = gm_l16;
                            gm_tbngattl1fo51 t82;
                            GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t82 + 2, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t82 + 0), t80);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t82 + 4), t81);
                            gm_t53at80pfdus3 t83;
                            memset(&t83, 0, sizeof t83);
                            GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)9ULL));
                            GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t83 + 8), t82);
                            gm_t88rcucg1b7uk t84 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t79, &t83);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t84;
                        }
                        {
                            void * t85 = F.l0;
                            void * t86 = F.l0;
                            gm_tb31k5l794t7p t87;
                            GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t87 + 0), ((uint32_t)0ULL));
                            GM_ST(uint64_t, ((uint8_t *)&t87 + 8), ((uint64_t)0ULL));
                            gm_tfqmtuprvunod t88;
                            memset(&t88, 0, sizeof t88);
                            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t88 + 16), t87);
                            gm_tlg23kb3oj23s t89;
                            gm_f_project_6hpd48e_sso7d0d((void *)&t89, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l17)), &t88);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t90 = gm_l18;
                            void * t91 = F.l1;
                            gm_tl874t2atnlh3 t92 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t91) + 72));
                            gm_t7b7esi3n9r90 t93;
                            gm_f_load_go4fgkp_sso7d0d((void *)&t93, (void *)NULL, cx, NULL, t86, &t89, t90, t92);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t94 = gm_l18;
                            void * t95 = F.l1;
                            gm_tl874t2atnlh3 t96 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t95) + 72));
                            uint32_t t97 = gm_f_in_temp_t7gs0ds_sso7d0d((void *)NULL, cx, NULL, t85, &t93, t94, t96);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t9805qtonbsag t98;
                            GM_ST(uint8_t, (uint8_t *)&t98 + 5, 0);
                            GM_ST(uint16_t, (uint8_t *)&t98 + 6, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t98), t97);
                            ((uint8_t *)&t98)[4] = 1;
                            F.l12 = t98;
                        }
                        {
                            void * t99 = F.l0;
                            void * t100 = F.l0;
                            gm_tlg23kb3oj23s t101 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l17));
                            uint64_t t102 = gm_f_ptr_size_lig81gu_sso7d0d((void *)NULL, cx, NULL, t100);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tb31k5l794t7p t103;
                            GM_ST(uint32_t, (uint8_t *)&t103 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t103 + 0), ((uint32_t)1ULL));
                            GM_ST(uint64_t, ((uint8_t *)&t103 + 8), t102);
                            gm_tfqmtuprvunod t104;
                            memset(&t104, 0, sizeof t104);
                            GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t104 + 16), t103);
                            gm_tlg23kb3oj23s t105;
                            gm_f_project_6hpd48e_sso7d0d((void *)&t105, (void *)NULL, cx, NULL, &t101, &t104);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t106 = gm_l5;
                            void * t107 = F.l1;
                            gm_tl874t2atnlh3 t108 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t107) + 72));
                            gm_f_load_go4fgkp_sso7d0d((void *)&F.l13, (void *)NULL, cx, NULL, t99, &t105, t106, t108);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb5;
                    }
gm_lb7:;
                    {
                        void * t109 = F.l0;
                        void * t110 = F.l1;
                        gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t109, t110);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 505, 5);
                }
gm_lb5:;
                {
                    gm_t88rcucg1b7uk t111 = gm_l5;
                    gm_tfbnciphf3261 t112;
                    GM_ST(uint32_t, (uint8_t *)&t112 + 4, 0);
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t112 + 0), t111);
                    GM_ST(uint64_t, ((uint8_t *)&t112 + 8), ((uint64_t)0ULL));
                    gm_t7b7esi3n9r90 t113;
                    GM_ST(uint8_t, (uint8_t *)&t113 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t113 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t113 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t113 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t113 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t113 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t113 + 16), t112);
                    F.l19 = t113;
                }
                {
                    {
                        uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                        uint8_t t115 = (uint8_t)(t114 == ((uint8_t)39ULL));
                        if (!t115) {
                            goto gm_lb10;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
                        uint8_t t117 = (uint8_t)(t116 == ((uint8_t)40ULL));
                        if (!t117) {
                            goto gm_lb11;
                        }
                        void * t118 = F.l0;
                        gm_t88rcucg1b7uk t119 = gm_l5;
                        uint32_t t120 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t118, t119);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l20 = t120;
                        {
                            void * t121 = F.l0;
                            uint32_t t122 = gm_l20;
                            gm_t9qkh0rsooc8d t123;
                            GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)1ULL));
                            gm_t88rcucg1b7uk t124 = gm_l5;
                            gm_tfbnciphf3261 t125;
                            GM_ST(uint32_t, (uint8_t *)&t125 + 4, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t125 + 0), t124);
                            GM_ST(uint64_t, ((uint8_t *)&t125 + 8), ((uint64_t)1ULL));
                            gm_ts6oqppjh0ba3 t126;
                            GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t126 + 1), t123);
                            gm_t7b7esi3n9r90 t127 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l13));
                            gm_t7b7esi3n9r90 t128;
                            GM_ST(uint8_t, (uint8_t *)&t128 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t128 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t128 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t128 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t128 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t128 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t128 + 16), t125);
                            gm_t1ctgp8j1v2as t129;
                            GM_ST(uint16_t, (uint8_t *)&t129 + 6, 0);
                            GM_ST(uint64_t, (uint8_t *)&t129 + 8, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t129 + 0), t122);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t129 + 4), t126);
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t129 + 16), t127);
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t129 + 64), t128);
                            void * t130 = F.l1;
                            gm_tl874t2atnlh3 t131 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t130) + 72));
                            gm_t8658kcqovtpe t132;
                            memset(&t132, 0, sizeof t132);
                            GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)3ULL));
                            GM_ST(gm_t1ctgp8j1v2as, ((uint8_t *)&t132 + 16), t129);
                            gm_b0_1 t133 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t121, &t132, t131);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            uint32_t t134 = gm_l20;
                            gm_t7b7esi3n9r90 t135;
                            memset(&t135, 0, sizeof t135);
                            GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)0ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t135 + 16), t134);
                            F.l19 = t135;
                        }
                        goto gm_lb9;
                    }
gm_lb11:;
                    {
                        void * t136 = F.l0;
                        void * t137 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t138, gm_srccujoh2vgr9aq, 527, 29);
                        void * t139 = (void *)(((uint8_t *)t137) + (uintptr_t)((uint64_t)1ULL) * 88);
                        gm_t7b7esi3n9r90 t140;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&t140, (void *)NULL, cx, NULL, t136, t139);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l19 = t140;
                        goto gm_lb9;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 520, 5);
                }
gm_lb9:;
                void * t141 = F.l0;
                void * t142 = F.l1;
                gm_t88rcucg1b7uk t143 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t142));
                uint32_t t144 = gm_f_synthetic_t3b2kd0_sso7d0d((void *)NULL, cx, NULL, t141, t143);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l21 = t144;
                void * t145 = F.l0;
                void * t146 = F.l4;
                void * t147 = (void *)(((uint8_t *)t146) + 8);
                gm_t88rcucg1b7uk t148 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t147);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint32_t t149 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t145, t148);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l22 = t149;
                {
                    void * t150 = F.l0;
                    uint32_t t151 = gm_l22;
                    gm_ts6oqppjh0ba3 t152;
                    GM_ST(uint8_t, (uint8_t *)&t152 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t152 + 0), ((uint8_t)10ULL));
                    gm_t7b7esi3n9r90 t153 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l19));
                    gm_t7b7esi3n9r90 t154 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l13));
                    gm_t1ctgp8j1v2as t155;
                    GM_ST(uint16_t, (uint8_t *)&t155 + 6, 0);
                    GM_ST(uint64_t, (uint8_t *)&t155 + 8, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t155 + 0), t151);
                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t155 + 4), t152);
                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t155 + 16), t153);
                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t155 + 64), t154);
                    void * t156 = F.l1;
                    gm_tl874t2atnlh3 t157 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t156) + 72));
                    gm_t8658kcqovtpe t158;
                    memset(&t158, 0, sizeof t158);
                    GM_ST(uint8_t, ((uint8_t *)&t158 + 0), ((uint8_t)3ULL));
                    GM_ST(gm_t1ctgp8j1v2as, ((uint8_t *)&t158 + 16), t155);
                    gm_b0_1 t159 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t150, &t158, t157);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t160 = F.l0;
                gm_closure t161 = ((gm_closure){(void *)gm_f_fn_8a2c12b, (void *)&F.h, cx});
                gm_b16_8 t162 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t160, t161);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l23 = t162;
                void * t163 = F.l0;
                gm_closure t164 = ((gm_closure){(void *)gm_f_fn_4qu7df3, (void *)&F.h, cx});
                gm_b16_8 t165 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t163, t164);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l24 = t165;
                {
                    void * t166 = F.l0;
                    uint32_t t167 = gm_l22;
                    gm_b16_8 t168 = gm_l23;
                    gm_b16_8 t169 = gm_l24;
                    gm_t7b7esi3n9r90 t170;
                    memset(&t170, 0, sizeof t170);
                    GM_ST(uint8_t, ((uint8_t *)&t170 + 0), ((uint8_t)0ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t170 + 16), t167);
                    gm_t1s3s9ds8udn4 t171;
                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t171 + 0), t170);
                    GM_ST(gm_b16_8, ((uint8_t *)&t171 + 48), t168);
                    GM_ST(gm_b16_8, ((uint8_t *)&t171 + 64), t169);
                    void * t172 = F.l1;
                    gm_tl874t2atnlh3 t173 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t172) + 72));
                    gm_t8658kcqovtpe t174;
                    memset(&t174, 0, sizeof t174);
                    GM_ST(uint8_t, ((uint8_t *)&t174 + 0), ((uint8_t)29ULL));
                    GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t174 + 16), t171);
                    gm_b0_1 t175 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t166, &t174, t173);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t176 = F.l0;
                    uint32_t t177 = F.l21;
                    gm_tlg23kb3oj23s t178;
                    gm_f_local_place_qnf3mb2((void *)&t178, t177);
                    void * t179 = F.l1;
                    gm_t88rcucg1b7uk t180 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t179));
                    void * t181 = F.l1;
                    gm_tl874t2atnlh3 t182 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t181) + 72));
                    gm_f_load_go4fgkp_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t176, &t178, t180, t182);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
                gm_l25 = GM_ZERO(gm_t7b7esi3n9r90);
                goto gm_lb1;
            }
gm_lb2:;
            void * t183 = F.l0;
            void * t184 = F.l1;
            gm_f_escape_avsr9t6_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t183, t184);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
            gm_l25 = GM_ZERO(gm_t7b7esi3n9r90);
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l25), 48);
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
inline __attribute__((aligned(4))) uint32_t gm_f_in_temp_t7gs0ds(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_in_temp_t7gs0ds F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l4; /* x */
    uint32_t gm_l5; /* d */
    GM_STACK_CHECK(&F, 414u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)0ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l4 = t6;
            uint32_t t7 = gm_l4;
            F.ret = t7;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t8 = gm_l0;
    gm_t88rcucg1b7uk t9 = gm_l2;
    uint32_t t10 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t10;
    {
        void * t11 = gm_l0;
        uint32_t t12 = gm_l5;
        gm_t7b7esi3n9r90 t13 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)a1));
        gm_tf4lk4crue8vt t14;
        GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 8, 0);
        GM_ST(uint32_t, ((uint8_t *)&t14 + 0), t12);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t14 + 16), t13);
        gm_tl874t2atnlh3 t15 = gm_l3;
        gm_t8658kcqovtpe t16;
        memset(&t16, 0, sizeof t16);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tf4lk4crue8vt, ((uint8_t *)&t16 + 16), t14);
        gm_b0_1 t17 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t11, &t16, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t18 = gm_l5;
    F.ret = t18;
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
inline __attribute__((aligned(4))) uint32_t gm_f_in_temp_t7gs0ds_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_in_temp_t7gs0ds F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l4; /* x */
    uint32_t gm_l5; /* d */
    GM_STACK_CHECK(&F, 414u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)0ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
            gm_l4 = t6;
            uint32_t t7 = gm_l4;
            F.ret = t7;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t8 = gm_l0;
    gm_t88rcucg1b7uk t9 = gm_l2;
    uint32_t t10 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t10;
    {
        void * t11 = gm_l0;
        uint32_t t12 = gm_l5;
        gm_t7b7esi3n9r90 t13 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)a1));
        gm_tf4lk4crue8vt t14;
        GM_ST(uint32_t, (uint8_t *)&t14 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t14 + 8, 0);
        GM_ST(uint32_t, ((uint8_t *)&t14 + 0), t12);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t14 + 16), t13);
        gm_tl874t2atnlh3 t15 = gm_l3;
        gm_t8658kcqovtpe t16;
        memset(&t16, 0, sizeof t16);
        GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tf4lk4crue8vt, ((uint8_t *)&t16 + 16), t14);
        gm_b0_1 t17 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t11, &t16, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t18 = gm_l5;
    F.ret = t18;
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
__attribute__((aligned(4))) void gm_f_index_place_3gfu5dn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, uint8_t a4) {
    struct gm_fr_index_place_3gfu5dn F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    void * gm_l2; /* base */
    void * gm_l3; /* index */
    uint8_t gm_l4; /* checked */
    void * gm_l5; /* s */
    uint64_t gm_l6; /* esz */
    gm_t88rcucg1b7uk gm_l7; /* usize_ty */
    uint64_t gm_l8; /* len */
    uint8_t gm_l11; /* is_const */
    gm_t88rcucg1b7uk gm_l12; /* elem */
    uint32_t gm_l17; /* t */
    gm_t88rcucg1b7uk gm_l20; /* pointee */
    uint64_t gm_l21; /* len */
    GM_STACK_CHECK(&F, 2877u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tbccvikg6b96e gm_l24;
    gm_tfonjjajjj3jq gm_l25;
    gm_t53at80pfdus3 gm_l26;
    gm_tfonjjajjj3jq gm_l27;
    gm_tfonjjajjj3jq gm_l28;
    gm_tfonjjajjj3jq gm_l29;
    gm_tfonjjajjj3jq gm_l30;
    gm_t53at80pfdus3 gm_l31;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    gm_l5 = t13;
    {
        void * t14 = gm_l5;
        void * t15 = gm_l1;
        gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t15));
        gm_f_layout_a5ovnrm((void *)&gm_l24, (void *)NULL, cx, NULL, t14, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t17 = GM_LD(uint64_t, ((uint8_t *)&gm_l24));
    gm_l6 = t17;
    void * t18 = gm_l5;
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    gm_t88rcucg1b7uk t20 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t20;
    {
        void * t21 = gm_l5;
        void * t22 = (void *)(((uint8_t *)t21) + 8);
        void * t23 = gm_l2;
        gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t23));
        gm_f_kind_jcnt4hm((void *)&gm_l26, t22, GM_CONV(gm_csguankko4lmhd, t24));
    }
    {
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)11ULL));
            if (!t26) {
                goto gm_lb2;
            }
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
            gm_l8 = t27;
            {
                void * t28 = gm_l0;
                void * t29 = gm_l2;
                gm_f_operand_place_cdle4ls((void *)&gm_l27, (void *)NULL, cx, NULL, t28, t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l27))[56] != 0);
            if (t30) {
                memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l27), 56);
            } else {
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
            }
            {
                void * t31 = gm_l0;
                void * t32 = gm_l3;
                gm_f_expr_tp86bm9((void *)&F.l10, (void *)NULL, cx, NULL, t31, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t33 = gm_l4;
            if (t33) {
                void * t34 = gm_l0;
                gm_t88rcucg1b7uk t35 = gm_l7;
                uint64_t t36 = gm_l8;
                gm_tfbnciphf3261 t37;
                GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t37 + 0), t35);
                GM_ST(uint64_t, ((uint8_t *)&t37 + 8), t36);
                void * t38 = gm_l1;
                gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t38) + 72));
                gm_t7b7esi3n9r90 t40;
                GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t40 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t40 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t40 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t40 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t40 + 40, 0);
                GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)1ULL));
                GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t40 + 16), t37);
                gm_b0_1 t41 = gm_f_check_bounds_6f9s0q1((void *)NULL, cx, NULL, t34, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10)), &t40, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                uint64_t t42 = gm_l6;
                gm_t7b7esi3n9r90 t43 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l10));
                gm_t592joge1j4uv t44;
                GM_ST(uint64_t, (uint8_t *)&t44 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t44 + 0), t43);
                GM_ST(uint64_t, ((uint8_t *)&t44 + 48), t42);
                gm_tfqmtuprvunod t45;
                GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t45 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)1ULL));
                GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t45 + 16), t44);
                gm_tlg23kb3oj23s t46;
                gm_f_project_6hpd48e((void *)&t46, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l9)), &t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t46);
                ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                goto gm_fdone;
            }
        }
gm_lb2:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)10ULL));
            if (!t48) {
                goto gm_lb3;
            }
            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 8));
            gm_l11 = t49;
            gm_t88rcucg1b7uk t50 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l26) + 8) + 4));
            gm_l12 = t50;
            {
                void * t51 = gm_l0;
                void * t52 = gm_l2;
                gm_f_operand_place_cdle4ls((void *)&gm_l28, (void *)NULL, cx, NULL, t51, t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l28))[56] != 0);
            if (t53) {
                memmove(((uint8_t *)&F.l13), ((uint8_t *)&gm_l28), 56);
            } else {
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
            }
            {
                void * t54 = gm_l0;
                gm_tb31k5l794t7p t55;
                GM_ST(uint32_t, (uint8_t *)&t55 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t55 + 0), ((uint32_t)0ULL));
                GM_ST(uint64_t, ((uint8_t *)&t55 + 8), ((uint64_t)0ULL));
                gm_tfqmtuprvunod t56;
                memset(&t56, 0, sizeof t56);
                GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t56 + 16), t55);
                gm_tlg23kb3oj23s t57;
                gm_f_project_6hpd48e((void *)&t57, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l13)), &t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t58 = gm_l5;
                void * t59 = (void *)(((uint8_t *)t58) + 8);
                uint8_t t60 = gm_l11;
                gm_t88rcucg1b7uk t61 = gm_l12;
                gm_tbngattl1fo51 t62;
                GM_ST(uint8_t, (uint8_t *)&t62 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t62 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t62 + 0), t60);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t62 + 4), t61);
                gm_t53at80pfdus3 t63;
                memset(&t63, 0, sizeof t63);
                GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)9ULL));
                GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t63 + 8), t62);
                gm_t88rcucg1b7uk t64 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t59, &t63);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t65 = gm_l1;
                gm_tl874t2atnlh3 t66 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t65) + 72));
                gm_f_load_go4fgkp((void *)&F.l14, (void *)NULL, cx, NULL, t54, &t57, t64, t66);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t67 = gm_l0;
                void * t68 = gm_l0;
                gm_tlg23kb3oj23s t69 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l13));
                uint64_t t70 = gm_f_ptr_size_lig81gu((void *)NULL, cx, NULL, t68);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tb31k5l794t7p t71;
                GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t71 + 0), ((uint32_t)1ULL));
                GM_ST(uint64_t, ((uint8_t *)&t71 + 8), t70);
                gm_tfqmtuprvunod t72;
                memset(&t72, 0, sizeof t72);
                GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t72 + 16), t71);
                gm_tlg23kb3oj23s t73;
                gm_f_project_6hpd48e((void *)&t73, (void *)NULL, cx, NULL, &t69, &t72);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t88rcucg1b7uk t74 = gm_l7;
                void * t75 = gm_l1;
                gm_tl874t2atnlh3 t76 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t75) + 72));
                gm_f_load_go4fgkp((void *)&F.l15, (void *)NULL, cx, NULL, t67, &t73, t74, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t77 = gm_l0;
                void * t78 = gm_l3;
                gm_f_expr_tp86bm9((void *)&F.l16, (void *)NULL, cx, NULL, t77, t78);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t79 = gm_l4;
            if (t79) {
                void * t80 = gm_l0;
                void * t81 = gm_l1;
                gm_tl874t2atnlh3 t82 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t81) + 72));
                gm_b0_1 t83 = gm_f_check_bounds_6f9s0q1((void *)NULL, cx, NULL, t80, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l16)), &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l15)), t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                    uint8_t t85 = (uint8_t)(t84 == ((uint8_t)0ULL));
                    if (!t85) {
                        goto gm_lb5;
                    }
                    uint32_t t86 = GM_LD(uint32_t, (((uint8_t *)&F.l14) + 16));
                    gm_l17 = t86;
                    {
                        uint32_t t87 = gm_l17;
                        uint64_t t88 = gm_l6;
                        gm_t7b7esi3n9r90 t89 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l16));
                        gm_t592joge1j4uv t90;
                        GM_ST(uint64_t, (uint8_t *)&t90 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t90 + 0), t89);
                        GM_ST(uint64_t, ((uint8_t *)&t90 + 48), t88);
                        gm_tu78tssgij60g t91;
                        memset(&t91, 0, sizeof t91);
                        GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)4ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t91 + 8), t87);
                        gm_tfqmtuprvunod t92;
                        GM_ST(uint8_t, (uint8_t *)&t92 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t92 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t92 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t92 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t92 + 16), t90);
                        gm_b16_8 t93 = gm_f_one_n667r26((void *)NULL, cx, NULL, &t92);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tlg23kb3oj23s t94;
                        GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t94 + 0), t91);
                        GM_ST(gm_b16_8, ((uint8_t *)&t94 + 40), t93);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t94);
                        ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                        goto gm_fdone;
                    }
                    gm_l29 = GM_ZERO(gm_tfonjjajjj3jq);
                    goto gm_lb4;
                }
gm_lb5:;
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
                gm_l29 = GM_ZERO(gm_tfonjjajjj3jq);
            }
gm_lb4:;
            {
                memmove(((uint8_t *)&gm_l25), ((uint8_t *)&gm_l29), 64);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
            uint8_t t96 = (uint8_t)(t95 == ((uint8_t)9ULL));
            if (!t96) {
                goto gm_lb6;
            }
            {
                void * t97 = gm_l0;
                void * t98 = gm_l2;
                gm_f_expr_tp86bm9((void *)&F.l18, (void *)NULL, cx, NULL, t97, t98);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t99 = gm_l0;
                void * t100 = gm_l3;
                gm_f_expr_tp86bm9((void *)&F.l19, (void *)NULL, cx, NULL, t99, t100);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t101 = gm_l0;
                void * t102 = gm_l2;
                gm_t88rcucg1b7uk t103 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t102));
                void * t104 = gm_l2;
                gm_tl874t2atnlh3 t105 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t104) + 72));
                uint32_t t106 = gm_f_in_temp_t7gs0ds((void *)NULL, cx, NULL, t101, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l18)), t103, t105);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t107 = gm_l6;
                gm_t7b7esi3n9r90 t108 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l19));
                gm_t592joge1j4uv t109;
                GM_ST(uint64_t, (uint8_t *)&t109 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t109 + 0), t108);
                GM_ST(uint64_t, ((uint8_t *)&t109 + 48), t107);
                gm_tu78tssgij60g t110;
                memset(&t110, 0, sizeof t110);
                GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)4ULL));
                GM_ST(uint32_t, ((uint8_t *)&t110 + 8), t106);
                gm_tfqmtuprvunod t111;
                GM_ST(uint8_t, (uint8_t *)&t111 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t111 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t111 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t111 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t111 + 16), t109);
                gm_b16_8 t112 = gm_f_one_n667r26((void *)NULL, cx, NULL, &t111);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tlg23kb3oj23s t113;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t113 + 0), t110);
                GM_ST(gm_b16_8, ((uint8_t *)&t113 + 40), t112);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t113);
                ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                goto gm_fdone;
            }
        }
gm_lb6:;
        {
            uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
            uint8_t t115 = (uint8_t)(t114 == ((uint8_t)8ULL));
            if (!t115) {
                goto gm_lb7;
            }
            gm_t88rcucg1b7uk t116 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l26) + 8) + 4));
            gm_l20 = t116;
            {
                {
                    {
                        void * t117 = gm_l5;
                        void * t118 = (void *)(((uint8_t *)t117) + 8);
                        gm_t88rcucg1b7uk t119 = gm_l20;
                        gm_f_kind_jcnt4hm((void *)&gm_l31, t118, GM_CONV(gm_csguankko4lmhd, t119));
                    }
                    uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)&gm_l31) + 0));
                    uint8_t t121 = (uint8_t)(t120 == ((uint8_t)11ULL));
                    if (!t121) {
                        goto gm_lb9;
                    }
                    uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                    gm_l21 = t122;
                    {
                        void * t123 = gm_l0;
                        void * t124 = gm_l2;
                        gm_f_expr_tp86bm9((void *)&F.l22, (void *)NULL, cx, NULL, t123, t124);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t125 = gm_l0;
                        void * t126 = gm_l3;
                        gm_f_expr_tp86bm9((void *)&F.l23, (void *)NULL, cx, NULL, t125, t126);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t127 = gm_l4;
                    if (t127) {
                        void * t128 = gm_l0;
                        gm_t88rcucg1b7uk t129 = gm_l7;
                        uint64_t t130 = gm_l21;
                        gm_tfbnciphf3261 t131;
                        GM_ST(uint32_t, (uint8_t *)&t131 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t131 + 0), t129);
                        GM_ST(uint64_t, ((uint8_t *)&t131 + 8), t130);
                        void * t132 = gm_l1;
                        gm_tl874t2atnlh3 t133 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t132) + 72));
                        gm_t7b7esi3n9r90 t134;
                        GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t134 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t134 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t134 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t134 + 16), t131);
                        gm_b0_1 t135 = gm_f_check_bounds_6f9s0q1((void *)NULL, cx, NULL, t128, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l23)), &t134, t133);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t136 = gm_l0;
                        void * t137 = gm_l2;
                        gm_t88rcucg1b7uk t138 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t137));
                        void * t139 = gm_l2;
                        gm_tl874t2atnlh3 t140 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t139) + 72));
                        uint32_t t141 = gm_f_in_temp_t7gs0ds((void *)NULL, cx, NULL, t136, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l22)), t138, t140);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t142 = gm_l6;
                        gm_t7b7esi3n9r90 t143 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l23));
                        gm_t592joge1j4uv t144;
                        GM_ST(uint64_t, (uint8_t *)&t144 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t144 + 0), t143);
                        GM_ST(uint64_t, ((uint8_t *)&t144 + 48), t142);
                        gm_tu78tssgij60g t145;
                        memset(&t145, 0, sizeof t145);
                        GM_ST(uint8_t, ((uint8_t *)&t145 + 0), ((uint8_t)4ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t145 + 8), t141);
                        gm_tfqmtuprvunod t146;
                        GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t146 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t146 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t146 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t146 + 16), t144);
                        gm_b16_8 t147 = gm_f_one_n667r26((void *)NULL, cx, NULL, &t146);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tlg23kb3oj23s t148;
                        GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t148 + 0), t145);
                        GM_ST(gm_b16_8, ((uint8_t *)&t148 + 40), t147);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t148);
                        ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                        goto gm_fdone;
                    }
                    gm_l30 = GM_ZERO(gm_tfonjjajjj3jq);
                    goto gm_lb8;
                }
gm_lb9:;
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
                gm_l30 = GM_ZERO(gm_tfonjjajjj3jq);
            }
gm_lb8:;
            memmove(((uint8_t *)&gm_l25), ((uint8_t *)&gm_l30), 64);
            goto gm_lb1;
        }
gm_lb7:;
        {
            memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
            goto gm_fdone;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 643, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l25), 64);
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
__attribute__((aligned(4))) void gm_f_index_place_3gfu5dn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, uint8_t a4) {
    struct gm_fr_index_place_3gfu5dn F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    void * gm_l2; /* base */
    void * gm_l3; /* index */
    uint8_t gm_l4; /* checked */
    void * gm_l5; /* s */
    uint64_t gm_l6; /* esz */
    gm_t88rcucg1b7uk gm_l7; /* usize_ty */
    uint64_t gm_l8; /* len */
    uint8_t gm_l11; /* is_const */
    gm_t88rcucg1b7uk gm_l12; /* elem */
    uint32_t gm_l17; /* t */
    gm_t88rcucg1b7uk gm_l20; /* pointee */
    uint64_t gm_l21; /* len */
    GM_STACK_CHECK(&F, 2877u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tbccvikg6b96e gm_l24;
    gm_tfonjjajjj3jq gm_l25;
    gm_t53at80pfdus3 gm_l26;
    gm_tfonjjajjj3jq gm_l27;
    gm_tfonjjajjj3jq gm_l28;
    gm_tfonjjajjj3jq gm_l29;
    gm_tfonjjajjj3jq gm_l30;
    gm_t53at80pfdus3 gm_l31;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    gm_l5 = t13;
    {
        void * t14 = gm_l5;
        void * t15 = gm_l1;
        gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t15));
        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l24, (void *)NULL, cx, NULL, t14, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t17 = GM_LD(uint64_t, ((uint8_t *)&gm_l24));
    gm_l6 = t17;
    void * t18 = gm_l5;
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    gm_t88rcucg1b7uk t20 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t20;
    {
        void * t21 = gm_l5;
        void * t22 = (void *)(((uint8_t *)t21) + 8);
        void * t23 = gm_l2;
        gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t23));
        gm_f_kind_jcnt4hm((void *)&gm_l26, t22, GM_CONV(gm_csguankko4lmhd, t24));
    }
    {
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)11ULL));
            if (!t26) {
                goto gm_lb2;
            }
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
            gm_l8 = t27;
            {
                void * t28 = gm_l0;
                void * t29 = gm_l2;
                gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t28, t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l27))[56] != 0);
            if (t30) {
                memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l27), 56);
            } else {
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
            }
            {
                void * t31 = gm_l0;
                void * t32 = gm_l3;
                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l10, (void *)NULL, cx, NULL, t31, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t33 = gm_l4;
            if (t33) {
                void * t34 = gm_l0;
                gm_t88rcucg1b7uk t35 = gm_l7;
                uint64_t t36 = gm_l8;
                gm_tfbnciphf3261 t37;
                GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t37 + 0), t35);
                GM_ST(uint64_t, ((uint8_t *)&t37 + 8), t36);
                void * t38 = gm_l1;
                gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t38) + 72));
                gm_t7b7esi3n9r90 t40;
                GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t40 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t40 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t40 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t40 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t40 + 40, 0);
                GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)1ULL));
                GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t40 + 16), t37);
                gm_b0_1 t41 = gm_f_check_bounds_6f9s0q1_sso7d0d((void *)NULL, cx, NULL, t34, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10)), &t40, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                uint64_t t42 = gm_l6;
                gm_t7b7esi3n9r90 t43 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l10));
                gm_t592joge1j4uv t44;
                GM_ST(uint64_t, (uint8_t *)&t44 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t44 + 0), t43);
                GM_ST(uint64_t, ((uint8_t *)&t44 + 48), t42);
                gm_tfqmtuprvunod t45;
                GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t45 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)1ULL));
                GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t45 + 16), t44);
                gm_tlg23kb3oj23s t46;
                gm_f_project_6hpd48e_sso7d0d((void *)&t46, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l9)), &t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t46);
                ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                goto gm_fdone;
            }
        }
gm_lb2:;
        {
            uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)10ULL));
            if (!t48) {
                goto gm_lb3;
            }
            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 8));
            gm_l11 = t49;
            gm_t88rcucg1b7uk t50 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l26) + 8) + 4));
            gm_l12 = t50;
            {
                void * t51 = gm_l0;
                void * t52 = gm_l2;
                gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l28, (void *)NULL, cx, NULL, t51, t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l28))[56] != 0);
            if (t53) {
                memmove(((uint8_t *)&F.l13), ((uint8_t *)&gm_l28), 56);
            } else {
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
            }
            {
                void * t54 = gm_l0;
                gm_tb31k5l794t7p t55;
                GM_ST(uint32_t, (uint8_t *)&t55 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t55 + 0), ((uint32_t)0ULL));
                GM_ST(uint64_t, ((uint8_t *)&t55 + 8), ((uint64_t)0ULL));
                gm_tfqmtuprvunod t56;
                memset(&t56, 0, sizeof t56);
                GM_ST(uint8_t, ((uint8_t *)&t56 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t56 + 16), t55);
                gm_tlg23kb3oj23s t57;
                gm_f_project_6hpd48e_sso7d0d((void *)&t57, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l13)), &t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t58 = gm_l5;
                void * t59 = (void *)(((uint8_t *)t58) + 8);
                uint8_t t60 = gm_l11;
                gm_t88rcucg1b7uk t61 = gm_l12;
                gm_tbngattl1fo51 t62;
                GM_ST(uint8_t, (uint8_t *)&t62 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t62 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t62 + 0), t60);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t62 + 4), t61);
                gm_t53at80pfdus3 t63;
                memset(&t63, 0, sizeof t63);
                GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)9ULL));
                GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t63 + 8), t62);
                gm_t88rcucg1b7uk t64 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t59, &t63);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t65 = gm_l1;
                gm_tl874t2atnlh3 t66 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t65) + 72));
                gm_f_load_go4fgkp_sso7d0d((void *)&F.l14, (void *)NULL, cx, NULL, t54, &t57, t64, t66);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t67 = gm_l0;
                void * t68 = gm_l0;
                gm_tlg23kb3oj23s t69 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l13));
                uint64_t t70 = gm_f_ptr_size_lig81gu_sso7d0d((void *)NULL, cx, NULL, t68);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tb31k5l794t7p t71;
                GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t71 + 0), ((uint32_t)1ULL));
                GM_ST(uint64_t, ((uint8_t *)&t71 + 8), t70);
                gm_tfqmtuprvunod t72;
                memset(&t72, 0, sizeof t72);
                GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t72 + 16), t71);
                gm_tlg23kb3oj23s t73;
                gm_f_project_6hpd48e_sso7d0d((void *)&t73, (void *)NULL, cx, NULL, &t69, &t72);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t88rcucg1b7uk t74 = gm_l7;
                void * t75 = gm_l1;
                gm_tl874t2atnlh3 t76 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t75) + 72));
                gm_f_load_go4fgkp_sso7d0d((void *)&F.l15, (void *)NULL, cx, NULL, t67, &t73, t74, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t77 = gm_l0;
                void * t78 = gm_l3;
                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l16, (void *)NULL, cx, NULL, t77, t78);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t79 = gm_l4;
            if (t79) {
                void * t80 = gm_l0;
                void * t81 = gm_l1;
                gm_tl874t2atnlh3 t82 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t81) + 72));
                gm_b0_1 t83 = gm_f_check_bounds_6f9s0q1_sso7d0d((void *)NULL, cx, NULL, t80, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l16)), &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l15)), t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                    uint8_t t85 = (uint8_t)(t84 == ((uint8_t)0ULL));
                    if (!t85) {
                        goto gm_lb5;
                    }
                    uint32_t t86 = GM_LD(uint32_t, (((uint8_t *)&F.l14) + 16));
                    gm_l17 = t86;
                    {
                        uint32_t t87 = gm_l17;
                        uint64_t t88 = gm_l6;
                        gm_t7b7esi3n9r90 t89 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l16));
                        gm_t592joge1j4uv t90;
                        GM_ST(uint64_t, (uint8_t *)&t90 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t90 + 0), t89);
                        GM_ST(uint64_t, ((uint8_t *)&t90 + 48), t88);
                        gm_tu78tssgij60g t91;
                        memset(&t91, 0, sizeof t91);
                        GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)4ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t91 + 8), t87);
                        gm_tfqmtuprvunod t92;
                        GM_ST(uint8_t, (uint8_t *)&t92 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t92 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t92 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t92 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)2ULL));
                        GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t92 + 16), t90);
                        gm_b16_8 t93 = gm_f_one_n667r26_sso7d0d((void *)NULL, cx, NULL, &t92);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tlg23kb3oj23s t94;
                        GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t94 + 0), t91);
                        GM_ST(gm_b16_8, ((uint8_t *)&t94 + 40), t93);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t94);
                        ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                        goto gm_fdone;
                    }
                    gm_l29 = GM_ZERO(gm_tfonjjajjj3jq);
                    goto gm_lb4;
                }
gm_lb5:;
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
                gm_l29 = GM_ZERO(gm_tfonjjajjj3jq);
            }
gm_lb4:;
            {
                memmove(((uint8_t *)&gm_l25), ((uint8_t *)&gm_l29), 64);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
            uint8_t t96 = (uint8_t)(t95 == ((uint8_t)9ULL));
            if (!t96) {
                goto gm_lb6;
            }
            {
                void * t97 = gm_l0;
                void * t98 = gm_l2;
                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l18, (void *)NULL, cx, NULL, t97, t98);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t99 = gm_l0;
                void * t100 = gm_l3;
                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l19, (void *)NULL, cx, NULL, t99, t100);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t101 = gm_l0;
                void * t102 = gm_l2;
                gm_t88rcucg1b7uk t103 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t102));
                void * t104 = gm_l2;
                gm_tl874t2atnlh3 t105 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t104) + 72));
                uint32_t t106 = gm_f_in_temp_t7gs0ds_sso7d0d((void *)NULL, cx, NULL, t101, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l18)), t103, t105);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t107 = gm_l6;
                gm_t7b7esi3n9r90 t108 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l19));
                gm_t592joge1j4uv t109;
                GM_ST(uint64_t, (uint8_t *)&t109 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t109 + 0), t108);
                GM_ST(uint64_t, ((uint8_t *)&t109 + 48), t107);
                gm_tu78tssgij60g t110;
                memset(&t110, 0, sizeof t110);
                GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)4ULL));
                GM_ST(uint32_t, ((uint8_t *)&t110 + 8), t106);
                gm_tfqmtuprvunod t111;
                GM_ST(uint8_t, (uint8_t *)&t111 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t111 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t111 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t111 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t111 + 16), t109);
                gm_b16_8 t112 = gm_f_one_n667r26_sso7d0d((void *)NULL, cx, NULL, &t111);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tlg23kb3oj23s t113;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t113 + 0), t110);
                GM_ST(gm_b16_8, ((uint8_t *)&t113 + 40), t112);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t113);
                ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                goto gm_fdone;
            }
        }
gm_lb6:;
        {
            uint8_t t114 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
            uint8_t t115 = (uint8_t)(t114 == ((uint8_t)8ULL));
            if (!t115) {
                goto gm_lb7;
            }
            gm_t88rcucg1b7uk t116 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l26) + 8) + 4));
            gm_l20 = t116;
            {
                {
                    {
                        void * t117 = gm_l5;
                        void * t118 = (void *)(((uint8_t *)t117) + 8);
                        gm_t88rcucg1b7uk t119 = gm_l20;
                        gm_f_kind_jcnt4hm((void *)&gm_l31, t118, GM_CONV(gm_csguankko4lmhd, t119));
                    }
                    uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)&gm_l31) + 0));
                    uint8_t t121 = (uint8_t)(t120 == ((uint8_t)11ULL));
                    if (!t121) {
                        goto gm_lb9;
                    }
                    uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                    gm_l21 = t122;
                    {
                        void * t123 = gm_l0;
                        void * t124 = gm_l2;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l22, (void *)NULL, cx, NULL, t123, t124);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t125 = gm_l0;
                        void * t126 = gm_l3;
                        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l23, (void *)NULL, cx, NULL, t125, t126);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t127 = gm_l4;
                    if (t127) {
                        void * t128 = gm_l0;
                        gm_t88rcucg1b7uk t129 = gm_l7;
                        uint64_t t130 = gm_l21;
                        gm_tfbnciphf3261 t131;
                        GM_ST(uint32_t, (uint8_t *)&t131 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t131 + 0), t129);
                        GM_ST(uint64_t, ((uint8_t *)&t131 + 8), t130);
                        void * t132 = gm_l1;
                        gm_tl874t2atnlh3 t133 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t132) + 72));
                        gm_t7b7esi3n9r90 t134;
                        GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t134 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t134 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t134 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t134 + 16), t131);
                        gm_b0_1 t135 = gm_f_check_bounds_6f9s0q1_sso7d0d((void *)NULL, cx, NULL, t128, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l23)), &t134, t133);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t136 = gm_l0;
                        void * t137 = gm_l2;
                        gm_t88rcucg1b7uk t138 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t137));
                        void * t139 = gm_l2;
                        gm_tl874t2atnlh3 t140 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t139) + 72));
                        uint32_t t141 = gm_f_in_temp_t7gs0ds_sso7d0d((void *)NULL, cx, NULL, t136, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l22)), t138, t140);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t142 = gm_l6;
                        gm_t7b7esi3n9r90 t143 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l23));
                        gm_t592joge1j4uv t144;
                        GM_ST(uint64_t, (uint8_t *)&t144 + 56, 0);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t144 + 0), t143);
                        GM_ST(uint64_t, ((uint8_t *)&t144 + 48), t142);
                        gm_tu78tssgij60g t145;
                        memset(&t145, 0, sizeof t145);
                        GM_ST(uint8_t, ((uint8_t *)&t145 + 0), ((uint8_t)4ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t145 + 8), t141);
                        gm_tfqmtuprvunod t146;
                        GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t146 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t146 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t146 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_t592joge1j4uv, ((uint8_t *)&t146 + 16), t144);
                        gm_b16_8 t147 = gm_f_one_n667r26_sso7d0d((void *)NULL, cx, NULL, &t146);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tlg23kb3oj23s t148;
                        GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t148 + 0), t145);
                        GM_ST(gm_b16_8, ((uint8_t *)&t148 + 40), t147);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t148);
                        ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                        goto gm_fdone;
                    }
                    gm_l30 = GM_ZERO(gm_tfonjjajjj3jq);
                    goto gm_lb8;
                }
gm_lb9:;
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
                gm_l30 = GM_ZERO(gm_tfonjjajjj3jq);
            }
gm_lb8:;
            memmove(((uint8_t *)&gm_l25), ((uint8_t *)&gm_l30), 64);
            goto gm_lb1;
        }
gm_lb7:;
        {
            memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
            goto gm_fdone;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 643, 5);
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l25), 64);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_bits_pbijkuf(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_bits_pbijkuf F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint32_t gm_l2; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l4;
    gm_t53at80pfdus3 gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    {
        {
            void * t9 = gm_l0;
            void * t10 = GM_LD(void *, ((uint8_t *)t9));
            void * t11 = (void *)(((uint8_t *)t10) + 8);
            gm_t88rcucg1b7uk t12 = gm_l1;
            gm_f_kind_jcnt4hm((void *)&gm_l5, t11, GM_CONV(gm_csguankko4lmhd, t12));
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)17ULL));
            if (!t14) {
                goto gm_lb2;
            }
            uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 8));
            gm_l2 = t15;
            {
                {
                    void * t16 = gm_l0;
                    void * t17 = GM_LD(void *, ((uint8_t *)t16));
                    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 1144));
                    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 1144) + 8));
                    uint32_t t20 = gm_l2;
                    if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srccujoh2vgr9aq, 634, 21);
                    uint8_t t21 = GM_LD(uint8_t, (((((uint8_t *)t18) + (uintptr_t)t20 * 208) + 24) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
                    if (!t22) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&F.l3), (((((uint8_t *)t18) + (uintptr_t)t20 * 208) + 24) + 8), 48);
                    {
                        {
                            uint8_t t23 = (uint8_t)(((((uint8_t *)&F.l3) + 40))[4] != 0);
                            if (t23) {
                                goto gm_lb6;
                            }
                            gm_l7 = ((uint8_t)0);
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            gm_l7 = ((uint8_t)1);
                            goto gm_lb5;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 635, 12);
                    }
gm_lb5:;
                    uint8_t t24 = gm_l7;
                    F.ret = t24;
                    goto gm_fret;
                    gm_l6 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb4:;
                F.ret = ((uint8_t)0);
                goto gm_fret;
                gm_l6 = ((uint8_t)0);
            }
gm_lb3:;
            uint8_t t25 = gm_l6;
            gm_l4 = t25;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l4 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t26 = gm_l4;
    F.ret = t26;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_place_expr_6llket3(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_place_expr_6llket3 F;
    void * gm_l0; /* s */
    void * gm_l1; /* e */
    void * gm_l2; /* base */
    void * gm_l3; /* base */
    GM_STACK_CHECK(&F, 198u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    gm_t53at80pfdus3 gm_l7;
    void * t16 = gm_l1;
    {
        {
            {
                {
                    uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t18 = (uint8_t)(t17 == ((uint8_t)15ULL));
                    if (!t18) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t20 = (uint8_t)(t19 == ((uint8_t)16ULL));
                    if (!t20) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)17ULL));
                    if (!t22) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)18ULL));
                    if (!t24) {
                        goto gm_lb7;
                    }
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)14ULL));
                    if (!t26) {
                        goto gm_lb8;
                    }
                    goto gm_lb3;
                }
gm_lb8:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)19ULL));
            if (!t28) {
                goto gm_lb9;
            }
            void * t29 = GM_LD(void *, ((((uint8_t *)t16) + 8) + 8));
            gm_l2 = t29;
            void * t30 = gm_l0;
            void * t31 = gm_l2;
            uint8_t t32 = gm_f_is_place_expr_6llket3(t30, t31);
            gm_l4 = t32;
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)20ULL));
            if (!t34) {
                goto gm_lb10;
            }
            void * t35 = GM_LD(void *, ((((uint8_t *)t16) + 8) + 8));
            gm_l3 = t35;
            void * t36 = gm_l0;
            void * t37 = (void *)(((uint8_t *)t36) + 8);
            void * t38 = gm_l3;
            gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t38));
            gm_f_kind_jcnt4hm((void *)&gm_l7, t37, GM_CONV(gm_csguankko4lmhd, t39));
            {
                {
                    uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t41 = (uint8_t)(t40 == ((uint8_t)11ULL));
                    if (!t41) {
                        goto gm_lb12;
                    }
                    gm_l6 = ((uint8_t)1);
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    gm_l6 = ((uint8_t)0);
                    goto gm_lb11;
                }
gm_lb13:;
                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 621, 30);
            }
gm_lb11:;
            uint8_t t42 = gm_l6;
            if (t42) {
                void * t43 = gm_l0;
                void * t44 = gm_l3;
                uint8_t t45 = gm_f_is_place_expr_6llket3(t43, t44);
                gm_l5 = t45;
            } else {
                gm_l5 = ((uint8_t)1);
            }
            uint8_t t46 = gm_l5;
            gm_l4 = t46;
            goto gm_lb1;
        }
gm_lb10:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 618, 58);
    }
gm_lb1:;
    uint8_t t47 = gm_l4;
    F.ret = t47;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint32_t gm_f_label_3373lil(void * a0);
inline __attribute__((aligned(4))) void gm_f_load_go4fgkp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_load_go4fgkp F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l4; /* d */
    GM_STACK_CHECK(&F, 400u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    uint32_t t4 = gm_f_temp_lneuo24((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t4;
    {
        void * t5 = gm_l0;
        uint32_t t6 = gm_l4;
        gm_tlg23kb3oj23s t7 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l1));
        gm_tlpcrb3vu6o2d t8;
        GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t8 + 0), t6);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t8 + 8), t7);
        gm_tl874t2atnlh3 t9 = gm_l3;
        gm_t8658kcqovtpe t10;
        memset(&t10, 0, sizeof t10);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tlpcrb3vu6o2d, ((uint8_t *)&t10 + 16), t8);
        gm_b0_1 t11 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t5, &t10, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint32_t t12 = gm_l4;
        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t12);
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
inline __attribute__((aligned(4))) void gm_f_load_go4fgkp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_load_go4fgkp F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l4; /* d */
    GM_STACK_CHECK(&F, 400u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    uint32_t t4 = gm_f_temp_lneuo24_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t4;
    {
        void * t5 = gm_l0;
        uint32_t t6 = gm_l4;
        gm_tlg23kb3oj23s t7 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l1));
        gm_tlpcrb3vu6o2d t8;
        GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t8 + 0), t6);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t8 + 8), t7);
        gm_tl874t2atnlh3 t9 = gm_l3;
        gm_t8658kcqovtpe t10;
        memset(&t10, 0, sizeof t10);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tlpcrb3vu6o2d, ((uint8_t *)&t10 + 16), t8);
        gm_b0_1 t11 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t5, &t10, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint32_t t12 = gm_l4;
        memset(&(*(gm_t7b7esi3n9r90 *)gm_out), 0, sizeof (*(gm_t7b7esi3n9r90 *)gm_out));
        GM_ST(uint8_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t7b7esi3n9r90 *)gm_out) + 16), t12);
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
extern __attribute__((aligned(4))) void gm_f_local_place_qnf3mb2(void *gm_out, uint32_t a0);
__attribute__((aligned(4))) gm_tlg23kb3oj23s gm_f_local_place_qnf3mb2_c(uint32_t a0) { gm_tlg23kb3oj23s gm_r; gm_f_local_place_qnf3mb2(&gm_r, a0); return gm_r; }
inline __attribute__((aligned(4))) void gm_f_logic_9o6bp90(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, void * a3, void * a4) {
    struct gm_fr_logic_9o6bp90 F;
    void * gm_l3; /* l */
    gm_b16_8 gm_l7; /* rest */
    gm_b16_8 gm_l8; /* decided */
    GM_STACK_CHECK(&F, 1069u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    F.l4 = a4;
    void * t2 = F.l0;
    void * t3 = F.l1;
    gm_t88rcucg1b7uk t4 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t3));
    uint32_t t5 = gm_f_synthetic_t3b2kd0((void *)NULL, cx, NULL, t2, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t5;
    {
        void * t6 = F.l0;
        void * t7 = gm_l3;
        gm_f_expr_tp86bm9((void *)&F.l6, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t8 = F.l0;
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_cr10fsl, (void *)&F.h, cx});
    gm_b16_8 t10 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t10;
    void * t11 = F.l0;
    gm_closure t12 = ((gm_closure){(void *)gm_f_fn_qp0voj9, (void *)&F.h, cx});
    gm_b16_8 t13 = gm_f_region_q7ivn7p((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t13;
    uint8_t t14 = F.l2;
    if (t14) {
        void * t15 = F.l0;
        gm_b16_8 t16 = gm_l7;
        gm_b16_8 t17 = gm_l8;
        gm_t7b7esi3n9r90 t18 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l6));
        gm_t1s3s9ds8udn4 t19;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t19 + 0), t18);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 48), t16);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 64), t17);
        void * t20 = F.l1;
        gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t20) + 72));
        gm_t8658kcqovtpe t22;
        memset(&t22, 0, sizeof t22);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)29ULL));
        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t22 + 16), t19);
        gm_b0_1 t23 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t15, &t22, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t24 = F.l0;
        gm_b16_8 t25 = gm_l8;
        gm_b16_8 t26 = gm_l7;
        gm_t7b7esi3n9r90 t27 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l6));
        gm_t1s3s9ds8udn4 t28;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t28 + 0), t27);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 48), t25);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 64), t26);
        void * t29 = F.l1;
        gm_tl874t2atnlh3 t30 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t29) + 72));
        gm_t8658kcqovtpe t31;
        memset(&t31, 0, sizeof t31);
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)29ULL));
        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t31 + 16), t28);
        gm_b0_1 t32 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t24, &t31, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t33 = F.l0;
        uint32_t t34 = F.l5;
        gm_tlg23kb3oj23s t35;
        gm_f_local_place_qnf3mb2((void *)&t35, t34);
        void * t36 = F.l1;
        gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t36));
        void * t38 = F.l1;
        gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t38) + 72));
        gm_f_load_go4fgkp((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t33, &t35, t37, t39);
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
inline __attribute__((aligned(4))) void gm_f_logic_9o6bp90_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, void * a3, void * a4) {
    struct gm_fr_logic_9o6bp90 F;
    void * gm_l3; /* l */
    gm_b16_8 gm_l7; /* rest */
    gm_b16_8 gm_l8; /* decided */
    GM_STACK_CHECK(&F, 1069u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    F.l4 = a4;
    void * t2 = F.l0;
    void * t3 = F.l1;
    gm_t88rcucg1b7uk t4 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t3));
    uint32_t t5 = gm_f_synthetic_t3b2kd0_sso7d0d((void *)NULL, cx, NULL, t2, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t5;
    {
        void * t6 = F.l0;
        void * t7 = gm_l3;
        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l6, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t8 = F.l0;
    gm_closure t9 = ((gm_closure){(void *)gm_f_fn_cr10fsl, (void *)&F.h, cx});
    gm_b16_8 t10 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t10;
    void * t11 = F.l0;
    gm_closure t12 = ((gm_closure){(void *)gm_f_fn_qp0voj9, (void *)&F.h, cx});
    gm_b16_8 t13 = gm_f_region_q7ivn7p_sso7d0d((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l8 = t13;
    uint8_t t14 = F.l2;
    if (t14) {
        void * t15 = F.l0;
        gm_b16_8 t16 = gm_l7;
        gm_b16_8 t17 = gm_l8;
        gm_t7b7esi3n9r90 t18 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l6));
        gm_t1s3s9ds8udn4 t19;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t19 + 0), t18);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 48), t16);
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 64), t17);
        void * t20 = F.l1;
        gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t20) + 72));
        gm_t8658kcqovtpe t22;
        memset(&t22, 0, sizeof t22);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)29ULL));
        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t22 + 16), t19);
        gm_b0_1 t23 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t15, &t22, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        void * t24 = F.l0;
        gm_b16_8 t25 = gm_l8;
        gm_b16_8 t26 = gm_l7;
        gm_t7b7esi3n9r90 t27 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l6));
        gm_t1s3s9ds8udn4 t28;
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t28 + 0), t27);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 48), t25);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 64), t26);
        void * t29 = F.l1;
        gm_tl874t2atnlh3 t30 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t29) + 72));
        gm_t8658kcqovtpe t31;
        memset(&t31, 0, sizeof t31);
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)29ULL));
        GM_ST(gm_t1s3s9ds8udn4, ((uint8_t *)&t31 + 16), t28);
        gm_b0_1 t32 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t24, &t31, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t33 = F.l0;
        uint32_t t34 = F.l5;
        gm_tlg23kb3oj23s t35;
        gm_f_local_place_qnf3mb2((void *)&t35, t34);
        void * t36 = F.l1;
        gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t36));
        void * t38 = F.l1;
        gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t38) + 72));
        gm_f_load_go4fgkp_sso7d0d((void *)&(*(gm_t7b7esi3n9r90 *)gm_out), (void *)NULL, cx, NULL, t33, &t35, t37, t39);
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
__attribute__((aligned(4))) void gm_f_lower_rh7s5j6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_lower_rh7s5j6 F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* s */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    gm_tbccvikg6b96e gm_l9; /* lay */
    gm_t88rcucg1b7uk gm_l10; /* ret */
    void * gm_l11; /* b */
    GM_STACK_CHECK(&F, 1632u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tv6kfc58ckdtk gm_l14;
    uint8_t gm_l15;
    gm_tf5srh4mp4b3i gm_l16;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    gm_l2 = t13;
    {
        void * t14 = gm_l2;
        uint32_t t15 = gm_l1;
        gm_f_def_of_m512sbu((void *)&F.l3, t14, t15);
    }
    {
        void * t16 = gm_l2;
        uint32_t t17 = gm_l1;
        gm_trqfvmjtt4sij t18;
        gm_f_list_a3ut5mo((void *)&t18, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t19;
        gm_f_list_nof7vfj((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t20;
        gm_f_list_0ngbo25((void *)&t20, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t21;
        gm_f_list_gaq8h4q((void *)&t21, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t22;
        gm_f_list_rb5mlsd((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t5lf9i3n1r3co t23;
        memset(&t23, 0, sizeof t23);
        gm_tl905bk085r8i t24;
        GM_ST(uint32_t, (uint8_t *)&t24 + 12, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 140, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 188, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 236, 0);
        GM_ST(uint8_t, (uint8_t *)&t24 + 265, 0);
        GM_ST(uint16_t, (uint8_t *)&t24 + 266, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 268, 0);
        GM_ST(void *, ((uint8_t *)&t24 + 0), t16);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 8), t17);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t24 + 16), t18);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t24 + 56), t19);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t24 + 96), t20);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 136), ((uint32_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t24 + 144), t21);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 184), ((uint32_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t24 + 192), t22);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 232), ((uint32_t)0ULL));
        GM_ST(gm_t5lf9i3n1r3co, ((uint8_t *)&t24 + 240), t23);
        GM_ST(uint8_t, ((uint8_t *)&t24 + 264), ((uint8_t)0));
        F.l4 = t24;
    }
    gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 24));
    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
    gm_l5 = t26;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t27 = gm_l6;
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t29 = (t27 < t28);
            if (!t29) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t30 = gm_l6;
                    void * t31 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t33 = gm_l6;
                    gm_tmb01slovb6mb t34 = GM_LD(gm_tmb01slovb6mb, (((uint8_t *)t31) + (uintptr_t)t33 * 40));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l14 + 0), t30);
                    GM_ST(gm_tmb01slovb6mb, ((uint8_t *)&gm_l14 + 8), t34);
                }
                {
                    {
                        uint64_t t35 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                        gm_l7 = t35;
                        {
                            memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l14) + 8), 40);
                        }
                        {
                            void * t36 = gm_l2;
                            gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l8) + 16));
                            gm_f_layout_a5ovnrm((void *)&gm_l9, (void *)NULL, cx, NULL, t36, t37);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t38 = (void *)(((uint8_t *)&F.l4) + 16);
                            gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l8) + 16));
                            uint64_t t40 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                            gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 8));
                            gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
                            uint64_t t44 = gm_l7;
                            if (!((uint64_t)(t44) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 32, 101);
                            uint32_t t45 = (uint32_t)t44;
                            gm_tf5srh4mp4b3i t46 = gm_f_index_of_41b084m(t43, t45);
                            gm_l16 = t46;
                            {
                                {
                                    uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
                                    if (t47) {
                                        goto gm_lb7;
                                    }
                                    gm_l15 = ((uint8_t)0);
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    gm_l15 = ((uint8_t)1);
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 32, 81);
                            }
gm_lb6:;
                            uint8_t t48 = gm_l15;
                            gm_t0o0svomecjg6 t49;
                            GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t49 + 28, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t49 + 0), t39);
                            GM_ST(uint64_t, ((uint8_t *)&t49 + 8), t40);
                            GM_ST(uint64_t, ((uint8_t *)&t49 + 16), t41);
                            GM_ST(uint8_t, ((uint8_t *)&t49 + 24), t48);
                            GM_ST(uint8_t, ((uint8_t *)&t49 + 25), ((uint8_t)0));
                            GM_ST(uint8_t, ((uint8_t *)&t49 + 26), ((uint8_t)0));
                            GM_ST(uint8_t, ((uint8_t *)&t49 + 27), ((uint8_t)0));
                            gm_b0_1 t50 = gm_f_push_u8i76or((void *)NULL, cx, NULL, t38, &t49);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 30, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t51 = gm_l6;
            uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t52;
        }
    }
gm_lb1:;
    void * t53 = gm_l0;
    uint32_t t54 = gm_l1;
    uint32_t t55 = gm_l1;
    gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 16));
    gm_f_mark_captured_lpp77bm(t53, t54, ((uint32_t)1ULL), t55, t56);
    void * t57 = gm_l2;
    void * t58 = GM_LD(void *, (((uint8_t *)t57) + 400));
    uint64_t t59 = GM_LD(uint64_t, ((((uint8_t *)t57) + 400) + 8));
    uint32_t t60 = gm_l1;
    if ((uintptr_t)t60 >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)t60, t59, gm_srccujoh2vgr9aq, 35, 12);
    gm_t88rcucg1b7uk t61 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t58) + (uintptr_t)t60 * 200) + 56));
    gm_l10 = t61;
    {
        {
            uint8_t t62 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l3) + 40)) != 0);
            if (!t62) {
                goto gm_lb10;
            }
            void * t63 = GM_LD(void *, (((uint8_t *)&F.l3) + 40));
            gm_l11 = t63;
            void * t64 = (void *)((uint8_t *)&F.l4);
            void * t65 = gm_l11;
            gm_f_expr_tp86bm9((void *)&F.l12, (void *)NULL, cx, NULL, t64, t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t66 = (void *)((uint8_t *)&F.l4);
            void * t67 = gm_l11;
            uint8_t t68 = gm_f_diverges_p3okmol(t66, t67);
            uint8_t t69 = (uint8_t)!t68;
            if (t69) {
                void * t70 = (void *)((uint8_t *)&F.l4);
                gm_t7b7esi3n9r90 t71 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l12));
                gm_tf8kfhcnval78 t72;
                GM_ST(uint8_t, (uint8_t *)&t72 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&t72 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&t72 + 52, 0);
                GM_ST(uint64_t, (uint8_t *)&t72 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t72), t71);
                ((uint8_t *)&t72)[48] = 1;
                void * t73 = gm_l11;
                gm_tl874t2atnlh3 t74 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t73) + 72));
                gm_t8658kcqovtpe t75;
                memset(&t75, 0, sizeof t75);
                GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)32ULL));
                GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t75 + 16), t72);
                gm_b0_1 t76 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t70, &t75, t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb9;
        }
gm_lb10:;
    }
gm_lb9:;
    {
        uint32_t t77 = gm_l1;
        gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 16));
        gm_b16_8 t79 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 56));
        gm_t88rcucg1b7uk t80 = gm_l10;
        gm_b16_8 t81 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 96));
        uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 136));
        gm_b16_8 t83 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 144));
        uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 184));
        gm_tqh25f25b69k5 t85;
        GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t85 + 44, 0);
        GM_ST(uint32_t, (uint8_t *)&t85 + 68, 0);
        GM_ST(uint32_t, (uint8_t *)&t85 + 92, 0);
        GM_ST(uint32_t, ((uint8_t *)&t85 + 0), t77);
        GM_ST(gm_b16_8, ((uint8_t *)&t85 + 8), t78);
        GM_ST(gm_b16_8, ((uint8_t *)&t85 + 24), t79);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t85 + 40), t80);
        GM_ST(gm_b16_8, ((uint8_t *)&t85 + 48), t81);
        GM_ST(uint32_t, ((uint8_t *)&t85 + 64), t82);
        GM_ST(gm_b16_8, ((uint8_t *)&t85 + 72), t83);
        GM_ST(uint32_t, ((uint8_t *)&t85 + 88), t84);
        F.l13 = t85;
    }
    uint32_t t86 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 232));
    uint8_t t87 = (t86 > ((uint32_t)0ULL));
    if (t87) {
        void * t88 = gm_l2;
        void * t89 = (void *)((uint8_t *)&F.l13);
        uint32_t t90 = gm_f_elide_checks_s9bgk65((void *)NULL, cx, NULL, t88, t89);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l13), 96);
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
__attribute__((aligned(4))) void gm_f_lower_rh7s5j6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_lower_rh7s5j6 F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* s */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    gm_tbccvikg6b96e gm_l9; /* lay */
    gm_t88rcucg1b7uk gm_l10; /* ret */
    void * gm_l11; /* b */
    GM_STACK_CHECK(&F, 1632u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tv6kfc58ckdtk gm_l14;
    uint8_t gm_l15;
    gm_tf5srh4mp4b3i gm_l16;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    gm_l2 = t13;
    {
        void * t14 = gm_l2;
        uint32_t t15 = gm_l1;
        gm_f_def_of_m512sbu((void *)&F.l3, t14, t15);
    }
    {
        void * t16 = gm_l2;
        uint32_t t17 = gm_l1;
        gm_trqfvmjtt4sij t18;
        gm_f_list_a3ut5mo_sso7d0d((void *)&t18, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t19;
        gm_f_list_nof7vfj_sso7d0d((void *)&t19, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t20;
        gm_f_list_0ngbo25_sso7d0d((void *)&t20, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t21;
        gm_f_list_gaq8h4q_sso7d0d((void *)&t21, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t22;
        gm_f_list_rb5mlsd_sso7d0d((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t5lf9i3n1r3co t23;
        memset(&t23, 0, sizeof t23);
        gm_tl905bk085r8i t24;
        GM_ST(uint32_t, (uint8_t *)&t24 + 12, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 140, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 188, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 236, 0);
        GM_ST(uint8_t, (uint8_t *)&t24 + 265, 0);
        GM_ST(uint16_t, (uint8_t *)&t24 + 266, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 268, 0);
        GM_ST(void *, ((uint8_t *)&t24 + 0), t16);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 8), t17);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t24 + 16), t18);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t24 + 56), t19);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t24 + 96), t20);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 136), ((uint32_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t24 + 144), t21);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 184), ((uint32_t)0ULL));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t24 + 192), t22);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 232), ((uint32_t)0ULL));
        GM_ST(gm_t5lf9i3n1r3co, ((uint8_t *)&t24 + 240), t23);
        GM_ST(uint8_t, ((uint8_t *)&t24 + 264), ((uint8_t)0));
        F.l4 = t24;
    }
    gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 24));
    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
    gm_l5 = t26;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t27 = gm_l6;
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t29 = (t27 < t28);
            if (!t29) {
                goto gm_lb1;
            }
            {
                {
                    uint64_t t30 = gm_l6;
                    void * t31 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t33 = gm_l6;
                    gm_tmb01slovb6mb t34 = GM_LD(gm_tmb01slovb6mb, (((uint8_t *)t31) + (uintptr_t)t33 * 40));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l14 + 0), t30);
                    GM_ST(gm_tmb01slovb6mb, ((uint8_t *)&gm_l14 + 8), t34);
                }
                {
                    {
                        uint64_t t35 = GM_LD(uint64_t, ((uint8_t *)&gm_l14));
                        gm_l7 = t35;
                        {
                            memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l14) + 8), 40);
                        }
                        {
                            void * t36 = gm_l2;
                            gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l8) + 16));
                            gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t36, t37);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t38 = (void *)(((uint8_t *)&F.l4) + 16);
                            gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l8) + 16));
                            uint64_t t40 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                            gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 8));
                            gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
                            uint64_t t44 = gm_l7;
                            if (!((uint64_t)(t44) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 32, 101);
                            uint32_t t45 = (uint32_t)t44;
                            gm_tf5srh4mp4b3i t46 = gm_f_index_of_41b084m(t43, t45);
                            gm_l16 = t46;
                            {
                                {
                                    uint8_t t47 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
                                    if (t47) {
                                        goto gm_lb7;
                                    }
                                    gm_l15 = ((uint8_t)0);
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    gm_l15 = ((uint8_t)1);
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 32, 81);
                            }
gm_lb6:;
                            uint8_t t48 = gm_l15;
                            gm_t0o0svomecjg6 t49;
                            GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t49 + 28, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t49 + 0), t39);
                            GM_ST(uint64_t, ((uint8_t *)&t49 + 8), t40);
                            GM_ST(uint64_t, ((uint8_t *)&t49 + 16), t41);
                            GM_ST(uint8_t, ((uint8_t *)&t49 + 24), t48);
                            GM_ST(uint8_t, ((uint8_t *)&t49 + 25), ((uint8_t)0));
                            GM_ST(uint8_t, ((uint8_t *)&t49 + 26), ((uint8_t)0));
                            GM_ST(uint8_t, ((uint8_t *)&t49 + 27), ((uint8_t)0));
                            gm_b0_1 t50 = gm_f_push_u8i76or_sso7d0d((void *)NULL, cx, NULL, t38, &t49);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 30, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t51 = gm_l6;
            uint64_t t52 = (uint64_t)((uint64_t)t51 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t52;
        }
    }
gm_lb1:;
    void * t53 = gm_l0;
    uint32_t t54 = gm_l1;
    uint32_t t55 = gm_l1;
    gm_b16_8 t56 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 16));
    gm_f_mark_captured_lpp77bm(t53, t54, ((uint32_t)1ULL), t55, t56);
    void * t57 = gm_l2;
    void * t58 = GM_LD(void *, (((uint8_t *)t57) + 400));
    uint64_t t59 = GM_LD(uint64_t, ((((uint8_t *)t57) + 400) + 8));
    uint32_t t60 = gm_l1;
    if ((uintptr_t)t60 >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)t60, t59, gm_srccujoh2vgr9aq, 35, 12);
    gm_t88rcucg1b7uk t61 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t58) + (uintptr_t)t60 * 200) + 56));
    gm_l10 = t61;
    {
        {
            uint8_t t62 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l3) + 40)) != 0);
            if (!t62) {
                goto gm_lb10;
            }
            void * t63 = GM_LD(void *, (((uint8_t *)&F.l3) + 40));
            gm_l11 = t63;
            void * t64 = (void *)((uint8_t *)&F.l4);
            void * t65 = gm_l11;
            gm_f_expr_tp86bm9_sso7d0d((void *)&F.l12, (void *)NULL, cx, NULL, t64, t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t66 = (void *)((uint8_t *)&F.l4);
            void * t67 = gm_l11;
            uint8_t t68 = gm_f_diverges_p3okmol(t66, t67);
            uint8_t t69 = (uint8_t)!t68;
            if (t69) {
                void * t70 = (void *)((uint8_t *)&F.l4);
                gm_t7b7esi3n9r90 t71 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l12));
                gm_tf8kfhcnval78 t72;
                GM_ST(uint8_t, (uint8_t *)&t72 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&t72 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&t72 + 52, 0);
                GM_ST(uint64_t, (uint8_t *)&t72 + 56, 0);
                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t72), t71);
                ((uint8_t *)&t72)[48] = 1;
                void * t73 = gm_l11;
                gm_tl874t2atnlh3 t74 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t73) + 72));
                gm_t8658kcqovtpe t75;
                memset(&t75, 0, sizeof t75);
                GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)32ULL));
                GM_ST(gm_tf8kfhcnval78, ((uint8_t *)&t75 + 16), t72);
                gm_b0_1 t76 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t70, &t75, t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb9;
        }
gm_lb10:;
    }
gm_lb9:;
    {
        uint32_t t77 = gm_l1;
        gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 16));
        gm_b16_8 t79 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 56));
        gm_t88rcucg1b7uk t80 = gm_l10;
        gm_b16_8 t81 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 96));
        uint32_t t82 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 136));
        gm_b16_8 t83 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 144));
        uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 184));
        gm_tqh25f25b69k5 t85;
        GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t85 + 44, 0);
        GM_ST(uint32_t, (uint8_t *)&t85 + 68, 0);
        GM_ST(uint32_t, (uint8_t *)&t85 + 92, 0);
        GM_ST(uint32_t, ((uint8_t *)&t85 + 0), t77);
        GM_ST(gm_b16_8, ((uint8_t *)&t85 + 8), t78);
        GM_ST(gm_b16_8, ((uint8_t *)&t85 + 24), t79);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t85 + 40), t80);
        GM_ST(gm_b16_8, ((uint8_t *)&t85 + 48), t81);
        GM_ST(uint32_t, ((uint8_t *)&t85 + 64), t82);
        GM_ST(gm_b16_8, ((uint8_t *)&t85 + 72), t83);
        GM_ST(uint32_t, ((uint8_t *)&t85 + 88), t84);
        F.l13 = t85;
    }
    uint32_t t86 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 232));
    uint8_t t87 = (t86 > ((uint32_t)0ULL));
    if (t87) {
        void * t88 = gm_l2;
        void * t89 = (void *)((uint8_t *)&F.l13);
        uint32_t t90 = gm_f_elide_checks_s9bgk65_sso7d0d((void *)NULL, cx, NULL, t88, t89);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l13), 96);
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
inline __attribute__((aligned(4))) void gm_f_mark_addressed_t8qojin(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mark_addressed_t8qojin F;
    void * gm_l0; /* lw */
    void * gm_l1; /* p */
    uint32_t gm_l2; /* l */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 329u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t9 = gm_l1;
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t9) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)t9) + 8));
            gm_l2 = t12;
            void * t13 = gm_l1;
            gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)t13) + 40));
            gm_l3 = t14;
            gm_l4 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t15 = gm_l4;
                    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t17 = (t15 < t16);
                    if (!t17) {
                        goto gm_lb3;
                    }
                    {
                        void * t18 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t20 = gm_l4;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l5), (((uint8_t *)t18) + (uintptr_t)t20 * 80), 80);
                                }
                                {
                                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                    uint8_t t22 = (uint8_t)((t21 == ((uint8_t)3ULL)));
                                    gm_tfqmtuprvunod t23 = GM_LD(gm_tfqmtuprvunod, ((uint8_t *)&F.l5));
                                    gm_tfqmtuprvunod t24;
                                    memset(&t24, 0, sizeof t24);
                                    GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)3ULL));
                                    if (t22) {
                                        F.ret = GM_ZERO(gm_b0_1);
                                        goto gm_fret;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 690, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t25 = gm_l4;
                    uint64_t t26 = (uint64_t)((uint64_t)t25 + (uint64_t)((uint64_t)1ULL));
                    gm_l4 = t26;
                }
            }
gm_lb3:;
            void * t27 = gm_l0;
            void * t28 = GM_LD(void *, (((uint8_t *)t27) + 16));
            uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 16) + 8));
            uint32_t t30 = gm_l2;
            if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_srccujoh2vgr9aq, 693, 5);
            GM_ST(uint8_t, ((((uint8_t *)t28) + (uintptr_t)t30 * 32) + 25), ((uint8_t)1));
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_mark_captured_lpp77bm(void * a0, uint32_t a1, uint32_t a2, uint32_t a3, gm_b16_8 a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mark_captured_lpp77bm F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* f */
    uint32_t gm_l3; /* outer */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint32_t gm_l7; /* g */
    void * gm_l8; /* b */
    GM_STACK_CHECK(&F, 274u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    F.l4 = a4;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 8));
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
    uint32_t t12 = gm_l3;
    if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srccujoh2vgr9aq, 706, 14);
    gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t10) + (uintptr_t)t12 * 40));
    gm_l5 = t13;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l6;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t20 = gm_l6;
                {
                    {
                        uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t18) + (uintptr_t)t20 * 4));
                        gm_l7 = t21;
                        {
                            {
                                void * t22 = gm_l0;
                                void * t23 = GM_LD(void *, ((uint8_t *)t22));
                                void * t24 = GM_LD(void *, (((uint8_t *)t23) + 440));
                                uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 440) + 8));
                                uint32_t t26 = gm_l7;
                                if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srccujoh2vgr9aq, 707, 18);
                                uint8_t t27 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t24) + (uintptr_t)t26 * 64) + 40)) != 0);
                                if (!t27) {
                                    goto gm_lb7;
                                }
                                void * t28 = GM_LD(void *, ((((uint8_t *)t24) + (uintptr_t)t26 * 64) + 40));
                                gm_l8 = t28;
                                void * t29 = gm_l8;
                                gm_closure t30 = ((gm_closure){(void *)gm_f_fn_naf1v23, (void *)&F.h, cx});
                                gm_f_visit_terhk74(t29, t30);
                                if (gm_unw.kind) {
                                    goto gm_ll14;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        void * t31 = gm_l0;
                        uint32_t t32 = gm_l1;
                        uint32_t t33 = F.l2;
                        uint32_t r34; bool o35 = __builtin_add_overflow(t33, ((uint32_t)1ULL), &r34);
                        if (o35) gm_trap("integer overflow in `+`", gm_srccujoh2vgr9aq, 714, 30);
                        uint32_t t36 = r34;
                        uint32_t t37 = gm_l7;
                        gm_b16_8 t38 = F.l4;
                        gm_f_mark_captured_lpp77bm(t31, t32, t36, t37, t38);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 706, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l6;
            uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t40;
        }
    }
    goto gm_ls41;
gm_ll14:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb1; }
        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls41:;
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return;
gm_fprop:
    return;
}
extern __attribute__((aligned(4))) void gm_f_mark_root_b973vvi(void * a0, void * a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_one_n667r26(void *env, gm_node *cx, gm_node *inst, const void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_one_n667r26_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_operand_place_cdle4ls(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_operand_place_cdle4ls F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    uint32_t gm_l3; /* l */
    GM_STACK_CHECK(&F, 635u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l0;
            void * t5 = GM_LD(void *, ((uint8_t *)t4));
            void * t6 = gm_l1;
            uint8_t t7 = gm_f_is_place_expr_6llket3(t5, t6);
            if (!t7) {
                goto gm_lb2;
            }
            void * t8 = gm_l0;
            void * t9 = gm_l1;
            uint8_t t10 = gm_f_bits_field_cdqu5on(t8, t9);
            uint8_t t11 = (uint8_t)!t10;
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = gm_l0;
            void * t13 = gm_l1;
            gm_f_place_oohr45n((void *)&(*(gm_tfonjjajjj3jq *)gm_out), (void *)NULL, cx, NULL, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t14 = gm_l0;
        void * t15 = gm_l1;
        gm_f_expr_tp86bm9((void *)&F.l2, (void *)NULL, cx, NULL, t14, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t16 = gm_l0;
    void * t17 = gm_l1;
    gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t17));
    uint32_t t19 = gm_f_synthetic_t3b2kd0((void *)NULL, cx, NULL, t16, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t19;
    {
        void * t20 = gm_l0;
        uint32_t t21 = gm_l3;
        gm_tlg23kb3oj23s t22;
        gm_f_local_place_qnf3mb2((void *)&t22, t21);
        gm_t7b7esi3n9r90 t23 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l2));
        gm_t6fp3q71vjrmk t24;
        GM_ST(uint64_t, (uint8_t *)&t24 + 56, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t24 + 0), t22);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t24 + 64), t23);
        void * t25 = gm_l1;
        gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t25) + 72));
        gm_t8658kcqovtpe t27;
        memset(&t27, 0, sizeof t27);
        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)25ULL));
        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t27 + 16), t24);
        gm_b0_1 t28 = gm_f_emit_q94msgt((void *)NULL, cx, NULL, t20, &t27, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint32_t t29 = gm_l3;
        gm_tlg23kb3oj23s t30;
        gm_f_local_place_qnf3mb2((void *)&t30, t29);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t30);
        ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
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
inline __attribute__((aligned(4))) void gm_f_operand_place_cdle4ls_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_operand_place_cdle4ls F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    uint32_t gm_l3; /* l */
    GM_STACK_CHECK(&F, 635u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l0;
            void * t5 = GM_LD(void *, ((uint8_t *)t4));
            void * t6 = gm_l1;
            uint8_t t7 = gm_f_is_place_expr_6llket3(t5, t6);
            if (!t7) {
                goto gm_lb2;
            }
            void * t8 = gm_l0;
            void * t9 = gm_l1;
            uint8_t t10 = gm_f_bits_field_cdqu5on(t8, t9);
            uint8_t t11 = (uint8_t)!t10;
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = gm_l0;
            void * t13 = gm_l1;
            gm_f_place_oohr45n_sso7d0d((void *)&(*(gm_tfonjjajjj3jq *)gm_out), (void *)NULL, cx, NULL, t12, t13);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t14 = gm_l0;
        void * t15 = gm_l1;
        gm_f_expr_tp86bm9_sso7d0d((void *)&F.l2, (void *)NULL, cx, NULL, t14, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t16 = gm_l0;
    void * t17 = gm_l1;
    gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t17));
    uint32_t t19 = gm_f_synthetic_t3b2kd0_sso7d0d((void *)NULL, cx, NULL, t16, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t19;
    {
        void * t20 = gm_l0;
        uint32_t t21 = gm_l3;
        gm_tlg23kb3oj23s t22;
        gm_f_local_place_qnf3mb2((void *)&t22, t21);
        gm_t7b7esi3n9r90 t23 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l2));
        gm_t6fp3q71vjrmk t24;
        GM_ST(uint64_t, (uint8_t *)&t24 + 56, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&t24 + 0), t22);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t24 + 64), t23);
        void * t25 = gm_l1;
        gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t25) + 72));
        gm_t8658kcqovtpe t27;
        memset(&t27, 0, sizeof t27);
        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)25ULL));
        GM_ST(gm_t6fp3q71vjrmk, ((uint8_t *)&t27 + 16), t24);
        gm_b0_1 t28 = gm_f_emit_q94msgt_sso7d0d((void *)NULL, cx, NULL, t20, &t27, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint32_t t29 = gm_l3;
        gm_tlg23kb3oj23s t30;
        gm_f_local_place_qnf3mb2((void *)&t30, t29);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
        GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t30);
        ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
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
__attribute__((aligned(4))) void gm_f_place_oohr45n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_place_oohr45n F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    void * gm_l2; /* s */
    uint32_t gm_l3; /* l */
    uint32_t gm_l4; /* levels */
    uint32_t gm_l5; /* l */
    uint64_t gm_l6; /* decl */
    gm_b16_8 gm_l7; /* name */
    gm_tl874t2atnlh3 gm_l8; /* span */
    void * gm_l9; /* x */
    void * gm_l11; /* base */
    uint32_t gm_l12; /* index */
    gm_b16_8 gm_l14; /* offs */
    uint64_t gm_l15; /* off */
    void * gm_l16; /* base */
    void * gm_l17; /* index */
    uint8_t gm_l18; /* checked */
    GM_STACK_CHECK(&F, 1400u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tfonjjajjj3jq gm_l19;
    gm_tfonjjajjj3jq gm_l20;
    gm_tbccvikg6b96e gm_l21;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, ((uint8_t *)t11));
    gm_l2 = t12;
    void * t13 = gm_l1;
    {
        {
            uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)15ULL));
            if (!t15) {
                goto gm_lb2;
            }
            uint32_t t16 = GM_LD(uint32_t, ((((uint8_t *)t13) + 8) + 8));
            gm_l3 = t16;
            {
                uint32_t t17 = gm_l3;
                gm_tlg23kb3oj23s t18;
                gm_f_local_place_qnf3mb2((void *)&t18, t17);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t18);
                ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                goto gm_fdone;
            }
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)16ULL));
            if (!t20) {
                goto gm_lb3;
            }
            uint32_t t21 = GM_LD(uint32_t, ((((uint8_t *)t13) + 8) + 8));
            gm_l4 = t21;
            uint32_t t22 = GM_LD(uint32_t, (((((uint8_t *)t13) + 8) + 8) + 4));
            gm_l5 = t22;
            {
                uint32_t t23 = gm_l4;
                uint32_t t24 = gm_l5;
                gm_tcc1rq4n1avb2 t25;
                GM_ST(uint32_t, ((uint8_t *)&t25 + 0), t23);
                GM_ST(uint32_t, ((uint8_t *)&t25 + 4), t24);
                gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                gm_tu78tssgij60g t27;
                GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t27 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t27 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t27 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t27 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t27 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)1ULL));
                GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t27 + 8), t25);
                gm_tlg23kb3oj23s t28;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t28 + 0), t27);
                GM_ST(gm_b16_8, ((uint8_t *)&t28 + 40), t26);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t28);
                ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                goto gm_fdone;
            }
        }
gm_lb3:;
        {
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)17ULL));
            if (!t30) {
                goto gm_lb4;
            }
            uint64_t t31 = GM_LD(uint64_t, (((((uint8_t *)t13) + 8) + 8) + 16));
            gm_l6 = t31;
            {
                uint64_t t32 = gm_l6;
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                gm_tu78tssgij60g t34;
                GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t34 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t34 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t34 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t34 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t34 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)2ULL));
                GM_ST(uint64_t, ((uint8_t *)&t34 + 8), t32);
                gm_tlg23kb3oj23s t35;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t35 + 0), t34);
                GM_ST(gm_b16_8, ((uint8_t *)&t35 + 40), t33);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t35);
                ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                goto gm_fdone;
            }
        }
gm_lb4:;
        {
            uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)14ULL));
            if (!t37) {
                goto gm_lb5;
            }
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((((uint8_t *)t13) + 8) + 8));
            gm_l7 = t38;
            gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t13) + 8) + 8) + 16));
            gm_l8 = t39;
            {
                gm_b16_8 t40 = gm_l7;
                gm_tl874t2atnlh3 t41 = gm_l8;
                void * t42 = gm_l1;
                gm_t88rcucg1b7uk t43 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t42));
                gm_tpfol4ocdvoij t44;
                GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t40);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t44 + 16), t41);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t44 + 28), t43);
                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                gm_tu78tssgij60g t46;
                GM_ST(uint8_t, (uint8_t *)&t46 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t46 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t46 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)3ULL));
                GM_ST(gm_tpfol4ocdvoij, ((uint8_t *)&t46 + 8), t44);
                gm_tlg23kb3oj23s t47;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t47 + 0), t46);
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 40), t45);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t47);
                ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                goto gm_fdone;
            }
        }
gm_lb5:;
        {
            uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)18ULL));
            if (!t49) {
                goto gm_lb6;
            }
            void * t50 = GM_LD(void *, ((((uint8_t *)t13) + 8) + 8));
            gm_l9 = t50;
            {
                void * t51 = gm_l0;
                void * t52 = gm_l9;
                gm_f_expr_tp86bm9((void *)&F.l10, (void *)NULL, cx, NULL, t51, t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t53 = gm_l0;
                void * t54 = gm_l9;
                gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t54));
                void * t56 = gm_l9;
                gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t56) + 72));
                uint32_t t58 = gm_f_in_temp_t7gs0ds((void *)NULL, cx, NULL, t53, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10)), t55, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                gm_tu78tssgij60g t60;
                memset(&t60, 0, sizeof t60);
                GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)4ULL));
                GM_ST(uint32_t, ((uint8_t *)&t60 + 8), t58);
                gm_tlg23kb3oj23s t61;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t61 + 0), t60);
                GM_ST(gm_b16_8, ((uint8_t *)&t61 + 40), t59);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t61);
                ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                goto gm_fdone;
            }
        }
gm_lb6:;
        {
            uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)19ULL));
            if (!t63) {
                goto gm_lb7;
            }
            void * t64 = GM_LD(void *, ((((uint8_t *)t13) + 8) + 8));
            gm_l11 = t64;
            uint32_t t65 = GM_LD(uint32_t, (((((uint8_t *)t13) + 8) + 8) + 8));
            gm_l12 = t65;
            void * t66 = gm_l0;
            void * t67 = gm_l11;
            gm_t88rcucg1b7uk t68 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t67));
            uint8_t t69 = gm_f_is_bits_pbijkuf(t66, GM_CONV(gm_csguankko4lmhd, t68));
            if (t69) {
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
            }
            {
                void * t70 = gm_l0;
                void * t71 = gm_l11;
                gm_f_operand_place_cdle4ls((void *)&gm_l20, (void *)NULL, cx, NULL, t70, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l20))[56] != 0);
            if (t72) {
                memmove(((uint8_t *)&F.l13), ((uint8_t *)&gm_l20), 56);
            } else {
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
            }
            {
                void * t73 = gm_l2;
                void * t74 = gm_l11;
                gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t74));
                gm_f_layout_a5ovnrm((void *)&gm_l21, (void *)NULL, cx, NULL, t73, t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_b16_8 t76 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l21) + 16));
            gm_l14 = t76;
            uint32_t t77 = gm_l12;
            uint64_t t78 = (uint64_t)t77;
            uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
            uint8_t t80 = (t78 < t79);
            if (t80) {
                void * t81 = GM_LD(void *, ((uint8_t *)&gm_l14));
                uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                uint32_t t83 = gm_l12;
                if ((uintptr_t)t83 >= (uintptr_t)(t82)) gm_trap_index((uintptr_t)t83, t82, gm_srccujoh2vgr9aq, 599, 53);
                uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)t81) + (uintptr_t)t83 * 8));
                gm_l15 = t84;
            } else {
                gm_l15 = ((uint64_t)0ULL);
            }
            {
                uint32_t t85 = gm_l12;
                uint64_t t86 = gm_l15;
                gm_tb31k5l794t7p t87;
                GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t87 + 0), t85);
                GM_ST(uint64_t, ((uint8_t *)&t87 + 8), t86);
                gm_tfqmtuprvunod t88;
                memset(&t88, 0, sizeof t88);
                GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t88 + 16), t87);
                gm_tlg23kb3oj23s t89;
                gm_f_project_6hpd48e((void *)&t89, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l13)), &t88);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t89);
                ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                goto gm_fdone;
            }
        }
gm_lb7:;
        {
            uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t91 = (uint8_t)(t90 == ((uint8_t)20ULL));
            if (!t91) {
                goto gm_lb8;
            }
            void * t92 = GM_LD(void *, ((((uint8_t *)t13) + 8) + 8));
            gm_l16 = t92;
            void * t93 = GM_LD(void *, (((((uint8_t *)t13) + 8) + 8) + 8));
            gm_l17 = t93;
            uint8_t t94 = GM_LD(uint8_t, (((((uint8_t *)t13) + 8) + 8) + 16));
            gm_l18 = t94;
            void * t95 = gm_l0;
            void * t96 = gm_l1;
            void * t97 = gm_l16;
            void * t98 = gm_l17;
            uint8_t t99 = gm_l18;
            gm_f_index_place_3gfu5dn((void *)&(*(gm_tfonjjajjj3jq *)gm_out), (void *)NULL, cx, NULL, t95, t96, t97, t98, t99);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
gm_lb8:;
        {
            memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
            goto gm_fdone;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 586, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l19), 64);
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
__attribute__((aligned(4))) void gm_f_place_oohr45n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_place_oohr45n F;
    void * gm_l0; /* lw */
    void * gm_l1; /* e */
    void * gm_l2; /* s */
    uint32_t gm_l3; /* l */
    uint32_t gm_l4; /* levels */
    uint32_t gm_l5; /* l */
    uint64_t gm_l6; /* decl */
    gm_b16_8 gm_l7; /* name */
    gm_tl874t2atnlh3 gm_l8; /* span */
    void * gm_l9; /* x */
    void * gm_l11; /* base */
    uint32_t gm_l12; /* index */
    gm_b16_8 gm_l14; /* offs */
    uint64_t gm_l15; /* off */
    void * gm_l16; /* base */
    void * gm_l17; /* index */
    uint8_t gm_l18; /* checked */
    GM_STACK_CHECK(&F, 1400u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tfonjjajjj3jq gm_l19;
    gm_tfonjjajjj3jq gm_l20;
    gm_tbccvikg6b96e gm_l21;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, ((uint8_t *)t11));
    gm_l2 = t12;
    void * t13 = gm_l1;
    {
        {
            uint8_t t14 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)15ULL));
            if (!t15) {
                goto gm_lb2;
            }
            uint32_t t16 = GM_LD(uint32_t, ((((uint8_t *)t13) + 8) + 8));
            gm_l3 = t16;
            {
                uint32_t t17 = gm_l3;
                gm_tlg23kb3oj23s t18;
                gm_f_local_place_qnf3mb2((void *)&t18, t17);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t18);
                ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                goto gm_fdone;
            }
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)16ULL));
            if (!t20) {
                goto gm_lb3;
            }
            uint32_t t21 = GM_LD(uint32_t, ((((uint8_t *)t13) + 8) + 8));
            gm_l4 = t21;
            uint32_t t22 = GM_LD(uint32_t, (((((uint8_t *)t13) + 8) + 8) + 4));
            gm_l5 = t22;
            {
                uint32_t t23 = gm_l4;
                uint32_t t24 = gm_l5;
                gm_tcc1rq4n1avb2 t25;
                GM_ST(uint32_t, ((uint8_t *)&t25 + 0), t23);
                GM_ST(uint32_t, ((uint8_t *)&t25 + 4), t24);
                gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                gm_tu78tssgij60g t27;
                GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t27 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t27 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t27 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t27 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t27 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)1ULL));
                GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t27 + 8), t25);
                gm_tlg23kb3oj23s t28;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t28 + 0), t27);
                GM_ST(gm_b16_8, ((uint8_t *)&t28 + 40), t26);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t28);
                ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                goto gm_fdone;
            }
        }
gm_lb3:;
        {
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)17ULL));
            if (!t30) {
                goto gm_lb4;
            }
            uint64_t t31 = GM_LD(uint64_t, (((((uint8_t *)t13) + 8) + 8) + 16));
            gm_l6 = t31;
            {
                uint64_t t32 = gm_l6;
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                gm_tu78tssgij60g t34;
                GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t34 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t34 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t34 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t34 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t34 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)2ULL));
                GM_ST(uint64_t, ((uint8_t *)&t34 + 8), t32);
                gm_tlg23kb3oj23s t35;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t35 + 0), t34);
                GM_ST(gm_b16_8, ((uint8_t *)&t35 + 40), t33);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t35);
                ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                goto gm_fdone;
            }
        }
gm_lb4:;
        {
            uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)14ULL));
            if (!t37) {
                goto gm_lb5;
            }
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((((uint8_t *)t13) + 8) + 8));
            gm_l7 = t38;
            gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t13) + 8) + 8) + 16));
            gm_l8 = t39;
            {
                gm_b16_8 t40 = gm_l7;
                gm_tl874t2atnlh3 t41 = gm_l8;
                void * t42 = gm_l1;
                gm_t88rcucg1b7uk t43 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t42));
                gm_tpfol4ocdvoij t44;
                GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t40);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t44 + 16), t41);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t44 + 28), t43);
                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                gm_tu78tssgij60g t46;
                GM_ST(uint8_t, (uint8_t *)&t46 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t46 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t46 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)3ULL));
                GM_ST(gm_tpfol4ocdvoij, ((uint8_t *)&t46 + 8), t44);
                gm_tlg23kb3oj23s t47;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t47 + 0), t46);
                GM_ST(gm_b16_8, ((uint8_t *)&t47 + 40), t45);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t47);
                ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                goto gm_fdone;
            }
        }
gm_lb5:;
        {
            uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)18ULL));
            if (!t49) {
                goto gm_lb6;
            }
            void * t50 = GM_LD(void *, ((((uint8_t *)t13) + 8) + 8));
            gm_l9 = t50;
            {
                void * t51 = gm_l0;
                void * t52 = gm_l9;
                gm_f_expr_tp86bm9_sso7d0d((void *)&F.l10, (void *)NULL, cx, NULL, t51, t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t53 = gm_l0;
                void * t54 = gm_l9;
                gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t54));
                void * t56 = gm_l9;
                gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t56) + 72));
                uint32_t t58 = gm_f_in_temp_t7gs0ds_sso7d0d((void *)NULL, cx, NULL, t53, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10)), t55, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)gm_cp0utnbgndu));
                gm_tu78tssgij60g t60;
                memset(&t60, 0, sizeof t60);
                GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)4ULL));
                GM_ST(uint32_t, ((uint8_t *)&t60 + 8), t58);
                gm_tlg23kb3oj23s t61;
                GM_ST(gm_tu78tssgij60g, ((uint8_t *)&t61 + 0), t60);
                GM_ST(gm_b16_8, ((uint8_t *)&t61 + 40), t59);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t61);
                ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                goto gm_fdone;
            }
        }
gm_lb6:;
        {
            uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)19ULL));
            if (!t63) {
                goto gm_lb7;
            }
            void * t64 = GM_LD(void *, ((((uint8_t *)t13) + 8) + 8));
            gm_l11 = t64;
            uint32_t t65 = GM_LD(uint32_t, (((((uint8_t *)t13) + 8) + 8) + 8));
            gm_l12 = t65;
            void * t66 = gm_l0;
            void * t67 = gm_l11;
            gm_t88rcucg1b7uk t68 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t67));
            uint8_t t69 = gm_f_is_bits_pbijkuf(t66, GM_CONV(gm_csguankko4lmhd, t68));
            if (t69) {
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
            }
            {
                void * t70 = gm_l0;
                void * t71 = gm_l11;
                gm_f_operand_place_cdle4ls_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t70, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l20))[56] != 0);
            if (t72) {
                memmove(((uint8_t *)&F.l13), ((uint8_t *)&gm_l20), 56);
            } else {
                memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
                goto gm_fdone;
            }
            {
                void * t73 = gm_l2;
                void * t74 = gm_l11;
                gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t74));
                gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t73, t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_b16_8 t76 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l21) + 16));
            gm_l14 = t76;
            uint32_t t77 = gm_l12;
            uint64_t t78 = (uint64_t)t77;
            uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
            uint8_t t80 = (t78 < t79);
            if (t80) {
                void * t81 = GM_LD(void *, ((uint8_t *)&gm_l14));
                uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                uint32_t t83 = gm_l12;
                if ((uintptr_t)t83 >= (uintptr_t)(t82)) gm_trap_index((uintptr_t)t83, t82, gm_srccujoh2vgr9aq, 599, 53);
                uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)t81) + (uintptr_t)t83 * 8));
                gm_l15 = t84;
            } else {
                gm_l15 = ((uint64_t)0ULL);
            }
            {
                uint32_t t85 = gm_l12;
                uint64_t t86 = gm_l15;
                gm_tb31k5l794t7p t87;
                GM_ST(uint32_t, (uint8_t *)&t87 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t87 + 0), t85);
                GM_ST(uint64_t, ((uint8_t *)&t87 + 8), t86);
                gm_tfqmtuprvunod t88;
                memset(&t88, 0, sizeof t88);
                GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t88 + 16), t87);
                gm_tlg23kb3oj23s t89;
                gm_f_project_6hpd48e_sso7d0d((void *)&t89, (void *)NULL, cx, NULL, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l13)), &t88);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 57, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 58, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out) + 60, 0);
                GM_ST(gm_tlg23kb3oj23s, ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out)), t89);
                ((uint8_t *)&(*(gm_tfonjjajjj3jq *)gm_out))[56] = 1;
                goto gm_fdone;
            }
        }
gm_lb7:;
        {
            uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)t13) + 8) + 0));
            uint8_t t91 = (uint8_t)(t90 == ((uint8_t)20ULL));
            if (!t91) {
                goto gm_lb8;
            }
            void * t92 = GM_LD(void *, ((((uint8_t *)t13) + 8) + 8));
            gm_l16 = t92;
            void * t93 = GM_LD(void *, (((((uint8_t *)t13) + 8) + 8) + 8));
            gm_l17 = t93;
            uint8_t t94 = GM_LD(uint8_t, (((((uint8_t *)t13) + 8) + 8) + 16));
            gm_l18 = t94;
            void * t95 = gm_l0;
            void * t96 = gm_l1;
            void * t97 = gm_l16;
            void * t98 = gm_l17;
            uint8_t t99 = gm_l18;
            gm_f_index_place_3gfu5dn_sso7d0d((void *)&(*(gm_tfonjjajjj3jq *)gm_out), (void *)NULL, cx, NULL, t95, t96, t97, t98, t99);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_fdone;
        }
gm_lb8:;
        {
            memset(&(*(gm_tfonjjajjj3jq *)gm_out), 0, sizeof (*(gm_tfonjjajjj3jq *)gm_out));
            goto gm_fdone;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 586, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l19), 64);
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
inline __attribute__((aligned(4))) void gm_f_project_6hpd48e(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_project_6hpd48e F;
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    memcpy(&F.l1, a1, sizeof F.l1);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_hft9rao((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 40));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_extend_vbdqifj((void *)NULL, cx, NULL, t3, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t7 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t8 = gm_f_push_kki5o6e((void *)NULL, cx, NULL, t7, &(*(gm_tfqmtuprvunod *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_tu78tssgij60g t10 = GM_LD(gm_tu78tssgij60g, ((uint8_t *)&F.l0));
        GM_ST(gm_tu78tssgij60g, ((uint8_t *)&(*(gm_tlg23kb3oj23s *)gm_out) + 0), t10);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tlg23kb3oj23s *)gm_out) + 40), t9);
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
inline __attribute__((aligned(4))) void gm_f_project_6hpd48e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_project_6hpd48e F;
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    memcpy(&F.l1, a1, sizeof F.l1);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_hft9rao_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t4 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 40));
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b0_1 t6 = gm_f_extend_vbdqifj_sso7d0d((void *)NULL, cx, NULL, t3, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t7 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t8 = gm_f_push_kki5o6e_sso7d0d((void *)NULL, cx, NULL, t7, &(*(gm_tfqmtuprvunod *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_tu78tssgij60g t10 = GM_LD(gm_tu78tssgij60g, ((uint8_t *)&F.l0));
        GM_ST(gm_tu78tssgij60g, ((uint8_t *)&(*(gm_tlg23kb3oj23s *)gm_out) + 0), t10);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tlg23kb3oj23s *)gm_out) + 40), t9);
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
extern __attribute__((aligned(4))) uint64_t gm_f_ptr_size_lig81gu(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) uint64_t gm_f_ptr_size_lig81gu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_region_q7ivn7p(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_region_q7ivn7p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1) {
    struct gm_fr_region_q7ivn7p F;
    void * gm_l0; /* lw */
    gm_closure gm_l1; /* body */
    gm_b16_8 gm_l3; /* out */
    GM_STACK_CHECK(&F, 240u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t2) + 96), 40);
    }
    {
        void * t3 = gm_l0;
        gm_trqfvmjtt4sij t4;
        gm_f_list_0ngbo25_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t3) + 96), t4);
    }
    gm_closure t5 = gm_l1;
    gm_closure t6 = t5;
    gm_node *ccx7 = t6.cx;
    void * t8 = t6.code;
    gm_b0_1 t9;
    if (GM_PTR_TAGGED(t8)) {
        ((void (*)(void))GM_PTR_UNTAG(t8))();
    } else {
        t9 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *))t8)(t6.env, ccx7, NULL);
    }
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 96));
    gm_l3 = t11;
    {
        void * t12 = gm_l0;
        memmove((((uint8_t *)t12) + 96), ((uint8_t *)&F.l2), 40);
    }
    gm_b16_8 t13 = gm_l3;
    F.ret = t13;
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
inline __attribute__((aligned(4))) uint32_t gm_f_synthetic_t3b2kd0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_synthetic_t3b2kd0 F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tbccvikg6b96e gm_l2; /* lay */
    GM_STACK_CHECK(&F, 168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        gm_t88rcucg1b7uk t4 = gm_l1;
        gm_f_layout_a5ovnrm((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 16);
        gm_t88rcucg1b7uk t7 = gm_l1;
        uint64_t t8 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_t0o0svomecjg6 t10;
        GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t10 + 28, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t10 + 0), t7);
        GM_ST(uint64_t, ((uint8_t *)&t10 + 8), t8);
        GM_ST(uint64_t, ((uint8_t *)&t10 + 16), t9);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 24), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t10 + 25), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t10 + 26), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t10 + 27), ((uint8_t)1));
        gm_b0_1 t11 = gm_f_push_u8i76or((void *)NULL, cx, NULL, t6, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 16) + 8));
    uint64_t x16 = t13;
    uint64_t r14 = (uint64_t)(x16 - ((uint64_t)1ULL)); bool o15 = r14 > x16;
    if (o15) gm_trap("integer overflow in `-`", gm_srccujoh2vgr9aq, 85, 13);
    uint64_t t17 = r14;
    if (!((uint64_t)(t17) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 85, 12);
    uint32_t t18 = (uint32_t)t17;
    F.ret = t18;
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
inline __attribute__((aligned(4))) uint32_t gm_f_synthetic_t3b2kd0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_synthetic_t3b2kd0 F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tbccvikg6b96e gm_l2; /* lay */
    GM_STACK_CHECK(&F, 168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, ((uint8_t *)t2));
        gm_t88rcucg1b7uk t4 = gm_l1;
        gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 16);
        gm_t88rcucg1b7uk t7 = gm_l1;
        uint64_t t8 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_t0o0svomecjg6 t10;
        GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t10 + 28, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t10 + 0), t7);
        GM_ST(uint64_t, ((uint8_t *)&t10 + 8), t8);
        GM_ST(uint64_t, ((uint8_t *)&t10 + 16), t9);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 24), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t10 + 25), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t10 + 26), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t10 + 27), ((uint8_t)1));
        gm_b0_1 t11 = gm_f_push_u8i76or_sso7d0d((void *)NULL, cx, NULL, t6, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t12) + 16) + 8));
    uint64_t x16 = t13;
    uint64_t r14 = (uint64_t)(x16 - ((uint64_t)1ULL)); bool o15 = r14 > x16;
    if (o15) gm_trap("integer overflow in `-`", gm_srccujoh2vgr9aq, 85, 13);
    uint64_t t17 = r14;
    if (!((uint64_t)(t17) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srccujoh2vgr9aq, 85, 12);
    uint32_t t18 = (uint32_t)t17;
    F.ret = t18;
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
extern __attribute__((aligned(4))) uint32_t gm_f_temp_lneuo24(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) uint32_t gm_f_temp_lneuo24_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) void gm_f_unit_ggopu3h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) void gm_f_unit_ggopu3h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_word_1sfojus(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2) {
    struct gm_fr_word_1sfojus F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* bits */
    uint16_t gm_l3; /* b */
    gm_t88rcucg1b7uk gm_l4; /* inner */
    GM_STACK_CHECK_SHALLOW(&F, 227u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t53at80pfdus3 gm_l5;
    {
        void * t11 = gm_l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        void * t13 = (void *)(((uint8_t *)t12) + 8);
        gm_t88rcucg1b7uk t14 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l5, t13, GM_CONV(gm_csguankko4lmhd, t14));
    }
    {
        {
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)0ULL));
            if (!t16) {
                goto gm_lb2;
            }
            uint16_t t17 = GM_LD(uint16_t, ((((uint8_t *)&gm_l5) + 8) + 2));
            gm_l3 = t17;
            uint16_t t18 = gm_l3;
            uint8_t t19 = (t18 > ((uint16_t)64ULL));
            if (t19) {
                memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)1ULL));
                    if (!t21) {
                        goto gm_lb5;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                    uint8_t t23 = (uint8_t)(t22 == ((uint8_t)2ULL));
                    if (!t23) {
                        goto gm_lb6;
                    }
                    goto gm_lb4;
                }
gm_lb6:;
                {
                    uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)4ULL));
                    if (!t25) {
                        goto gm_lb7;
                    }
                    goto gm_lb4;
                }
gm_lb7:;
                goto gm_lb3;
            }
gm_lb4:;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)13ULL));
            if (!t27) {
                goto gm_lb8;
            }
            gm_t88rcucg1b7uk t28 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
            gm_l4 = t28;
            void * t29 = gm_l0;
            void * t30 = GM_LD(void *, ((uint8_t *)t29));
            gm_t88rcucg1b7uk t31 = gm_l4;
            uint8_t t32 = gm_f_is_nullable_pointer_nkie06s(t30, GM_CONV(gm_csguankko4lmhd, t31));
            uint8_t t33 = (uint8_t)!t32;
            if (t33) {
                memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
            goto gm_fdone;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 189, 5);
    }
gm_lb1:;
    {
        gm_t88rcucg1b7uk t34 = gm_l1;
        uint64_t t35 = gm_l2;
        gm_tfbnciphf3261 t36;
        GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t36 + 0), t34);
        GM_ST(uint64_t, ((uint8_t *)&t36 + 8), t35);
        gm_t7b7esi3n9r90 t37;
        GM_ST(uint8_t, (uint8_t *)&t37 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t37 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t37 + 32, 0);
        GM_ST(uint64_t, (uint8_t *)&t37 + 40, 0);
        GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t37 + 16), t36);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out) + 52, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out) + 56, 0);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out)), t37);
        ((uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out))[48] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_word_1sfojus_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2) {
    struct gm_fr_word_1sfojus F;
    void * gm_l0; /* lw */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* bits */
    uint16_t gm_l3; /* b */
    gm_t88rcucg1b7uk gm_l4; /* inner */
    GM_STACK_CHECK_SHALLOW(&F, 227u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t53at80pfdus3 gm_l5;
    {
        void * t11 = gm_l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        void * t13 = (void *)(((uint8_t *)t12) + 8);
        gm_t88rcucg1b7uk t14 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l5, t13, GM_CONV(gm_csguankko4lmhd, t14));
    }
    {
        {
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)0ULL));
            if (!t16) {
                goto gm_lb2;
            }
            uint16_t t17 = GM_LD(uint16_t, ((((uint8_t *)&gm_l5) + 8) + 2));
            gm_l3 = t17;
            uint16_t t18 = gm_l3;
            uint8_t t19 = (t18 > ((uint16_t)64ULL));
            if (t19) {
                memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                    uint8_t t21 = (uint8_t)(t20 == ((uint8_t)1ULL));
                    if (!t21) {
                        goto gm_lb5;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                    uint8_t t23 = (uint8_t)(t22 == ((uint8_t)2ULL));
                    if (!t23) {
                        goto gm_lb6;
                    }
                    goto gm_lb4;
                }
gm_lb6:;
                {
                    uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)4ULL));
                    if (!t25) {
                        goto gm_lb7;
                    }
                    goto gm_lb4;
                }
gm_lb7:;
                goto gm_lb3;
            }
gm_lb4:;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)13ULL));
            if (!t27) {
                goto gm_lb8;
            }
            gm_t88rcucg1b7uk t28 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
            gm_l4 = t28;
            void * t29 = gm_l0;
            void * t30 = GM_LD(void *, ((uint8_t *)t29));
            gm_t88rcucg1b7uk t31 = gm_l4;
            uint8_t t32 = gm_f_is_nullable_pointer_nkie06s(t30, GM_CONV(gm_csguankko4lmhd, t31));
            uint8_t t33 = (uint8_t)!t32;
            if (t33) {
                memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            memset(&(*(gm_tf8kfhcnval78 *)gm_out), 0, sizeof (*(gm_tf8kfhcnval78 *)gm_out));
            goto gm_fdone;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_srccujoh2vgr9aq, 189, 5);
    }
gm_lb1:;
    {
        gm_t88rcucg1b7uk t34 = gm_l1;
        uint64_t t35 = gm_l2;
        gm_tfbnciphf3261 t36;
        GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t36 + 0), t34);
        GM_ST(uint64_t, ((uint8_t *)&t36 + 8), t35);
        gm_t7b7esi3n9r90 t37;
        GM_ST(uint8_t, (uint8_t *)&t37 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t37 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t37 + 32, 0);
        GM_ST(uint64_t, (uint8_t *)&t37 + 40, 0);
        GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tfbnciphf3261, ((uint8_t *)&t37 + 16), t36);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out) + 52, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out) + 56, 0);
        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out)), t37);
        ((uint8_t *)&(*(gm_tf8kfhcnval78 *)gm_out))[48] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
extern __attribute__((aligned(4))) void gm_f_zero_sln4lkh(void *gm_out, gm_csguankko4lmhd a0);
__attribute__((aligned(4))) gm_t7b7esi3n9r90 gm_f_zero_sln4lkh_c(gm_csguankko4lmhd a0) { gm_t7b7esi3n9r90 gm_r; gm_f_zero_sln4lkh(&gm_r, a0); return gm_r; }
