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
typedef struct { uint8_t a[8]; } gm_t2doi72kmmlil;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { int64_t f0; uint8_t f1; uint8_t pe[7]; } gm_t913bb735pvt5;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
_Static_assert(sizeof(gm_t2doi72kmmlil) == 8 && _Alignof(gm_t2doi72kmmlil) == 1 && offsetof(gm_t2doi72kmmlil, a) == 0, "layout of `[8]u8`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; gm_tn68el8d14vku v1; gm_tf5srh4mp4b3i v2; uint8_t v3; void * v4; uint32_t v5; } f1; } gm_t76123gfet73g;
_Static_assert(sizeof(gm_t913bb735pvt5) == 16 && _Alignof(gm_t913bb735pvt5) == 8 && offsetof(gm_t913bb735pvt5, f0) == 0 && offsetof(gm_t913bb735pvt5, f1) == 8, "layout of `?i64`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { void * f0; void * f1; void * f2; gm_b16_8 f3; void * f4; uint32_t f5; uint32_t f6; uint64_t f7; uint32_t f8; uint32_t f9; gm_t2doi72kmmlil f10; gm_t2lqu8jsj511d f11; uint64_t f12; } gm_tsiltjahtnova;
_Static_assert(sizeof(gm_t76123gfet73g) == 24 && _Alignof(gm_t76123gfet73g) == 8 && offsetof(gm_t76123gfet73g, f0) == 0 && offsetof(gm_t76123gfet73g, f1) == 8, "layout of `Flow`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; uint64_t v1; } f1; } gm_t833u93mr4iob;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; } f1; } gm_tcfa6l7reoosn;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; void * v1; } f1; } gm_tqheog0s00pcc;
_Static_assert(sizeof(gm_tsiltjahtnova) == 104 && _Alignof(gm_tsiltjahtnova) == 8 && offsetof(gm_tsiltjahtnova, f0) == 0 && offsetof(gm_tsiltjahtnova, f1) == 8 && offsetof(gm_tsiltjahtnova, f2) == 16 && offsetof(gm_tsiltjahtnova, f3) == 24 && offsetof(gm_tsiltjahtnova, f4) == 40 && offsetof(gm_tsiltjahtnova, f5) == 48 && offsetof(gm_tsiltjahtnova, f6) == 52 && offsetof(gm_tsiltjahtnova, f7) == 56 && offsetof(gm_tsiltjahtnova, f8) == 64 && offsetof(gm_tsiltjahtnova, f9) == 68 && offsetof(gm_tsiltjahtnova, f10) == 72 && offsetof(gm_tsiltjahtnova, f11) == 80 && offsetof(gm_tsiltjahtnova, f12) == 96, "layout of `CallRec`");
_Static_assert(sizeof(gm_t833u93mr4iob) == 32 && _Alignof(gm_t833u93mr4iob) == 8 && offsetof(gm_t833u93mr4iob, f0) == 0 && offsetof(gm_t833u93mr4iob, f1) == 8, "layout of `Flow!u64`");
_Static_assert(sizeof(gm_tcfa6l7reoosn) == 32 && _Alignof(gm_tcfa6l7reoosn) == 8 && offsetof(gm_tcfa6l7reoosn, f0) == 0 && offsetof(gm_tcfa6l7reoosn, f1) == 8, "layout of `Flow!()`");
_Static_assert(sizeof(gm_tqheog0s00pcc) == 32 && _Alignof(gm_tqheog0s00pcc) == 8 && offsetof(gm_tqheog0s00pcc, f0) == 0 && offsetof(gm_tqheog0s00pcc, f1) == 8, "layout of `Flow!^CallRec`");
struct gm_fr_arith32_nhlqegp {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_bc_at_91tc4br {
    gm_frame h;
    void * ret;
};
struct gm_fr_bc_pc_vubo137 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_copy_from_f7j6p05 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fat_pnqciib {
    gm_frame h;
    void * ret;
};
struct gm_fr_fill_abmf5g5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_ld1_adb1ani {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ld2_gce8h7a {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ld4_lj8nmpt {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ld8_ecs41ho {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ldn_94iknnm {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_lo64_91giin8 {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_mask64_vvoc1f6 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_sext_g6f00aa {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_st1_aqrj474 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_st2_lkdmkcq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_st4_38u38jn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_st8_6aops52 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_stn_cbrtno6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_view_qalkbv1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_vm_consts_1rkbh9t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_vm_pop_3snfhib {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_vm_run_j1mlbuk {
    gm_frame h;
    void * l0; /* m */
    gm_tbl8il92l97ut l1; /* a */
    void * l2; /* body */
    gm_b16_8 l3; /* ret */
    gm_tsiltjahtnova l4; /* base */
    void * l5; /* cur */
    void * l6; /* regs */
    void * l7; /* bc */
    uint64_t l8; /* pc */
    void * l9; /* ip */
    void * l10; /* e */
    uint8_t l11; /* done */
    void * l12; /* i */
    int64_t l13; /* v */
    int64_t l14; /* v */
    int64_t l15; /* v */
    void * l16; /* <tmp> */
    void * l17; /* p */
    void * l18; /* p */
    void * l19; /* p */
    void * l20; /* p */
    void * l21; /* p */
    void * l22; /* p */
    void * l23; /* p */
    void * l24; /* p */
    uint64_t l25; /* k */
    void * l26; /* p */
    uint64_t l27; /* k */
    void * l28; /* p */
    uint64_t l29; /* q */
    uint64_t l30; /* q */
    uint64_t l31; /* q */
    uint64_t l32; /* q */
    uint64_t l33; /* p */
    uint64_t l34; /* low */
    uint64_t l35; /* q */
    uint64_t l36; /* q */
    int64_t l37; /* x */
    int64_t l38; /* y */
    int64_t l39; /* x */
    int64_t l40; /* y */
    void * l41; /* up */
    uint64_t l42; /* l */
    void * l43; /* up */
    uint64_t l44; /* l */
    uint64_t l45; /* v */
    uint64_t l46; /* lo */
    uint64_t l47; /* hi */
    uint8_t l48; /* pb */
    uint64_t l49; /* hi */
    void * l50; /* p */
    void * l51; /* p */
    uint64_t l52; /* k */
    uint64_t l53; /* v */
    void * l54; /* p */
    uint64_t l55; /* next */
    void * l56; /* fr */
    gm_tbl8il92l97ut l57; /* act */
    gm_t833u93mr4iob l58; /* res */
    gm_t76123gfet73g l59; /* f */
    gm_t76123gfet73g l60; /* f */
    uint64_t l61;
    gm_t913bb735pvt5 l62;
    gm_t913bb735pvt5 l63;
    gm_t913bb735pvt5 l64;
    uint64_t l65;
    gm_tf5srh4mp4b3i l66;
    uint64_t l67;
    gm_tf5srh4mp4b3i l68;
    uint64_t l69;
    gm_tf5srh4mp4b3i l70;
    uint64_t l71;
    gm_tf5srh4mp4b3i l72;
    uint64_t l73;
    gm_tf5srh4mp4b3i l74;
    uint64_t l75;
    gm_tf5srh4mp4b3i l76;
    uint64_t l77;
    gm_tf5srh4mp4b3i l78;
    uint64_t l79;
    gm_tf5srh4mp4b3i l80;
    uint64_t l81;
    gm_tf5srh4mp4b3i l82;
    uint64_t l83;
    uint64_t l84;
    uint64_t l85;
    uint64_t l86;
    uint64_t l87;
    uint64_t l88;
    uint64_t l89;
    uint64_t l90;
    uint64_t l91;
    uint64_t l92;
    uint64_t l93;
    void * l94;
    void * l95;
    void * l96;
    void * l97;
    void * l98;
    void * l99;
    void * l100;
    void * l101;
    void * l102;
    void * l103;
    uint8_t l104;
    uint8_t l105;
    uint8_t l106;
    uint8_t l107;
    void * l108;
    uint8_t l109;
    void * l110;
    uint8_t l111;
    uint8_t l112;
    uint8_t l113;
    uint8_t l114;
    uint8_t l115;
    void * l116;
    void * l117;
    void * l118;
    void * l119;
    uint8_t l120;
    gm_tqheog0s00pcc l121;
    uint8_t l122;
    gm_tqheog0s00pcc l123;
    uint64_t l124;
    gm_tqheog0s00pcc l125;
    uint64_t l126;
    gm_t833u93mr4iob l127;
    gm_tqheog0s00pcc l128;
    uint8_t l129;
    gm_tqheog0s00pcc l130;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_vm_view_fo2var1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_wr_word_npte9fs {
    gm_frame h;
    gm_b0_1 ret;
};
GM_NOINLINE int gm_c_vm_run_j1mlbuk_2271(struct gm_fr_vm_run_j1mlbuk *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_arith32_nhlqegp(uint8_t a0, uint8_t a1, uint8_t a2, uint32_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_bc_at_91tc4br(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_bc_pc_vubo137(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_fat_pnqciib(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld1_adb1ani(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld2_gce8h7a(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld4_lj8nmpt(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld8_ecs41ho(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ldn_94iknnm(void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline int64_t gm_f_lo64_91giin8(uint32_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_mask64_vvoc1f6(uint32_t a0);
__attribute__((aligned(4))) void gm_f_put_uint_cddin99(void * a0, gm_b16_8 a1, unsigned __int128 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline int64_t gm_f_sext_g6f00aa(uint64_t a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st1_aqrj474(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st2_lkdmkcq(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st4_38u38jn(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st8_6aops52(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_stn_cbrtno6(void * a0, uint8_t a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_trap_qh84l9d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_vm_consts_1rkbh9t(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((noinline)) gm_b0_1 gm_f_vm_drop_locals_63aeq2c(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_vm_framed_2rvc146(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, uint64_t a4);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_vm_free_3sul3fv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3, uint64_t a4, gm_b16_8 a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_vm_pop_3snfhib(void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((noinline)) void * gm_f_vm_push_2g99aig(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, uint32_t a3);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_vm_raise_ukgt13n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_vm_ret_ng182f0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, uint64_t a3);
__attribute__((aligned(4))) void gm_f_vm_return_qeo1dqj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, uint32_t a2, gm_b16_8 a3);
GM_LONG_FN __attribute__((aligned(4))) void gm_f_vm_run_j1mlbuk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_vm_run_j1mlbuk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_vm_view_fo2var1(void * a0, uint64_t a1, uint64_t a2, uint64_t a3, uint8_t a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_wr_word_npte9fs(void * a0, gm_b16_8 a1, uint64_t a2);
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const uint8_t gm_s588gr73ph5f5[45];
extern const uint8_t gm_sqofr58g480ri[39];
extern const char gm_src6unagr666v56[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srcgc0h5so8ul3j[];
extern const char gm_srch12rfrebvus5[];
extern const char gm_srcnqtpfma6qe4a[];
extern const char gm_srcortc7ha7mjs2[];
extern const char gm_srcq7ohh8h77bn7[];
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_arith32_nhlqegp(uint8_t a0, uint8_t a1, uint8_t a2, uint32_t a3, uint64_t a4, uint64_t a5) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_arith32_nhlqegp F;
    uint8_t gm_l0; /* op */
    uint8_t gm_l1; /* signed */
    uint8_t gm_l2; /* wrap */
    uint32_t gm_l3; /* bits */
    uint64_t gm_l4; /* p */
    uint64_t gm_l5; /* q */
    uint64_t gm_l6; /* mask */
    int64_t gm_l7; /* x */
    int64_t gm_l8; /* y */
    int64_t gm_l9; /* v */
    uint64_t gm_l10; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 531u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    int64_t gm_l11;
    uint64_t gm_l12;
    uint8_t gm_l13;
    uint32_t t6 = gm_l3;
    uint64_t t7 = gm_f_mask64_vvoc1f6(t6);
    gm_l6 = t7;
    uint8_t t8 = gm_l1;
    if (t8) {
        uint64_t t9 = gm_l4;
        uint32_t t10 = gm_l3;
        int64_t t11 = gm_f_sext_g6f00aa(t9, t10);
        gm_l7 = t11;
        uint64_t t12 = gm_l5;
        uint32_t t13 = gm_l3;
        int64_t t14 = gm_f_sext_g6f00aa(t12, t13);
        gm_l8 = t14;
        uint8_t t15 = gm_l0;
        uint8_t t16 = ((t15 == ((uint8_t)0ULL)));
        if (t16) {
            int64_t t17 = gm_l7;
            int64_t t18 = gm_l8;
            int64_t t19 = (int64_t)((uint64_t)t17 + (uint64_t)t18);
            gm_l9 = t19;
        } else {
            uint8_t t20 = gm_l0;
            uint8_t t21 = ((t20 == ((uint8_t)1ULL)));
            if (t21) {
                int64_t t22 = gm_l7;
                int64_t t23 = gm_l8;
                int64_t t24 = (int64_t)((uint64_t)t22 - (uint64_t)t23);
                gm_l11 = t24;
            } else {
                int64_t t25 = gm_l7;
                int64_t t26 = gm_l8;
                int64_t t27 = (int64_t)((uint64_t)t25 * (uint64_t)t26);
                gm_l11 = t27;
            }
            int64_t t28 = gm_l11;
            gm_l9 = t28;
        }
        {
            {
                uint8_t t29 = gm_l2;
                uint8_t t30 = (uint8_t)!t29;
                if (!t30) {
                    goto gm_lb2;
                }
                int64_t t31 = gm_l9;
                uint64_t t32;
                memset(&t32, 0, sizeof t32); memcpy(&t32, ((uint8_t *)&t31), sizeof t32 < 8 ? sizeof t32 : 8);
                uint32_t t33 = gm_l3;
                int64_t t34 = gm_f_sext_g6f00aa(t32, t33);
                int64_t t35 = gm_l9;
                uint8_t t36 = (!(t34 == t35));
                if (!t36) {
                    goto gm_lb2;
                }
                gm_tf5srh4mp4b3i t37;
                memset(&t37, 0, sizeof t37);
                F.ret = t37;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        int64_t t38 = gm_l9;
        uint64_t t39;
        memset(&t39, 0, sizeof t39); memcpy(&t39, ((uint8_t *)&t38), sizeof t39 < 8 ? sizeof t39 : 8);
        uint64_t t40 = gm_l6;
        uint64_t t41 = (uint64_t)(t39 & t40);
        gm_tf5srh4mp4b3i t42;
        GM_ST(uint8_t, (uint8_t *)&t42 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t42 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t42 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t42), t41);
        ((uint8_t *)&t42)[8] = 1;
        F.ret = t42;
        goto gm_fret;
    }
    uint8_t t43 = gm_l0;
    uint8_t t44 = ((t43 == ((uint8_t)0ULL)));
    if (t44) {
        uint64_t t45 = gm_l4;
        uint64_t t46 = gm_l5;
        uint64_t t47 = (uint64_t)((uint64_t)t45 + (uint64_t)t46);
        gm_l10 = t47;
    } else {
        uint8_t t48 = gm_l0;
        uint8_t t49 = ((t48 == ((uint8_t)1ULL)));
        if (t49) {
            uint64_t t50 = gm_l4;
            uint64_t t51 = gm_l5;
            uint64_t t52 = (uint64_t)((uint64_t)t50 - (uint64_t)t51);
            gm_l12 = t52;
        } else {
            uint64_t t53 = gm_l4;
            uint64_t t54 = gm_l5;
            uint64_t t55 = (uint64_t)((uint64_t)t53 * (uint64_t)t54);
            gm_l12 = t55;
        }
        uint64_t t56 = gm_l12;
        gm_l10 = t56;
    }
    {
        {
            uint8_t t57 = gm_l2;
            uint8_t t58 = (uint8_t)!t57;
            if (!t58) {
                goto gm_lb4;
            }
            uint8_t t59 = gm_l0;
            uint8_t t60 = ((t59 == ((uint8_t)1ULL)));
            if (t60) {
                uint64_t t61 = gm_l4;
                uint64_t t62 = gm_l5;
                uint8_t t63 = (t61 < t62);
                gm_l13 = t63;
            } else {
                uint64_t t64 = gm_l10;
                uint64_t t65 = gm_l6;
                uint8_t t66 = (t64 > t65);
                gm_l13 = t66;
            }
            uint8_t t67 = gm_l13;
            if (!t67) {
                goto gm_lb4;
            }
            gm_tf5srh4mp4b3i t68;
            memset(&t68, 0, sizeof t68);
            F.ret = t68;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    uint64_t t69 = gm_l10;
    uint64_t t70 = gm_l6;
    uint64_t t71 = (uint64_t)(t69 & t70);
    gm_tf5srh4mp4b3i t72;
    GM_ST(uint8_t, (uint8_t *)&t72 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t72 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t72 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t72), t71);
    ((uint8_t *)&t72)[8] = 1;
    F.ret = t72;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_bc_at_91tc4br(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bc_at_91tc4br F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* k */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    void * t4 = (void *)(((uint8_t *)t2) + (uintptr_t)t3 * 16);
    void * t5 = t4;
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_bc_pc_vubo137(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bc_pc_vubo137 F;
    void * gm_l0; /* start */
    void * gm_l1; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l1;
    uint64_t t3 = (uintptr_t)t2;
    void * t4 = gm_l0;
    uint64_t t5 = (uintptr_t)t4;
    uint64_t x8 = t3;
    uint64_t r6 = (uint64_t)(x8 - t5); bool o7 = r6 > x8;
    if (o7) gm_trap("integer overflow in `-`", gm_src6unagr666v56, 595, 50);
    uint64_t t9 = r6;
    if (((uint64_t)16ULL) == 0) gm_trap("division by zero", gm_src6unagr666v56, 595, 49);
    uint64_t t10 = (uint64_t)(t9 / ((uint64_t)16ULL));
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_fat_pnqciib(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fat_pnqciib F;
    void * gm_l0; /* regs */
    uint64_t gm_l1; /* o */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = t2;
    uint64_t t4 = gm_l1;
    void * t5 = (void *)(((uint8_t *)t3) + (uintptr_t)t4 * 1);
    void * t6 = t5;
    F.ret = t6;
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
            uint64_t t17 = (uint64_t)((uint64_t)t16 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t17;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld1_adb1ani(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ld1_adb1ani F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1));
    uint64_t t4 = (uint64_t)t3;
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld2_gce8h7a(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ld2_gce8h7a F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1));
    uint64_t t4 = (uint64_t)t3;
    void * t5 = gm_l0;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1));
    uint64_t t7 = (uint64_t)t6;
    unsigned __int128 n8 = (unsigned __int128)((uint64_t)8ULL);
    if (n8 >= 64) gm_trap_shift((uint64_t)n8, "u64", gm_src6unagr666v56, 261, 50);
    uint64_t r9 = (uint64_t)((uint64_t)t7 << (int)n8);
    bool o10 = (uint64_t)(r9 >> (int)n8) != t7;
    if (o10) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 261, 50);
    uint64_t t11 = r9;
    uint64_t t12 = (uint64_t)(t4 | t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld4_lj8nmpt(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ld4_lj8nmpt F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1));
    uint64_t t4 = (uint64_t)t3;
    void * t5 = gm_l0;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1));
    uint64_t t7 = (uint64_t)t6;
    unsigned __int128 n8 = (unsigned __int128)((uint64_t)8ULL);
    if (n8 >= 64) gm_trap_shift((uint64_t)n8, "u64", gm_src6unagr666v56, 264, 50);
    uint64_t r9 = (uint64_t)((uint64_t)t7 << (int)n8);
    bool o10 = (uint64_t)(r9 >> (int)n8) != t7;
    if (o10) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 264, 50);
    uint64_t t11 = r9;
    uint64_t t12 = (uint64_t)(t4 | t11);
    void * t13 = gm_l0;
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)((uint64_t)2ULL) * 1));
    uint64_t t15 = (uint64_t)t14;
    unsigned __int128 n16 = (unsigned __int128)((uint64_t)16ULL);
    if (n16 >= 64) gm_trap_shift((uint64_t)n16, "u64", gm_src6unagr666v56, 264, 69);
    uint64_t r17 = (uint64_t)((uint64_t)t15 << (int)n16);
    bool o18 = (uint64_t)(r17 >> (int)n16) != t15;
    if (o18) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 264, 69);
    uint64_t t19 = r17;
    uint64_t t20 = (uint64_t)(t12 | t19);
    void * t21 = gm_l0;
    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)((uint64_t)3ULL) * 1));
    uint64_t t23 = (uint64_t)t22;
    unsigned __int128 n24 = (unsigned __int128)((uint64_t)24ULL);
    if (n24 >= 64) gm_trap_shift((uint64_t)n24, "u64", gm_src6unagr666v56, 264, 89);
    uint64_t r25 = (uint64_t)((uint64_t)t23 << (int)n24);
    bool o26 = (uint64_t)(r25 >> (int)n24) != t23;
    if (o26) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 264, 89);
    uint64_t t27 = r25;
    uint64_t t28 = (uint64_t)(t20 | t27);
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ld8_ecs41ho(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ld8_ecs41ho F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1));
    uint64_t t4 = (uint64_t)t3;
    void * t5 = gm_l0;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1));
    uint64_t t7 = (uint64_t)t6;
    unsigned __int128 n8 = (unsigned __int128)((uint64_t)8ULL);
    if (n8 >= 64) gm_trap_shift((uint64_t)n8, "u64", gm_src6unagr666v56, 267, 50);
    uint64_t r9 = (uint64_t)((uint64_t)t7 << (int)n8);
    bool o10 = (uint64_t)(r9 >> (int)n8) != t7;
    if (o10) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 267, 50);
    uint64_t t11 = r9;
    uint64_t t12 = (uint64_t)(t4 | t11);
    void * t13 = gm_l0;
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)((uint64_t)2ULL) * 1));
    uint64_t t15 = (uint64_t)t14;
    unsigned __int128 n16 = (unsigned __int128)((uint64_t)16ULL);
    if (n16 >= 64) gm_trap_shift((uint64_t)n16, "u64", gm_src6unagr666v56, 267, 69);
    uint64_t r17 = (uint64_t)((uint64_t)t15 << (int)n16);
    bool o18 = (uint64_t)(r17 >> (int)n16) != t15;
    if (o18) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 267, 69);
    uint64_t t19 = r17;
    uint64_t t20 = (uint64_t)(t12 | t19);
    void * t21 = gm_l0;
    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)((uint64_t)3ULL) * 1));
    uint64_t t23 = (uint64_t)t22;
    unsigned __int128 n24 = (unsigned __int128)((uint64_t)24ULL);
    if (n24 >= 64) gm_trap_shift((uint64_t)n24, "u64", gm_src6unagr666v56, 267, 89);
    uint64_t r25 = (uint64_t)((uint64_t)t23 << (int)n24);
    bool o26 = (uint64_t)(r25 >> (int)n24) != t23;
    if (o26) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 267, 89);
    uint64_t t27 = r25;
    uint64_t t28 = (uint64_t)(t20 | t27);
    void * t29 = gm_l0;
    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t29) + (uintptr_t)((uint64_t)4ULL) * 1));
    uint64_t t31 = (uint64_t)t30;
    unsigned __int128 n32 = (unsigned __int128)((uint64_t)32ULL);
    if (n32 >= 64) gm_trap_shift((uint64_t)n32, "u64", gm_src6unagr666v56, 267, 109);
    uint64_t r33 = (uint64_t)((uint64_t)t31 << (int)n32);
    bool o34 = (uint64_t)(r33 >> (int)n32) != t31;
    if (o34) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 267, 109);
    uint64_t t35 = r33;
    uint64_t t36 = (uint64_t)(t28 | t35);
    void * t37 = gm_l0;
    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)t37) + (uintptr_t)((uint64_t)5ULL) * 1));
    uint64_t t39 = (uint64_t)t38;
    unsigned __int128 n40 = (unsigned __int128)((uint64_t)40ULL);
    if (n40 >= 64) gm_trap_shift((uint64_t)n40, "u64", gm_src6unagr666v56, 267, 129);
    uint64_t r41 = (uint64_t)((uint64_t)t39 << (int)n40);
    bool o42 = (uint64_t)(r41 >> (int)n40) != t39;
    if (o42) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 267, 129);
    uint64_t t43 = r41;
    uint64_t t44 = (uint64_t)(t36 | t43);
    void * t45 = gm_l0;
    uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)t45) + (uintptr_t)((uint64_t)6ULL) * 1));
    uint64_t t47 = (uint64_t)t46;
    unsigned __int128 n48 = (unsigned __int128)((uint64_t)48ULL);
    if (n48 >= 64) gm_trap_shift((uint64_t)n48, "u64", gm_src6unagr666v56, 267, 149);
    uint64_t r49 = (uint64_t)((uint64_t)t47 << (int)n48);
    bool o50 = (uint64_t)(r49 >> (int)n48) != t47;
    if (o50) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 267, 149);
    uint64_t t51 = r49;
    uint64_t t52 = (uint64_t)(t44 | t51);
    void * t53 = gm_l0;
    uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)t53) + (uintptr_t)((uint64_t)7ULL) * 1));
    uint64_t t55 = (uint64_t)t54;
    unsigned __int128 n56 = (unsigned __int128)((uint64_t)56ULL);
    if (n56 >= 64) gm_trap_shift((uint64_t)n56, "u64", gm_src6unagr666v56, 267, 169);
    uint64_t r57 = (uint64_t)((uint64_t)t55 << (int)n56);
    bool o58 = (uint64_t)(r57 >> (int)n56) != t55;
    if (o58) gm_trap("integer overflow in `<<`", gm_src6unagr666v56, 267, 169);
    uint64_t t59 = r57;
    uint64_t t60 = (uint64_t)(t52 | t59);
    F.ret = t60;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_ldn_94iknnm(void * a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ldn_94iknnm F;
    void * gm_l0; /* p */
    uint8_t gm_l1; /* size */
    GM_STACK_CHECK_SHALLOW(&F, 143u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    uint64_t gm_l3;
    uint64_t gm_l4;
    uint8_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint8_t)8ULL)));
    if (t3) {
        void * t4 = gm_l0;
        uint64_t t5 = gm_f_ld8_ecs41ho(t4);
        gm_l2 = t5;
    } else {
        uint8_t t6 = gm_l1;
        uint8_t t7 = ((t6 == ((uint8_t)4ULL)));
        if (t7) {
            void * t8 = gm_l0;
            uint64_t t9 = gm_f_ld4_lj8nmpt(t8);
            gm_l3 = t9;
        } else {
            uint8_t t10 = gm_l1;
            uint8_t t11 = ((t10 == ((uint8_t)1ULL)));
            if (t11) {
                void * t12 = gm_l0;
                uint64_t t13 = gm_f_ld1_adb1ani(t12);
                gm_l4 = t13;
            } else {
                void * t14 = gm_l0;
                uint64_t t15 = gm_f_ld2_gce8h7a(t14);
                gm_l4 = t15;
            }
            uint64_t t16 = gm_l4;
            gm_l3 = t16;
        }
        uint64_t t17 = gm_l3;
        gm_l2 = t17;
    }
    uint64_t t18 = gm_l2;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline int64_t gm_f_lo64_91giin8(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lo64_91giin8 F;
    uint32_t gm_l0; /* bits */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    int64_t gm_l1;
    uint32_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint32_t)64ULL));
    if (t3) {
        gm_l1 = ((int64_t)(-9223372036854775807LL - 1));
    } else {
        uint64_t t4 = (uint64_t)~((uint64_t)0ULL);
        uint32_t t5 = gm_l0;
        uint32_t t6 = (uint32_t)((uint32_t)t5 - (uint32_t)((uint32_t)1ULL));
        uint64_t t7 = (uint64_t)t6;
        unsigned __int128 n8 = (unsigned __int128)t7;
        if (n8 >= 64) gm_trap_shift((uint64_t)n8, "u64", gm_srch12rfrebvus5, 20, 75);
        uint64_t t9 = (uint64_t)((uint64_t)t4 << (int)n8);
        int64_t t10;
        memset(&t10, 0, sizeof t10); memcpy(&t10, ((uint8_t *)&t9), sizeof t10 < 8 ? sizeof t10 : 8);
        gm_l1 = t10;
    }
    int64_t t11 = gm_l1;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_mask64_vvoc1f6(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mask64_vvoc1f6 F;
    uint32_t gm_l0; /* bits */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l1;
    uint32_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint32_t)64ULL));
    if (t3) {
        uint64_t t4 = (uint64_t)~((uint64_t)0ULL);
        gm_l1 = t4;
    } else {
        uint32_t t5 = gm_l0;
        uint64_t t6 = (uint64_t)t5;
        unsigned __int128 n7 = (unsigned __int128)t6;
        if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_srch12rfrebvus5, 7, 69);
        uint64_t t8 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n7);
        uint64_t t9 = (uint64_t)((uint64_t)t8 - (uint64_t)((uint64_t)1ULL));
        gm_l1 = t9;
    }
    uint64_t t10 = gm_l1;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline int64_t gm_f_sext_g6f00aa(uint64_t a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sext_g6f00aa F;
    uint64_t gm_l0; /* v */
    uint32_t gm_l1; /* bits */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t gm_l2;
    {
        {
            uint32_t t7 = gm_l1;
            uint8_t t8 = ((t7 == ((uint32_t)8ULL)));
            if (!t8) {
                goto gm_lb2;
            }
            uint64_t t9 = gm_l0;
            uint8_t t10 = (uint8_t)t9;
            int8_t t11;
            memset(&t11, 0, sizeof t11); memcpy(&t11, ((uint8_t *)&t10), sizeof t11 < 1 ? sizeof t11 : 1);
            int64_t t12 = (int64_t)t11;
            gm_l2 = t12;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint32_t t13 = gm_l1;
            uint8_t t14 = ((t13 == ((uint32_t)16ULL)));
            if (!t14) {
                goto gm_lb3;
            }
            uint64_t t15 = gm_l0;
            uint16_t t16 = (uint16_t)t15;
            int16_t t17;
            memset(&t17, 0, sizeof t17); memcpy(&t17, ((uint8_t *)&t16), sizeof t17 < 2 ? sizeof t17 : 2);
            int64_t t18 = (int64_t)t17;
            gm_l2 = t18;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint32_t t19 = gm_l1;
            uint8_t t20 = ((t19 == ((uint32_t)32ULL)));
            if (!t20) {
                goto gm_lb4;
            }
            uint64_t t21 = gm_l0;
            uint32_t t22 = (uint32_t)t21;
            int32_t t23;
            memset(&t23, 0, sizeof t23); memcpy(&t23, ((uint8_t *)&t22), sizeof t23 < 4 ? sizeof t23 : 4);
            int64_t t24 = (int64_t)t23;
            gm_l2 = t24;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint64_t t25 = gm_l0;
            int64_t t26;
            memset(&t26, 0, sizeof t26); memcpy(&t26, ((uint8_t *)&t25), sizeof t26 < 8 ? sizeof t26 : 8);
            gm_l2 = t26;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srch12rfrebvus5, 11, 41);
    }
gm_lb1:;
    int64_t t27 = gm_l2;
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st1_aqrj474(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_st1_aqrj474 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    if (!((uint64_t)(t3) <= 255ULL)) gm_trap("integer conversion out of range", gm_src6unagr666v56, 270, 38);
    uint8_t t4 = (uint8_t)t3;
    GM_ST(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1), t4);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st2_lkdmkcq(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_st2_lkdmkcq F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint8_t t4 = (uint8_t)t3;
    GM_ST(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1), t4);
    void * t5 = gm_l0;
    uint64_t t6 = gm_l1;
    unsigned __int128 n7 = (unsigned __int128)((uint64_t)8ULL);
    if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_src6unagr666v56, 275, 13);
    uint64_t t8 = (uint64_t)(t6 >> (int)n7);
    uint8_t t9 = (uint8_t)t8;
    GM_ST(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st4_38u38jn(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_st4_38u38jn F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint8_t t4 = (uint8_t)t3;
    GM_ST(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1), t4);
    void * t5 = gm_l0;
    uint64_t t6 = gm_l1;
    unsigned __int128 n7 = (unsigned __int128)((uint64_t)8ULL);
    if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_src6unagr666v56, 281, 13);
    uint64_t t8 = (uint64_t)(t6 >> (int)n7);
    uint8_t t9 = (uint8_t)t8;
    GM_ST(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1), t9);
    void * t10 = gm_l0;
    uint64_t t11 = gm_l1;
    unsigned __int128 n12 = (unsigned __int128)((uint64_t)16ULL);
    if (n12 >= 64) gm_trap_shift((uint64_t)n12, "u64", gm_src6unagr666v56, 282, 13);
    uint64_t t13 = (uint64_t)(t11 >> (int)n12);
    uint8_t t14 = (uint8_t)t13;
    GM_ST(uint8_t, (((uint8_t *)t10) + (uintptr_t)((uint64_t)2ULL) * 1), t14);
    void * t15 = gm_l0;
    uint64_t t16 = gm_l1;
    unsigned __int128 n17 = (unsigned __int128)((uint64_t)24ULL);
    if (n17 >= 64) gm_trap_shift((uint64_t)n17, "u64", gm_src6unagr666v56, 283, 13);
    uint64_t t18 = (uint64_t)(t16 >> (int)n17);
    uint8_t t19 = (uint8_t)t18;
    GM_ST(uint8_t, (((uint8_t *)t15) + (uintptr_t)((uint64_t)3ULL) * 1), t19);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st8_6aops52(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_st8_6aops52 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    uint8_t t4 = (uint8_t)t3;
    GM_ST(uint8_t, (((uint8_t *)t2) + (uintptr_t)((uint64_t)0ULL) * 1), t4);
    void * t5 = gm_l0;
    uint64_t t6 = gm_l1;
    unsigned __int128 n7 = (unsigned __int128)((uint64_t)8ULL);
    if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_src6unagr666v56, 289, 13);
    uint64_t t8 = (uint64_t)(t6 >> (int)n7);
    uint8_t t9 = (uint8_t)t8;
    GM_ST(uint8_t, (((uint8_t *)t5) + (uintptr_t)((uint64_t)1ULL) * 1), t9);
    void * t10 = gm_l0;
    uint64_t t11 = gm_l1;
    unsigned __int128 n12 = (unsigned __int128)((uint64_t)16ULL);
    if (n12 >= 64) gm_trap_shift((uint64_t)n12, "u64", gm_src6unagr666v56, 290, 13);
    uint64_t t13 = (uint64_t)(t11 >> (int)n12);
    uint8_t t14 = (uint8_t)t13;
    GM_ST(uint8_t, (((uint8_t *)t10) + (uintptr_t)((uint64_t)2ULL) * 1), t14);
    void * t15 = gm_l0;
    uint64_t t16 = gm_l1;
    unsigned __int128 n17 = (unsigned __int128)((uint64_t)24ULL);
    if (n17 >= 64) gm_trap_shift((uint64_t)n17, "u64", gm_src6unagr666v56, 291, 13);
    uint64_t t18 = (uint64_t)(t16 >> (int)n17);
    uint8_t t19 = (uint8_t)t18;
    GM_ST(uint8_t, (((uint8_t *)t15) + (uintptr_t)((uint64_t)3ULL) * 1), t19);
    void * t20 = gm_l0;
    uint64_t t21 = gm_l1;
    unsigned __int128 n22 = (unsigned __int128)((uint64_t)32ULL);
    if (n22 >= 64) gm_trap_shift((uint64_t)n22, "u64", gm_src6unagr666v56, 292, 13);
    uint64_t t23 = (uint64_t)(t21 >> (int)n22);
    uint8_t t24 = (uint8_t)t23;
    GM_ST(uint8_t, (((uint8_t *)t20) + (uintptr_t)((uint64_t)4ULL) * 1), t24);
    void * t25 = gm_l0;
    uint64_t t26 = gm_l1;
    unsigned __int128 n27 = (unsigned __int128)((uint64_t)40ULL);
    if (n27 >= 64) gm_trap_shift((uint64_t)n27, "u64", gm_src6unagr666v56, 293, 13);
    uint64_t t28 = (uint64_t)(t26 >> (int)n27);
    uint8_t t29 = (uint8_t)t28;
    GM_ST(uint8_t, (((uint8_t *)t25) + (uintptr_t)((uint64_t)5ULL) * 1), t29);
    void * t30 = gm_l0;
    uint64_t t31 = gm_l1;
    unsigned __int128 n32 = (unsigned __int128)((uint64_t)48ULL);
    if (n32 >= 64) gm_trap_shift((uint64_t)n32, "u64", gm_src6unagr666v56, 294, 13);
    uint64_t t33 = (uint64_t)(t31 >> (int)n32);
    uint8_t t34 = (uint8_t)t33;
    GM_ST(uint8_t, (((uint8_t *)t30) + (uintptr_t)((uint64_t)6ULL) * 1), t34);
    void * t35 = gm_l0;
    uint64_t t36 = gm_l1;
    unsigned __int128 n37 = (unsigned __int128)((uint64_t)56ULL);
    if (n37 >= 64) gm_trap_shift((uint64_t)n37, "u64", gm_src6unagr666v56, 295, 13);
    uint64_t t38 = (uint64_t)(t36 >> (int)n37);
    uint8_t t39 = (uint8_t)t38;
    GM_ST(uint8_t, (((uint8_t *)t35) + (uintptr_t)((uint64_t)7ULL) * 1), t39);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_stn_cbrtno6(void * a0, uint8_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stn_cbrtno6 F;
    void * gm_l0; /* p */
    uint8_t gm_l1; /* size */
    uint64_t gm_l2; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 87u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint8_t)8ULL)));
    if (t3) {
        void * t4 = gm_l0;
        uint64_t t5 = gm_l2;
        gm_f_st8_6aops52(t4, t5);
    } else {
        uint8_t t6 = gm_l1;
        uint8_t t7 = ((t6 == ((uint8_t)4ULL)));
        if (t7) {
            void * t8 = gm_l0;
            uint64_t t9 = gm_l2;
            gm_f_st4_38u38jn(t8, t9);
        } else {
            uint8_t t10 = gm_l1;
            uint8_t t11 = ((t10 == ((uint8_t)1ULL)));
            if (t11) {
                void * t12 = gm_l0;
                uint64_t t13 = gm_l2;
                gm_f_st1_aqrj474(t12, t13);
            } else {
                void * t14 = gm_l0;
                uint64_t t15 = gm_l2;
                gm_f_st2_lkdmkcq(t14, t15);
            }
        }
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_view_qalkbv1 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* len */
    uint8_t gm_l3; /* write */
    uint64_t gm_l4; /* p */
    void * gm_l5; /* pg */
    void * gm_l6; /* ss */
    uint64_t gm_l7; /* rel */
    uint64_t gm_l8; /* i */
    void * gm_l9; /* s */
    uint64_t gm_l10; /* off */
    GM_STACK_CHECK_SHALLOW(&F, 514u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 40));
    uint64_t t5 = (uint64_t)((uint64_t)t2 - (uint64_t)t4);
    unsigned __int128 n6 = (unsigned __int128)((uint64_t)12ULL);
    if (n6 >= 64) gm_trap_shift((uint64_t)n6, "u64", gm_srcq7ohh8h77bn7, 209, 10);
    uint64_t t7 = (uint64_t)(t5 >> (int)n6);
    gm_l4 = t7;
    uint64_t t8 = gm_l4;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 8));
    uint64_t t11 = (uint64_t)t10;
    uint8_t t12 = (t8 >= t11);
    if (t12) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    uint64_t t15 = gm_l4;
    uint64_t t16 = gm_f_us_cuv01fp(t15);
    void * t17 = (void *)(((uint8_t *)t14) + (uintptr_t)t16 * 32);
    gm_l5 = t17;
    void * t18 = gm_l5;
    uint8_t t19 = (uint8_t)(GM_LD(void *, ((uint8_t *)t18)) != 0);
    if (t19) {
        void * t20 = GM_LD(void *, ((uint8_t *)t18));
        gm_l6 = t20;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    void * t22 = gm_l5;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 8));
    uint64_t x26 = t21;
    uint64_t r24 = (uint64_t)(x26 - t23); bool o25 = r24 > x26;
    if (o25) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 213, 12);
    uint64_t t27 = r24;
    gm_l7 = t27;
    uint64_t t28 = gm_l7;
    void * t29 = gm_l5;
    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 16));
    unsigned __int128 n31 = (unsigned __int128)t30;
    if (n31 >= 64) gm_trap_shift((uint64_t)n31, "u64", gm_srcq7ohh8h77bn7, 214, 10);
    uint64_t t32 = (uint64_t)(t28 >> (int)n31);
    gm_l8 = t32;
    void * t33 = gm_l6;
    uint64_t t34 = gm_l8;
    uint64_t t35 = gm_f_us_cuv01fp(t34);
    void * t36 = (void *)(((uint8_t *)t33) + (uintptr_t)t35 * 24);
    gm_l9 = t36;
    uint64_t t37 = gm_l7;
    uint64_t t38 = gm_l8;
    void * t39 = gm_l5;
    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 16));
    unsigned __int128 n41 = (unsigned __int128)t40;
    if (n41 >= 64) gm_trap_shift((uint64_t)n41, "u64", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t r42 = (uint64_t)((uint64_t)t38 << (int)n41);
    bool o43 = (uint64_t)(r42 >> (int)n41) != t38;
    if (o43) gm_trap("integer overflow in `<<`", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t t44 = r42;
    uint64_t x47 = t37;
    uint64_t r45 = (uint64_t)(x47 - t44); bool o46 = r45 > x47;
    if (o46) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 216, 12);
    uint64_t t48 = r45;
    gm_l10 = t48;
    void * t49 = gm_l9;
    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t49) + 17));
    uint8_t t51 = (uint8_t)!t50;
    if (t51) {
        gm_l13 = ((uint8_t)1);
    } else {
        uint64_t t52 = gm_l2;
        void * t53 = gm_l9;
        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 8));
        uint8_t t55 = (t52 > t54);
        gm_l13 = t55;
    }
    uint8_t t56 = gm_l13;
    if (t56) {
        gm_l12 = ((uint8_t)1);
    } else {
        uint64_t t57 = gm_l10;
        void * t58 = gm_l9;
        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t58) + 8));
        uint64_t t60 = gm_l2;
        uint64_t x63 = t59;
        uint64_t r61 = (uint64_t)(x63 - t60); bool o62 = r61 > x63;
        if (o62) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 217, 44);
        uint64_t t64 = r61;
        uint8_t t65 = (t57 > t64);
        gm_l12 = t65;
    }
    uint8_t t66 = gm_l12;
    if (t66) {
        gm_l11 = ((uint8_t)1);
    } else {
        uint8_t t67 = gm_l3;
        if (t67) {
            void * t68 = gm_l9;
            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)t68) + 18));
            uint8_t t70 = (uint8_t)!t69;
            gm_l14 = t70;
        } else {
            gm_l14 = ((uint8_t)0);
        }
        uint8_t t71 = gm_l14;
        gm_l11 = t71;
    }
    uint8_t t72 = gm_l11;
    if (t72) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t73 = gm_l9;
    void * t74 = GM_LD(void *, ((uint8_t *)t73));
    uint64_t t75 = gm_l10;
    uint64_t t76 = gm_f_us_cuv01fp(t75);
    void * t77 = (void *)(((uint8_t *)t74) + (uintptr_t)t76 * 1);
    void * t78 = t77;
    F.ret = t78;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_vm_consts_1rkbh9t(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_vm_consts_1rkbh9t F;
    void * gm_l0; /* code */
    void * gm_l1; /* regs */
    uint64_t gm_l2; /* cr */
    void * gm_l3; /* cs */
    uint64_t gm_l4; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 202u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 112) + 8));
    uint8_t t7 = (t6 > ((uint64_t)0ULL));
    if (t7) {
        void * t8 = gm_l0;
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 96));
        if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srcortc7ha7mjs2, 84, 18);
        uint64_t t10 = (uint64_t)(t9 / ((uint64_t)8ULL));
        uint64_t t11 = gm_f_us_cuv01fp(t10);
        gm_l2 = t11;
        void * t12 = gm_l0;
        void * t13 = GM_LD(void *, (((uint8_t *)t12) + 112));
        gm_l3 = t13;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t14 = gm_l4;
                void * t15 = gm_l0;
                uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t15) + 112) + 8));
                uint8_t t17 = (t14 < t16);
                if (!t17) {
                    goto gm_lb1;
                }
                {
                    void * t18 = gm_l1;
                    uint64_t t19 = gm_l2;
                    uint64_t t20 = gm_l4;
                    uint64_t r21; bool o22 = __builtin_add_overflow(t19, t20, &r21);
                    if (o22) gm_trap("integer overflow in `+`", gm_srcortc7ha7mjs2, 88, 18);
                    uint64_t t23 = r21;
                    void * t24 = gm_l3;
                    uint64_t t25 = gm_l4;
                    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t24) + (uintptr_t)t25 * 8));
                    GM_ST(uint64_t, (((uint8_t *)t18) + (uintptr_t)t23 * 8), t26);
                    uint64_t t27 = gm_l4;
                    uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
                    if (o29) gm_trap("integer overflow in `+`", gm_srcortc7ha7mjs2, 89, 13);
                    uint64_t t30 = r28;
                    gm_l4 = t30;
                }
gm_lb3:;
            }
        }
gm_lb1:;
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_vm_pop_3snfhib(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_vm_pop_3snfhib F;
    void * gm_l0; /* m */
    void * gm_l1; /* r */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 80));
    GM_ST(uint64_t, ((((uint8_t *)t2) + 288) + 40), t4);
    void * t5 = gm_l0;
    void * t6 = gm_l1;
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t6) + 80) + 8));
    GM_ST(uint64_t, ((((uint8_t *)t5) + 288) + 48), t7);
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)t9) + 672));
    uint32_t t11 = (uint32_t)((uint32_t)t10 - (uint32_t)((uint32_t)1ULL));
    GM_ST(uint32_t, (((uint8_t *)t8) + 672), t11);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_vm_view_fo2var1(void * a0, uint64_t a1, uint64_t a2, uint64_t a3, uint8_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_vm_view_fo2var1 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* size */
    uint64_t gm_l3; /* align */
    uint8_t gm_l4; /* write */
    GM_STACK_CHECK_SHALLOW(&F, 123u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l3;
    uint64_t x6 = t3;
    uint64_t r4 = (uint64_t)(x6 - ((uint64_t)1ULL)); bool o5 = r4 > x6;
    if (o5) gm_trap("integer overflow in `-`", gm_src6unagr666v56, 312, 16);
    uint64_t t7 = r4;
    uint64_t t8 = (uint64_t)(t2 & t7);
    uint8_t t9 = (!(t8 == ((uint64_t)0ULL)));
    if (t9) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t10 = gm_l0;
    void * t11 = (void *)(((uint8_t *)t10) + 112);
    uint64_t t12 = gm_l1;
    uint64_t t13 = gm_l2;
    uint8_t t14 = gm_l4;
    void * t15 = gm_f_view_qalkbv1(t11, t12, t13, t14);
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_wr_word_npte9fs(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_wr_word_npte9fs F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 17));
    if (t3) {
        uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t5 = ((t4 == ((uint64_t)8ULL)));
        if (t5) {
            void * t6 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t7, gm_srcnqtpfma6qe4a, 342, 13);
            uint64_t t8 = gm_l2;
            uint8_t t9 = (uint8_t)t8;
            GM_ST(uint8_t, (((uint8_t *)t6) + (uintptr_t)((uint64_t)0ULL) * 1), t9);
            void * t10 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t11, gm_srcnqtpfma6qe4a, 343, 13);
            uint64_t t12 = gm_l2;
            unsigned __int128 n13 = (unsigned __int128)((uint64_t)8ULL);
            if (n13 >= 64) gm_trap_shift((uint64_t)n13, "u64", gm_srcnqtpfma6qe4a, 343, 21);
            uint64_t t14 = (uint64_t)(t12 >> (int)n13);
            uint8_t t15 = (uint8_t)t14;
            GM_ST(uint8_t, (((uint8_t *)t10) + (uintptr_t)((uint64_t)1ULL) * 1), t15);
            void * t16 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t17, gm_srcnqtpfma6qe4a, 344, 13);
            uint64_t t18 = gm_l2;
            unsigned __int128 n19 = (unsigned __int128)((uint64_t)16ULL);
            if (n19 >= 64) gm_trap_shift((uint64_t)n19, "u64", gm_srcnqtpfma6qe4a, 344, 21);
            uint64_t t20 = (uint64_t)(t18 >> (int)n19);
            uint8_t t21 = (uint8_t)t20;
            GM_ST(uint8_t, (((uint8_t *)t16) + (uintptr_t)((uint64_t)2ULL) * 1), t21);
            void * t22 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t23, gm_srcnqtpfma6qe4a, 345, 13);
            uint64_t t24 = gm_l2;
            unsigned __int128 n25 = (unsigned __int128)((uint64_t)24ULL);
            if (n25 >= 64) gm_trap_shift((uint64_t)n25, "u64", gm_srcnqtpfma6qe4a, 345, 21);
            uint64_t t26 = (uint64_t)(t24 >> (int)n25);
            uint8_t t27 = (uint8_t)t26;
            GM_ST(uint8_t, (((uint8_t *)t22) + (uintptr_t)((uint64_t)3ULL) * 1), t27);
            void * t28 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t29, gm_srcnqtpfma6qe4a, 346, 13);
            uint64_t t30 = gm_l2;
            unsigned __int128 n31 = (unsigned __int128)((uint64_t)32ULL);
            if (n31 >= 64) gm_trap_shift((uint64_t)n31, "u64", gm_srcnqtpfma6qe4a, 346, 21);
            uint64_t t32 = (uint64_t)(t30 >> (int)n31);
            uint8_t t33 = (uint8_t)t32;
            GM_ST(uint8_t, (((uint8_t *)t28) + (uintptr_t)((uint64_t)4ULL) * 1), t33);
            void * t34 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t35, gm_srcnqtpfma6qe4a, 347, 13);
            uint64_t t36 = gm_l2;
            unsigned __int128 n37 = (unsigned __int128)((uint64_t)40ULL);
            if (n37 >= 64) gm_trap_shift((uint64_t)n37, "u64", gm_srcnqtpfma6qe4a, 347, 21);
            uint64_t t38 = (uint64_t)(t36 >> (int)n37);
            uint8_t t39 = (uint8_t)t38;
            GM_ST(uint8_t, (((uint8_t *)t34) + (uintptr_t)((uint64_t)5ULL) * 1), t39);
            void * t40 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)6ULL) >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)((uint64_t)6ULL), t41, gm_srcnqtpfma6qe4a, 348, 13);
            uint64_t t42 = gm_l2;
            unsigned __int128 n43 = (unsigned __int128)((uint64_t)48ULL);
            if (n43 >= 64) gm_trap_shift((uint64_t)n43, "u64", gm_srcnqtpfma6qe4a, 348, 21);
            uint64_t t44 = (uint64_t)(t42 >> (int)n43);
            uint8_t t45 = (uint8_t)t44;
            GM_ST(uint8_t, (((uint8_t *)t40) + (uintptr_t)((uint64_t)6ULL) * 1), t45);
            void * t46 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)7ULL) >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)((uint64_t)7ULL), t47, gm_srcnqtpfma6qe4a, 349, 13);
            uint64_t t48 = gm_l2;
            unsigned __int128 n49 = (unsigned __int128)((uint64_t)56ULL);
            if (n49 >= 64) gm_trap_shift((uint64_t)n49, "u64", gm_srcnqtpfma6qe4a, 349, 21);
            uint64_t t50 = (uint64_t)(t48 >> (int)n49);
            uint8_t t51 = (uint8_t)t50;
            GM_ST(uint8_t, (((uint8_t *)t46) + (uintptr_t)((uint64_t)7ULL) * 1), t51);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t53 = ((t52 == ((uint64_t)1ULL)));
        if (t53) {
            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t55, gm_srcnqtpfma6qe4a, 353, 13);
            uint64_t t56 = gm_l2;
            uint8_t t57 = (uint8_t)t56;
            GM_ST(uint8_t, (((uint8_t *)t54) + (uintptr_t)((uint64_t)0ULL) * 1), t57);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t59 = ((t58 == ((uint64_t)4ULL)));
        if (t59) {
            void * t60 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t61, gm_srcnqtpfma6qe4a, 357, 13);
            uint64_t t62 = gm_l2;
            uint8_t t63 = (uint8_t)t62;
            GM_ST(uint8_t, (((uint8_t *)t60) + (uintptr_t)((uint64_t)0ULL) * 1), t63);
            void * t64 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t65, gm_srcnqtpfma6qe4a, 358, 13);
            uint64_t t66 = gm_l2;
            unsigned __int128 n67 = (unsigned __int128)((uint64_t)8ULL);
            if (n67 >= 64) gm_trap_shift((uint64_t)n67, "u64", gm_srcnqtpfma6qe4a, 358, 21);
            uint64_t t68 = (uint64_t)(t66 >> (int)n67);
            uint8_t t69 = (uint8_t)t68;
            GM_ST(uint8_t, (((uint8_t *)t64) + (uintptr_t)((uint64_t)1ULL) * 1), t69);
            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t71)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t71, gm_srcnqtpfma6qe4a, 359, 13);
            uint64_t t72 = gm_l2;
            unsigned __int128 n73 = (unsigned __int128)((uint64_t)16ULL);
            if (n73 >= 64) gm_trap_shift((uint64_t)n73, "u64", gm_srcnqtpfma6qe4a, 359, 21);
            uint64_t t74 = (uint64_t)(t72 >> (int)n73);
            uint8_t t75 = (uint8_t)t74;
            GM_ST(uint8_t, (((uint8_t *)t70) + (uintptr_t)((uint64_t)2ULL) * 1), t75);
            void * t76 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t77, gm_srcnqtpfma6qe4a, 360, 13);
            uint64_t t78 = gm_l2;
            unsigned __int128 n79 = (unsigned __int128)((uint64_t)24ULL);
            if (n79 >= 64) gm_trap_shift((uint64_t)n79, "u64", gm_srcnqtpfma6qe4a, 360, 21);
            uint64_t t80 = (uint64_t)(t78 >> (int)n79);
            uint8_t t81 = (uint8_t)t80;
            GM_ST(uint8_t, (((uint8_t *)t76) + (uintptr_t)((uint64_t)3ULL) * 1), t81);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    void * t82 = gm_l0;
    gm_b16_8 t83 = gm_l1;
    uint64_t t84 = gm_l2;
    unsigned __int128 t85 = (unsigned __int128)t84;
    gm_f_put_uint_cddin99(t82, t83, t85);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
GM_NOINLINE int gm_c_vm_run_j1mlbuk_2271(struct gm_fr_vm_run_j1mlbuk *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    uint8_t t2272 = F.l11;
    if (t2272) {
        return 1;
    }
    void * t2273 = F.l7;
    void * t2274 = F.l9;
    uint64_t t2275 = gm_f_bc_pc_vubo137(t2273, t2274);
    F.l8 = t2275;
    F.l55 = ((uint64_t)0ULL);
    void * t2276 = F.l7;
    uint64_t t2277 = F.l8;
    gm_t9qkh0rsooc8d t2278 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t2276) + (uintptr_t)t2277 * 16));
    uint8_t t2279 = GM_LD(uint8_t, (((uint8_t *)&t2278) + 0));
    uint8_t t2280 = (uint8_t)((t2279 == ((uint8_t)1ULL)));
    gm_t9qkh0rsooc8d t2281;
    GM_ST(uint8_t, ((uint8_t *)&t2281 + 0), ((uint8_t)1ULL));
    if (t2280) {
        void * t2282 = F.l5;
        uint8_t t2283 = (uint8_t)(GM_LD(void *, (((uint8_t *)t2282) + 40)) != 0);
        if (t2283) {
            void * t2284 = GM_LD(void *, (((uint8_t *)t2282) + 40));
            F.l56 = t2284;
        } else {
            void * t2285 = F.l0;
            gm_tl874t2atnlh3 t2286 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
            gm_b16_8 t2287;
            GM_ST(void *, (uint8_t *)&t2287, (void *)(gm_s588gr73ph5f5));
            GM_ST(uintptr_t, (uint8_t *)&t2287 + 8, (uintptr_t)(44));
            gm_t76123gfet73g t2288;
            gm_f_trap_qh84l9d((void *)&t2288, (void *)NULL, cx, NULL, t2285, t2286, t2287);
            if (gm_unw.kind) {
                return 2;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2288);
            return 3;
        }
        void * t2289 = F.l56;
        void * t2290 = F.l5;
        uint32_t t2291 = GM_LD(uint32_t, (((uint8_t *)t2290) + 48));
        gm_tbl8il92l97ut t2292;
        GM_ST(uint32_t, (uint8_t *)&t2292 + 12, 0);
        GM_ST(void *, ((uint8_t *)&t2292 + 0), t2289);
        GM_ST(uint32_t, ((uint8_t *)&t2292 + 8), t2291);
        F.l57 = t2292;
        void * t2293 = F.l0;
        void * t2294 = (void *)((uint8_t *)&F.l57);
        void * t2295 = F.l5;
        void * t2296 = GM_LD(void *, (((uint8_t *)t2295) + 8));
        void * t2297 = F.l6;
        uint64_t t2298 = F.l8;
        gm_f_vm_framed_2rvc146((void *)&F.l58, (void *)NULL, cx, NULL, t2293, t2294, t2296, t2297, t2298);
        if (gm_unw.kind) {
            return 2;
        }
        void * t2299 = F.l5;
        uint32_t t2300 = GM_LD(uint32_t, (((uint8_t *)&F.l57) + 8));
        GM_ST(uint32_t, (((uint8_t *)t2299) + 48), t2300);
        uint8_t t2301 = (uint8_t)!((((uint8_t *)&F.l58))[0] != 0);
        if (t2301) {
            uint64_t t2302 = GM_LD(uint64_t, (((uint8_t *)&F.l58) + 8));
            F.l124 = t2302;
        } else {
            {
                memmove(((uint8_t *)&F.l59), (((uint8_t *)&F.l58) + 8), 24);
            }
            {
                void * t2303 = F.l0;
                void * t2304 = F.l5;
                gm_t76123gfet73g t2305 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&F.l59));
                gm_f_vm_raise_ukgt13n((void *)&F.l125, (void *)NULL, cx, NULL, t2303, t2304, &t2305);
                if (gm_unw.kind) {
                    return 2;
                }
            }
            uint8_t t2306 = (uint8_t)!((((uint8_t *)&F.l125))[0] != 0);
            if (t2306) {
            } else {
                gm_t76123gfet73g t2307 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l125) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2307);
                return 3;
            }
            void * t2308 = GM_LD(void *, (((uint8_t *)&F.l125) + 8));
            F.l5 = t2308;
            void * t2309 = F.l5;
            uint64_t t2310 = GM_LD(uint64_t, (((uint8_t *)t2309) + 56));
            F.l124 = t2310;
        }
        uint64_t t2311 = F.l124;
        F.l55 = t2311;
    } else {
        void * t2312 = F.l0;
        void * t2313 = F.l5;
        uint32_t t2314 = GM_LD(uint32_t, (((uint8_t *)t2313) + 48));
        void * t2315 = F.l5;
        void * t2316 = GM_LD(void *, (((uint8_t *)t2315) + 8));
        void * t2317 = F.l6;
        uint64_t t2318 = F.l8;
        void * t2319 = F.l5;
        gm_b16_8 t2320 = GM_LD(gm_b16_8, (((uint8_t *)t2319) + 24));
        gm_f_vm_free_3sul3fv((void *)&F.l127, (void *)NULL, cx, NULL, t2312, t2314, t2316, t2317, t2318, t2320);
        if (gm_unw.kind) {
            return 2;
        }
        uint8_t t2321 = (uint8_t)!((((uint8_t *)&F.l127))[0] != 0);
        if (t2321) {
            uint64_t t2322 = GM_LD(uint64_t, (((uint8_t *)&F.l127) + 8));
            F.l126 = t2322;
        } else {
            {
                memmove(((uint8_t *)&F.l60), (((uint8_t *)&F.l127) + 8), 24);
            }
            {
                void * t2323 = F.l0;
                void * t2324 = F.l5;
                gm_t76123gfet73g t2325 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&F.l60));
                gm_f_vm_raise_ukgt13n((void *)&F.l128, (void *)NULL, cx, NULL, t2323, t2324, &t2325);
                if (gm_unw.kind) {
                    return 2;
                }
            }
            uint8_t t2326 = (uint8_t)!((((uint8_t *)&F.l128))[0] != 0);
            if (t2326) {
            } else {
                gm_t76123gfet73g t2327 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l128) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2327);
                return 3;
            }
            void * t2328 = GM_LD(void *, (((uint8_t *)&F.l128) + 8));
            F.l5 = t2328;
            void * t2329 = F.l5;
            uint64_t t2330 = GM_LD(uint64_t, (((uint8_t *)t2329) + 56));
            F.l126 = t2330;
        }
        uint64_t t2331 = F.l126;
        F.l55 = t2331;
    }
    uint64_t t2332 = F.l55;
    uint8_t t2333 = ((t2332 == ((uint64_t)18446744073709551615ULL)));
    if (t2333) {
        void * t2334 = F.l5;
        {
            {
                uint8_t t2335 = (uint8_t)(GM_LD(void *, ((uint8_t *)t2334)) != 0);
                if (t2335) {
                    goto gm_lb134;
                }
                F.l129 = ((uint8_t)1);
                goto gm_lb133;
            }
gm_lb134:;
            {
                F.l129 = ((uint8_t)0);
                goto gm_lb133;
            }
gm_lb135:;
            gm_trap("no match arm matched the scrutinee", gm_srcgc0h5so8ul3j, 614, 16);
        }
gm_lb133:;
        uint8_t t2336 = F.l129;
        if (t2336) {
            return 1;
        }
        void * t2337 = F.l0;
        void * t2338 = F.l5;
        gm_f_vm_ret_ng182f0((void *)&F.l130, (void *)NULL, cx, NULL, t2337, t2338, ((uint8_t)0), ((uint64_t)0ULL));
        if (gm_unw.kind) {
            return 2;
        }
        uint8_t t2339 = (uint8_t)!((((uint8_t *)&F.l130))[0] != 0);
        if (t2339) {
        } else {
            gm_t76123gfet73g t2340 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l130) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2340);
            return 3;
        }
        void * t2341 = GM_LD(void *, (((uint8_t *)&F.l130) + 8));
        F.l5 = t2341;
        void * t2342 = F.l5;
        uint64_t t2343 = GM_LD(uint64_t, (((uint8_t *)t2342) + 56));
        F.l55 = t2343;
    }
    void * t2344 = F.l5;
    void * t2345 = GM_LD(void *, (((uint8_t *)t2344) + 16));
    F.l6 = t2345;
    void * t2346 = F.l5;
    void * t2347 = GM_LD(void *, (((uint8_t *)t2346) + 8));
    void * t2348 = GM_LD(void *, (((uint8_t *)t2347) + 16));
    F.l7 = t2348;
    void * t2349 = F.l7;
    uint64_t t2350 = F.l55;
    void * t2351 = gm_f_bc_at_91tc4br(t2349, t2350);
    F.l9 = t2351;
    return 0;
#undef F
}
GM_LONG_FN __attribute__((aligned(4))) void gm_f_vm_run_j1mlbuk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2, gm_b16_8 a3) {
    struct gm_fr_vm_run_j1mlbuk F;
    GM_STACK_CHECK(&F, 13783u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    F.l3 = a3;
    {
        void * t139 = F.l2;
        void * t140 = GM_LD(void *, ((uint8_t *)&F.l1));
        void * t141 = GM_LD(void *, (((uint8_t *)t140) + 48));
        if ((uintptr_t)t141 % 8 != 0) gm_trap_misaligned((uintptr_t)t141, 8, gm_srcgc0h5so8ul3j, 278, 51);
        void * t142 = t141;
        gm_b16_8 t143 = F.l3;
        void * t144 = GM_LD(void *, ((uint8_t *)&F.l1));
        uint32_t t145 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 8));
        uint32_t t146 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 8));
        gm_t2doi72kmmlil t147;
        for (size_t i148 = 0; i148 < 8; i148++) GM_ST(uint8_t, (uint8_t *)&t147 + i148 * 1, ((uint8_t)0ULL));
        gm_t2lqu8jsj511d t149;
        GM_ST(uint64_t, ((uint8_t *)&t149 + 0), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t149 + 8), ((uint64_t)0ULL));
        void * t150 = F.l2;
        uint8_t t151 = GM_LD(uint8_t, (((uint8_t *)t150) + 160));
        if (t151) {
            void * t152 = GM_LD(void *, ((uint8_t *)&F.l1));
            uint64_t t153 = GM_LD(uint64_t, ((((uint8_t *)t152) + 136) + 8));
            F.l61 = t153;
        } else {
            F.l61 = ((uint64_t)0ULL);
        }
        uint64_t t154 = F.l61;
        gm_tsiltjahtnova t155;
        GM_ST(void *, ((uint8_t *)&t155 + 0), ((void *)0));
        GM_ST(void *, ((uint8_t *)&t155 + 8), t139);
        GM_ST(void *, ((uint8_t *)&t155 + 16), t142);
        GM_ST(gm_b16_8, ((uint8_t *)&t155 + 24), t143);
        GM_ST(void *, ((uint8_t *)&t155 + 40), t144);
        GM_ST(uint32_t, ((uint8_t *)&t155 + 48), t145);
        GM_ST(uint32_t, ((uint8_t *)&t155 + 52), t146);
        GM_ST(uint64_t, ((uint8_t *)&t155 + 56), ((uint64_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t155 + 64), ((uint32_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t155 + 68), ((uint32_t)4294967295ULL));
        GM_ST(gm_t2doi72kmmlil, ((uint8_t *)&t155 + 72), t147);
        GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&t155 + 80), t149);
        GM_ST(uint64_t, ((uint8_t *)&t155 + 96), t154);
        F.l4 = t155;
        void * t156 = (void *)((uint8_t *)&F.l4);
        F.l5 = t156;
        void * t157 = F.l5;
        void * t158 = GM_LD(void *, (((uint8_t *)t157) + 16));
        F.l6 = t158;
        void * t159 = F.l2;
        void * t160 = GM_LD(void *, (((uint8_t *)t159) + 16));
        F.l7 = t160;
        F.l8 = ((uint64_t)0ULL);
        void * t161 = F.l7;
        F.l9 = t161;
        void * t162 = F.l2;
        void * t163 = F.l6;
        gm_f_vm_consts_1rkbh9t(t162, t163);
        void * t164 = F.l2;
        uint32_t t165 = GM_LD(uint32_t, (((uint8_t *)t164) + 88));
        uint8_t t166 = (!(t165 == ((uint32_t)4294967295ULL)));
        if (t166) {
            {
                {
                    void * t167 = GM_LD(void *, ((uint8_t *)&F.l1));
                    uint8_t t168 = (uint8_t)(GM_LD(void *, (((uint8_t *)t167) + 40)) != 0);
                    if (!t168) {
                        goto gm_lb2;
                    }
                    void * t169 = GM_LD(void *, (((uint8_t *)t167) + 40));
                    F.l10 = t169;
                    void * t170 = F.l6;
                    void * t171 = F.l2;
                    uint32_t t172 = GM_LD(uint32_t, (((uint8_t *)t171) + 88));
                    void * t173 = F.l10;
                    uint64_t t174 = (uintptr_t)t173;
                    uint64_t t175 = (uint64_t)t174;
                    GM_ST(uint64_t, (((uint8_t *)t170) + (uintptr_t)t172 * 8), t175);
                    goto gm_lb1;
                }
gm_lb2:;
            }
gm_lb1:;
        }
    }
    {
        {
            for (;;) {
                {
                    if (!((uint8_t)1)) {
                        goto gm_lb3;
                    }
                }
                {
                    {
                        {
                            F.l11 = ((uint8_t)0);
                        }
                        {
                            {
                                for (;;) {
                                    {
                                        if (!((uint8_t)1)) {
                                            goto gm_lb6;
                                        }
                                    }
                                    {
                                        {
                                            void * gm_h176;
                                            {
                                                void * t177 = F.l9;
                                                void * t178 = (void *)(((uint8_t *)t177) + (uintptr_t)((uint64_t)0ULL) * 16);
                                                F.l12 = t178;
                                                void * t179 = F.l12;
                                                gm_h176 = t179;
                                            }
                                            {
                                                {
                                                    {
                                                        {
                                                            uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t181 = (uint8_t)(t180 == ((uint8_t)2ULL));
                                                            if (!t181) {
                                                                goto gm_lb10;
                                                            }
                                                            void * t182 = F.l6;
                                                            void * t183 = F.l12;
                                                            uint32_t t184 = GM_LD(uint32_t, (((uint8_t *)t183) + 4));
                                                            void * t185 = F.l6;
                                                            void * t186 = F.l12;
                                                            uint32_t t187 = GM_LD(uint32_t, (((uint8_t *)t186) + 8));
                                                            uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)t185) + (uintptr_t)t187 * 8));
                                                            GM_ST(uint64_t, (((uint8_t *)t182) + (uintptr_t)t184 * 8), t188);
                                                            goto gm_lb9;
                                                        }
gm_lb10:;
                                                        {
                                                            uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t190 = (uint8_t)(t189 == ((uint8_t)3ULL));
                                                            if (!t190) {
                                                                goto gm_lb11;
                                                            }
                                                            void * t191 = F.l6;
                                                            void * t192 = F.l12;
                                                            uint32_t t193 = GM_LD(uint32_t, (((uint8_t *)t192) + 4));
                                                            void * t194 = F.l12;
                                                            uint32_t t195 = GM_LD(uint32_t, (((uint8_t *)t194) + 8));
                                                            uint64_t t196 = (uint64_t)t195;
                                                            void * t197 = F.l12;
                                                            uint32_t t198 = GM_LD(uint32_t, (((uint8_t *)t197) + 12));
                                                            uint64_t t199 = (uint64_t)t198;
                                                            unsigned __int128 n200 = (unsigned __int128)((uint64_t)32ULL);
                                                            if (n200 >= 64) gm_trap_shift((uint64_t)n200, "u64", gm_srcgc0h5so8ul3j, 294, 49);
                                                            uint64_t t201 = (uint64_t)((uint64_t)t199 << (int)n200);
                                                            uint64_t t202 = (uint64_t)(t196 | t201);
                                                            GM_ST(uint64_t, (((uint8_t *)t191) + (uintptr_t)t193 * 8), t202);
                                                            goto gm_lb9;
                                                        }
gm_lb11:;
                                                        {
                                                            uint8_t t203 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t204 = (uint8_t)(t203 == ((uint8_t)4ULL));
                                                            if (!t204) {
                                                                goto gm_lb12;
                                                            }
                                                            void * t205 = F.l6;
                                                            void * t206 = F.l12;
                                                            uint32_t t207 = GM_LD(uint32_t, (((uint8_t *)t206) + 8));
                                                            uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)t205) + (uintptr_t)t207 * 8));
                                                            int64_t t209;
                                                            memset(&t209, 0, sizeof t209); memcpy(&t209, ((uint8_t *)&t208), sizeof t209 < 8 ? sizeof t209 : 8);
                                                            void * t210 = F.l6;
                                                            void * t211 = F.l12;
                                                            uint32_t t212 = GM_LD(uint32_t, (((uint8_t *)t211) + 12));
                                                            uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)t210) + (uintptr_t)t212 * 8));
                                                            int64_t t214;
                                                            memset(&t214, 0, sizeof t214); memcpy(&t214, ((uint8_t *)&t213), sizeof t214 < 8 ? sizeof t214 : 8);
                                                            int64_t r215; bool o216 = __builtin_add_overflow(t209, t214, &r215);
                                                            gm_t913bb735pvt5 t217;
                                                            if (o216) {
                                                            gm_t913bb735pvt5 t218;
                                                            memset(&t218, 0, sizeof t218);
                                                                t217 = t218;
                                                            } else {
                                                            int64_t t219 = r215;
                                                            gm_t913bb735pvt5 t220;
                                                            GM_ST(uint8_t, (uint8_t *)&t220 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t220 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t220 + 12, 0);
                                                            GM_ST(int64_t, ((uint8_t *)&t220), t219);
                                                            ((uint8_t *)&t220)[8] = 1;
                                                                t217 = t220;
                                                            }
                                                            F.l62 = t217;
                                                            uint8_t t221 = (uint8_t)((((uint8_t *)&F.l62))[8] != 0);
                                                            if (t221) {
                                                                int64_t t222 = GM_LD(int64_t, ((uint8_t *)&F.l62));
                                                                F.l13 = t222;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t223 = F.l6;
                                                            void * t224 = F.l12;
                                                            uint32_t t225 = GM_LD(uint32_t, (((uint8_t *)t224) + 4));
                                                            int64_t t226 = F.l13;
                                                            uint64_t t227;
                                                            memset(&t227, 0, sizeof t227); memcpy(&t227, ((uint8_t *)&t226), sizeof t227 < 8 ? sizeof t227 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t223) + (uintptr_t)t225 * 8), t227);
                                                            goto gm_lb9;
                                                        }
gm_lb12:;
                                                        {
                                                            uint8_t t228 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t229 = (uint8_t)(t228 == ((uint8_t)5ULL));
                                                            if (!t229) {
                                                                goto gm_lb13;
                                                            }
                                                            void * t230 = F.l6;
                                                            void * t231 = F.l12;
                                                            uint32_t t232 = GM_LD(uint32_t, (((uint8_t *)t231) + 8));
                                                            uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)t230) + (uintptr_t)t232 * 8));
                                                            int64_t t234;
                                                            memset(&t234, 0, sizeof t234); memcpy(&t234, ((uint8_t *)&t233), sizeof t234 < 8 ? sizeof t234 : 8);
                                                            void * t235 = F.l6;
                                                            void * t236 = F.l12;
                                                            uint32_t t237 = GM_LD(uint32_t, (((uint8_t *)t236) + 12));
                                                            uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)t235) + (uintptr_t)t237 * 8));
                                                            int64_t t239;
                                                            memset(&t239, 0, sizeof t239); memcpy(&t239, ((uint8_t *)&t238), sizeof t239 < 8 ? sizeof t239 : 8);
                                                            int64_t r240; bool o241 = __builtin_sub_overflow(t234, t239, &r240);
                                                            gm_t913bb735pvt5 t242;
                                                            if (o241) {
                                                            gm_t913bb735pvt5 t243;
                                                            memset(&t243, 0, sizeof t243);
                                                                t242 = t243;
                                                            } else {
                                                            int64_t t244 = r240;
                                                            gm_t913bb735pvt5 t245;
                                                            GM_ST(uint8_t, (uint8_t *)&t245 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t245 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t245 + 12, 0);
                                                            GM_ST(int64_t, ((uint8_t *)&t245), t244);
                                                            ((uint8_t *)&t245)[8] = 1;
                                                                t242 = t245;
                                                            }
                                                            F.l63 = t242;
                                                            uint8_t t246 = (uint8_t)((((uint8_t *)&F.l63))[8] != 0);
                                                            if (t246) {
                                                                int64_t t247 = GM_LD(int64_t, ((uint8_t *)&F.l63));
                                                                F.l14 = t247;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t248 = F.l6;
                                                            void * t249 = F.l12;
                                                            uint32_t t250 = GM_LD(uint32_t, (((uint8_t *)t249) + 4));
                                                            int64_t t251 = F.l14;
                                                            uint64_t t252;
                                                            memset(&t252, 0, sizeof t252); memcpy(&t252, ((uint8_t *)&t251), sizeof t252 < 8 ? sizeof t252 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t248) + (uintptr_t)t250 * 8), t252);
                                                            goto gm_lb9;
                                                        }
gm_lb13:;
                                                        {
                                                            uint8_t t253 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t254 = (uint8_t)(t253 == ((uint8_t)6ULL));
                                                            if (!t254) {
                                                                goto gm_lb14;
                                                            }
                                                            void * t255 = F.l6;
                                                            void * t256 = F.l12;
                                                            uint32_t t257 = GM_LD(uint32_t, (((uint8_t *)t256) + 8));
                                                            uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)t255) + (uintptr_t)t257 * 8));
                                                            int64_t t259;
                                                            memset(&t259, 0, sizeof t259); memcpy(&t259, ((uint8_t *)&t258), sizeof t259 < 8 ? sizeof t259 : 8);
                                                            void * t260 = F.l6;
                                                            void * t261 = F.l12;
                                                            uint32_t t262 = GM_LD(uint32_t, (((uint8_t *)t261) + 12));
                                                            uint64_t t263 = GM_LD(uint64_t, (((uint8_t *)t260) + (uintptr_t)t262 * 8));
                                                            int64_t t264;
                                                            memset(&t264, 0, sizeof t264); memcpy(&t264, ((uint8_t *)&t263), sizeof t264 < 8 ? sizeof t264 : 8);
                                                            int64_t r265; bool o266 = __builtin_mul_overflow(t259, t264, &r265);
                                                            gm_t913bb735pvt5 t267;
                                                            if (o266) {
                                                            gm_t913bb735pvt5 t268;
                                                            memset(&t268, 0, sizeof t268);
                                                                t267 = t268;
                                                            } else {
                                                            int64_t t269 = r265;
                                                            gm_t913bb735pvt5 t270;
                                                            GM_ST(uint8_t, (uint8_t *)&t270 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t270 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t270 + 12, 0);
                                                            GM_ST(int64_t, ((uint8_t *)&t270), t269);
                                                            ((uint8_t *)&t270)[8] = 1;
                                                                t267 = t270;
                                                            }
                                                            F.l64 = t267;
                                                            uint8_t t271 = (uint8_t)((((uint8_t *)&F.l64))[8] != 0);
                                                            if (t271) {
                                                                int64_t t272 = GM_LD(int64_t, ((uint8_t *)&F.l64));
                                                                F.l15 = t272;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t273 = F.l6;
                                                            void * t274 = F.l12;
                                                            uint32_t t275 = GM_LD(uint32_t, (((uint8_t *)t274) + 4));
                                                            int64_t t276 = F.l15;
                                                            uint64_t t277;
                                                            memset(&t277, 0, sizeof t277); memcpy(&t277, ((uint8_t *)&t276), sizeof t277 < 8 ? sizeof t277 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t273) + (uintptr_t)t275 * 8), t277);
                                                            goto gm_lb9;
                                                        }
gm_lb14:;
                                                        {
                                                            uint8_t t278 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t279 = (uint8_t)(t278 == ((uint8_t)7ULL));
                                                            if (!t279) {
                                                                goto gm_lb15;
                                                            }
                                                            void * t280 = F.l6;
                                                            void * t281 = F.l12;
                                                            uint32_t t282 = GM_LD(uint32_t, (((uint8_t *)t281) + 4));
                                                            void * t283 = F.l6;
                                                            void * t284 = F.l12;
                                                            uint32_t t285 = GM_LD(uint32_t, (((uint8_t *)t284) + 8));
                                                            uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)t283) + (uintptr_t)t285 * 8));
                                                            void * t287 = F.l6;
                                                            void * t288 = F.l12;
                                                            uint32_t t289 = GM_LD(uint32_t, (((uint8_t *)t288) + 12));
                                                            uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)t287) + (uintptr_t)t289 * 8));
                                                            uint64_t r291; bool o292 = __builtin_add_overflow(t286, t290, &r291);
                                                            gm_tf5srh4mp4b3i t293;
                                                            if (o292) {
                                                            gm_tf5srh4mp4b3i t294;
                                                            memset(&t294, 0, sizeof t294);
                                                                t293 = t294;
                                                            } else {
                                                            uint64_t t295 = r291;
                                                            gm_tf5srh4mp4b3i t296;
                                                            GM_ST(uint8_t, (uint8_t *)&t296 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t296 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t296 + 12, 0);
                                                            GM_ST(uint64_t, ((uint8_t *)&t296), t295);
                                                            ((uint8_t *)&t296)[8] = 1;
                                                                t293 = t296;
                                                            }
                                                            F.l66 = t293;
                                                            uint8_t t297 = (uint8_t)((((uint8_t *)&F.l66))[8] != 0);
                                                            if (t297) {
                                                                uint64_t t298 = GM_LD(uint64_t, ((uint8_t *)&F.l66));
                                                                F.l65 = t298;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t299 = F.l65;
                                                            GM_ST(uint64_t, (((uint8_t *)t280) + (uintptr_t)t282 * 8), t299);
                                                            goto gm_lb9;
                                                        }
gm_lb15:;
                                                        {
                                                            uint8_t t300 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t301 = (uint8_t)(t300 == ((uint8_t)8ULL));
                                                            if (!t301) {
                                                                goto gm_lb16;
                                                            }
                                                            void * t302 = F.l6;
                                                            void * t303 = F.l12;
                                                            uint32_t t304 = GM_LD(uint32_t, (((uint8_t *)t303) + 4));
                                                            void * t305 = F.l6;
                                                            void * t306 = F.l12;
                                                            uint32_t t307 = GM_LD(uint32_t, (((uint8_t *)t306) + 8));
                                                            uint64_t t308 = GM_LD(uint64_t, (((uint8_t *)t305) + (uintptr_t)t307 * 8));
                                                            void * t309 = F.l6;
                                                            void * t310 = F.l12;
                                                            uint32_t t311 = GM_LD(uint32_t, (((uint8_t *)t310) + 12));
                                                            uint64_t t312 = GM_LD(uint64_t, (((uint8_t *)t309) + (uintptr_t)t311 * 8));
                                                            uint64_t x315 = t308;
                                                            uint64_t r313 = (uint64_t)(x315 - t312); bool o314 = r313 > x315;
                                                            gm_tf5srh4mp4b3i t316;
                                                            if (o314) {
                                                            gm_tf5srh4mp4b3i t317;
                                                            memset(&t317, 0, sizeof t317);
                                                                t316 = t317;
                                                            } else {
                                                            uint64_t t318 = r313;
                                                            gm_tf5srh4mp4b3i t319;
                                                            GM_ST(uint8_t, (uint8_t *)&t319 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t319 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t319 + 12, 0);
                                                            GM_ST(uint64_t, ((uint8_t *)&t319), t318);
                                                            ((uint8_t *)&t319)[8] = 1;
                                                                t316 = t319;
                                                            }
                                                            F.l68 = t316;
                                                            uint8_t t320 = (uint8_t)((((uint8_t *)&F.l68))[8] != 0);
                                                            if (t320) {
                                                                uint64_t t321 = GM_LD(uint64_t, ((uint8_t *)&F.l68));
                                                                F.l67 = t321;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t322 = F.l67;
                                                            GM_ST(uint64_t, (((uint8_t *)t302) + (uintptr_t)t304 * 8), t322);
                                                            goto gm_lb9;
                                                        }
gm_lb16:;
                                                        {
                                                            uint8_t t323 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t324 = (uint8_t)(t323 == ((uint8_t)9ULL));
                                                            if (!t324) {
                                                                goto gm_lb17;
                                                            }
                                                            void * t325 = F.l6;
                                                            void * t326 = F.l12;
                                                            uint32_t t327 = GM_LD(uint32_t, (((uint8_t *)t326) + 4));
                                                            void * t328 = F.l6;
                                                            void * t329 = F.l12;
                                                            uint32_t t330 = GM_LD(uint32_t, (((uint8_t *)t329) + 8));
                                                            uint64_t t331 = GM_LD(uint64_t, (((uint8_t *)t328) + (uintptr_t)t330 * 8));
                                                            void * t332 = F.l6;
                                                            void * t333 = F.l12;
                                                            uint32_t t334 = GM_LD(uint32_t, (((uint8_t *)t333) + 12));
                                                            uint64_t t335 = GM_LD(uint64_t, (((uint8_t *)t332) + (uintptr_t)t334 * 8));
                                                            uint64_t r336; bool o337 = __builtin_mul_overflow(t331, t335, &r336);
                                                            gm_tf5srh4mp4b3i t338;
                                                            if (o337) {
                                                            gm_tf5srh4mp4b3i t339;
                                                            memset(&t339, 0, sizeof t339);
                                                                t338 = t339;
                                                            } else {
                                                            uint64_t t340 = r336;
                                                            gm_tf5srh4mp4b3i t341;
                                                            GM_ST(uint8_t, (uint8_t *)&t341 + 9, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t341 + 10, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t341 + 12, 0);
                                                            GM_ST(uint64_t, ((uint8_t *)&t341), t340);
                                                            ((uint8_t *)&t341)[8] = 1;
                                                                t338 = t341;
                                                            }
                                                            F.l70 = t338;
                                                            uint8_t t342 = (uint8_t)((((uint8_t *)&F.l70))[8] != 0);
                                                            if (t342) {
                                                                uint64_t t343 = GM_LD(uint64_t, ((uint8_t *)&F.l70));
                                                                F.l69 = t343;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t344 = F.l69;
                                                            GM_ST(uint64_t, (((uint8_t *)t325) + (uintptr_t)t327 * 8), t344);
                                                            goto gm_lb9;
                                                        }
gm_lb17:;
                                                        {
                                                            uint8_t t345 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t346 = (uint8_t)(t345 == ((uint8_t)10ULL));
                                                            if (!t346) {
                                                                goto gm_lb18;
                                                            }
                                                            void * t347 = F.l6;
                                                            void * t348 = F.l12;
                                                            uint32_t t349 = GM_LD(uint32_t, (((uint8_t *)t348) + 4));
                                                            void * t350 = F.l6;
                                                            void * t351 = F.l12;
                                                            uint32_t t352 = GM_LD(uint32_t, (((uint8_t *)t351) + 8));
                                                            uint64_t t353 = GM_LD(uint64_t, (((uint8_t *)t350) + (uintptr_t)t352 * 8));
                                                            void * t354 = F.l6;
                                                            void * t355 = F.l12;
                                                            uint32_t t356 = GM_LD(uint32_t, (((uint8_t *)t355) + 12));
                                                            uint64_t t357 = GM_LD(uint64_t, (((uint8_t *)t354) + (uintptr_t)t356 * 8));
                                                            uint64_t t358 = (uint64_t)((uint64_t)t353 + (uint64_t)t357);
                                                            GM_ST(uint64_t, (((uint8_t *)t347) + (uintptr_t)t349 * 8), t358);
                                                            goto gm_lb9;
                                                        }
gm_lb18:;
                                                        {
                                                            uint8_t t359 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t360 = (uint8_t)(t359 == ((uint8_t)11ULL));
                                                            if (!t360) {
                                                                goto gm_lb19;
                                                            }
                                                            void * t361 = F.l6;
                                                            void * t362 = F.l12;
                                                            uint32_t t363 = GM_LD(uint32_t, (((uint8_t *)t362) + 4));
                                                            void * t364 = F.l6;
                                                            void * t365 = F.l12;
                                                            uint32_t t366 = GM_LD(uint32_t, (((uint8_t *)t365) + 8));
                                                            uint64_t t367 = GM_LD(uint64_t, (((uint8_t *)t364) + (uintptr_t)t366 * 8));
                                                            void * t368 = F.l6;
                                                            void * t369 = F.l12;
                                                            uint32_t t370 = GM_LD(uint32_t, (((uint8_t *)t369) + 12));
                                                            uint64_t t371 = GM_LD(uint64_t, (((uint8_t *)t368) + (uintptr_t)t370 * 8));
                                                            uint64_t t372 = (uint64_t)((uint64_t)t367 - (uint64_t)t371);
                                                            GM_ST(uint64_t, (((uint8_t *)t361) + (uintptr_t)t363 * 8), t372);
                                                            goto gm_lb9;
                                                        }
gm_lb19:;
                                                        {
                                                            uint8_t t373 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t374 = (uint8_t)(t373 == ((uint8_t)12ULL));
                                                            if (!t374) {
                                                                goto gm_lb20;
                                                            }
                                                            void * t375 = F.l6;
                                                            void * t376 = F.l12;
                                                            uint32_t t377 = GM_LD(uint32_t, (((uint8_t *)t376) + 4));
                                                            void * t378 = F.l6;
                                                            void * t379 = F.l12;
                                                            uint32_t t380 = GM_LD(uint32_t, (((uint8_t *)t379) + 8));
                                                            uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)t378) + (uintptr_t)t380 * 8));
                                                            void * t382 = F.l6;
                                                            void * t383 = F.l12;
                                                            uint32_t t384 = GM_LD(uint32_t, (((uint8_t *)t383) + 12));
                                                            uint64_t t385 = GM_LD(uint64_t, (((uint8_t *)t382) + (uintptr_t)t384 * 8));
                                                            uint64_t t386 = (uint64_t)((uint64_t)t381 * (uint64_t)t385);
                                                            GM_ST(uint64_t, (((uint8_t *)t375) + (uintptr_t)t377 * 8), t386);
                                                            goto gm_lb9;
                                                        }
gm_lb20:;
                                                        {
                                                            uint8_t t387 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t388 = (uint8_t)(t387 == ((uint8_t)13ULL));
                                                            if (!t388) {
                                                                goto gm_lb21;
                                                            }
                                                            void * t389 = F.l6;
                                                            void * t390 = F.l12;
                                                            uint32_t t391 = GM_LD(uint32_t, (((uint8_t *)t390) + 4));
                                                            void * t392 = F.l12;
                                                            uint16_t t393 = GM_LD(uint16_t, (((uint8_t *)t392) + 2));
                                                            uint32_t t394 = (uint32_t)t393;
                                                            void * t395 = F.l6;
                                                            void * t396 = F.l12;
                                                            uint32_t t397 = GM_LD(uint32_t, (((uint8_t *)t396) + 8));
                                                            uint64_t t398 = GM_LD(uint64_t, (((uint8_t *)t395) + (uintptr_t)t397 * 8));
                                                            void * t399 = F.l6;
                                                            void * t400 = F.l12;
                                                            uint32_t t401 = GM_LD(uint32_t, (((uint8_t *)t400) + 12));
                                                            uint64_t t402 = GM_LD(uint64_t, (((uint8_t *)t399) + (uintptr_t)t401 * 8));
                                                            gm_tf5srh4mp4b3i t403 = gm_f_arith32_nhlqegp(((uint8_t)0ULL), ((uint8_t)1), ((uint8_t)0), t394, t398, t402);
                                                            F.l72 = t403;
                                                            uint8_t t404 = (uint8_t)((((uint8_t *)&F.l72))[8] != 0);
                                                            if (t404) {
                                                                uint64_t t405 = GM_LD(uint64_t, ((uint8_t *)&F.l72));
                                                                F.l71 = t405;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t406 = F.l71;
                                                            GM_ST(uint64_t, (((uint8_t *)t389) + (uintptr_t)t391 * 8), t406);
                                                            goto gm_lb9;
                                                        }
gm_lb21:;
                                                        {
                                                            uint8_t t407 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t408 = (uint8_t)(t407 == ((uint8_t)14ULL));
                                                            if (!t408) {
                                                                goto gm_lb22;
                                                            }
                                                            void * t409 = F.l6;
                                                            void * t410 = F.l12;
                                                            uint32_t t411 = GM_LD(uint32_t, (((uint8_t *)t410) + 4));
                                                            void * t412 = F.l12;
                                                            uint16_t t413 = GM_LD(uint16_t, (((uint8_t *)t412) + 2));
                                                            uint32_t t414 = (uint32_t)t413;
                                                            void * t415 = F.l6;
                                                            void * t416 = F.l12;
                                                            uint32_t t417 = GM_LD(uint32_t, (((uint8_t *)t416) + 8));
                                                            uint64_t t418 = GM_LD(uint64_t, (((uint8_t *)t415) + (uintptr_t)t417 * 8));
                                                            void * t419 = F.l6;
                                                            void * t420 = F.l12;
                                                            uint32_t t421 = GM_LD(uint32_t, (((uint8_t *)t420) + 12));
                                                            uint64_t t422 = GM_LD(uint64_t, (((uint8_t *)t419) + (uintptr_t)t421 * 8));
                                                            gm_tf5srh4mp4b3i t423 = gm_f_arith32_nhlqegp(((uint8_t)1ULL), ((uint8_t)1), ((uint8_t)0), t414, t418, t422);
                                                            F.l74 = t423;
                                                            uint8_t t424 = (uint8_t)((((uint8_t *)&F.l74))[8] != 0);
                                                            if (t424) {
                                                                uint64_t t425 = GM_LD(uint64_t, ((uint8_t *)&F.l74));
                                                                F.l73 = t425;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t426 = F.l73;
                                                            GM_ST(uint64_t, (((uint8_t *)t409) + (uintptr_t)t411 * 8), t426);
                                                            goto gm_lb9;
                                                        }
gm_lb22:;
                                                        {
                                                            uint8_t t427 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t428 = (uint8_t)(t427 == ((uint8_t)15ULL));
                                                            if (!t428) {
                                                                goto gm_lb23;
                                                            }
                                                            void * t429 = F.l6;
                                                            void * t430 = F.l12;
                                                            uint32_t t431 = GM_LD(uint32_t, (((uint8_t *)t430) + 4));
                                                            void * t432 = F.l12;
                                                            uint16_t t433 = GM_LD(uint16_t, (((uint8_t *)t432) + 2));
                                                            uint32_t t434 = (uint32_t)t433;
                                                            void * t435 = F.l6;
                                                            void * t436 = F.l12;
                                                            uint32_t t437 = GM_LD(uint32_t, (((uint8_t *)t436) + 8));
                                                            uint64_t t438 = GM_LD(uint64_t, (((uint8_t *)t435) + (uintptr_t)t437 * 8));
                                                            void * t439 = F.l6;
                                                            void * t440 = F.l12;
                                                            uint32_t t441 = GM_LD(uint32_t, (((uint8_t *)t440) + 12));
                                                            uint64_t t442 = GM_LD(uint64_t, (((uint8_t *)t439) + (uintptr_t)t441 * 8));
                                                            gm_tf5srh4mp4b3i t443 = gm_f_arith32_nhlqegp(((uint8_t)2ULL), ((uint8_t)1), ((uint8_t)0), t434, t438, t442);
                                                            F.l76 = t443;
                                                            uint8_t t444 = (uint8_t)((((uint8_t *)&F.l76))[8] != 0);
                                                            if (t444) {
                                                                uint64_t t445 = GM_LD(uint64_t, ((uint8_t *)&F.l76));
                                                                F.l75 = t445;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t446 = F.l75;
                                                            GM_ST(uint64_t, (((uint8_t *)t429) + (uintptr_t)t431 * 8), t446);
                                                            goto gm_lb9;
                                                        }
gm_lb23:;
                                                        {
                                                            uint8_t t447 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t448 = (uint8_t)(t447 == ((uint8_t)16ULL));
                                                            if (!t448) {
                                                                goto gm_lb24;
                                                            }
                                                            void * t449 = F.l6;
                                                            void * t450 = F.l12;
                                                            uint32_t t451 = GM_LD(uint32_t, (((uint8_t *)t450) + 4));
                                                            void * t452 = F.l12;
                                                            uint16_t t453 = GM_LD(uint16_t, (((uint8_t *)t452) + 2));
                                                            uint32_t t454 = (uint32_t)t453;
                                                            void * t455 = F.l6;
                                                            void * t456 = F.l12;
                                                            uint32_t t457 = GM_LD(uint32_t, (((uint8_t *)t456) + 8));
                                                            uint64_t t458 = GM_LD(uint64_t, (((uint8_t *)t455) + (uintptr_t)t457 * 8));
                                                            void * t459 = F.l6;
                                                            void * t460 = F.l12;
                                                            uint32_t t461 = GM_LD(uint32_t, (((uint8_t *)t460) + 12));
                                                            uint64_t t462 = GM_LD(uint64_t, (((uint8_t *)t459) + (uintptr_t)t461 * 8));
                                                            gm_tf5srh4mp4b3i t463 = gm_f_arith32_nhlqegp(((uint8_t)0ULL), ((uint8_t)0), ((uint8_t)0), t454, t458, t462);
                                                            F.l78 = t463;
                                                            uint8_t t464 = (uint8_t)((((uint8_t *)&F.l78))[8] != 0);
                                                            if (t464) {
                                                                uint64_t t465 = GM_LD(uint64_t, ((uint8_t *)&F.l78));
                                                                F.l77 = t465;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t466 = F.l77;
                                                            GM_ST(uint64_t, (((uint8_t *)t449) + (uintptr_t)t451 * 8), t466);
                                                            goto gm_lb9;
                                                        }
gm_lb24:;
                                                        {
                                                            uint8_t t467 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t468 = (uint8_t)(t467 == ((uint8_t)17ULL));
                                                            if (!t468) {
                                                                goto gm_lb25;
                                                            }
                                                            void * t469 = F.l6;
                                                            void * t470 = F.l12;
                                                            uint32_t t471 = GM_LD(uint32_t, (((uint8_t *)t470) + 4));
                                                            void * t472 = F.l12;
                                                            uint16_t t473 = GM_LD(uint16_t, (((uint8_t *)t472) + 2));
                                                            uint32_t t474 = (uint32_t)t473;
                                                            void * t475 = F.l6;
                                                            void * t476 = F.l12;
                                                            uint32_t t477 = GM_LD(uint32_t, (((uint8_t *)t476) + 8));
                                                            uint64_t t478 = GM_LD(uint64_t, (((uint8_t *)t475) + (uintptr_t)t477 * 8));
                                                            void * t479 = F.l6;
                                                            void * t480 = F.l12;
                                                            uint32_t t481 = GM_LD(uint32_t, (((uint8_t *)t480) + 12));
                                                            uint64_t t482 = GM_LD(uint64_t, (((uint8_t *)t479) + (uintptr_t)t481 * 8));
                                                            gm_tf5srh4mp4b3i t483 = gm_f_arith32_nhlqegp(((uint8_t)1ULL), ((uint8_t)0), ((uint8_t)0), t474, t478, t482);
                                                            F.l80 = t483;
                                                            uint8_t t484 = (uint8_t)((((uint8_t *)&F.l80))[8] != 0);
                                                            if (t484) {
                                                                uint64_t t485 = GM_LD(uint64_t, ((uint8_t *)&F.l80));
                                                                F.l79 = t485;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t486 = F.l79;
                                                            GM_ST(uint64_t, (((uint8_t *)t469) + (uintptr_t)t471 * 8), t486);
                                                            goto gm_lb9;
                                                        }
gm_lb25:;
                                                        {
                                                            uint8_t t487 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t488 = (uint8_t)(t487 == ((uint8_t)18ULL));
                                                            if (!t488) {
                                                                goto gm_lb26;
                                                            }
                                                            void * t489 = F.l6;
                                                            void * t490 = F.l12;
                                                            uint32_t t491 = GM_LD(uint32_t, (((uint8_t *)t490) + 4));
                                                            void * t492 = F.l12;
                                                            uint16_t t493 = GM_LD(uint16_t, (((uint8_t *)t492) + 2));
                                                            uint32_t t494 = (uint32_t)t493;
                                                            void * t495 = F.l6;
                                                            void * t496 = F.l12;
                                                            uint32_t t497 = GM_LD(uint32_t, (((uint8_t *)t496) + 8));
                                                            uint64_t t498 = GM_LD(uint64_t, (((uint8_t *)t495) + (uintptr_t)t497 * 8));
                                                            void * t499 = F.l6;
                                                            void * t500 = F.l12;
                                                            uint32_t t501 = GM_LD(uint32_t, (((uint8_t *)t500) + 12));
                                                            uint64_t t502 = GM_LD(uint64_t, (((uint8_t *)t499) + (uintptr_t)t501 * 8));
                                                            gm_tf5srh4mp4b3i t503 = gm_f_arith32_nhlqegp(((uint8_t)2ULL), ((uint8_t)0), ((uint8_t)0), t494, t498, t502);
                                                            F.l82 = t503;
                                                            uint8_t t504 = (uint8_t)((((uint8_t *)&F.l82))[8] != 0);
                                                            if (t504) {
                                                                uint64_t t505 = GM_LD(uint64_t, ((uint8_t *)&F.l82));
                                                                F.l81 = t505;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            uint64_t t506 = F.l81;
                                                            GM_ST(uint64_t, (((uint8_t *)t489) + (uintptr_t)t491 * 8), t506);
                                                            goto gm_lb9;
                                                        }
gm_lb26:;
                                                        {
                                                            uint8_t t507 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t508 = (uint8_t)(t507 == ((uint8_t)19ULL));
                                                            if (!t508) {
                                                                goto gm_lb27;
                                                            }
                                                            void * t509 = F.l6;
                                                            void * t510 = F.l12;
                                                            uint32_t t511 = GM_LD(uint32_t, (((uint8_t *)t510) + 4));
                                                            void * t512 = F.l6;
                                                            void * t513 = F.l12;
                                                            uint32_t t514 = GM_LD(uint32_t, (((uint8_t *)t513) + 8));
                                                            uint64_t t515 = GM_LD(uint64_t, (((uint8_t *)t512) + (uintptr_t)t514 * 8));
                                                            void * t516 = F.l6;
                                                            void * t517 = F.l12;
                                                            uint32_t t518 = GM_LD(uint32_t, (((uint8_t *)t517) + 12));
                                                            uint64_t t519 = GM_LD(uint64_t, (((uint8_t *)t516) + (uintptr_t)t518 * 8));
                                                            uint64_t t520 = (uint64_t)((uint64_t)t515 + (uint64_t)t519);
                                                            void * t521 = F.l12;
                                                            uint16_t t522 = GM_LD(uint16_t, (((uint8_t *)t521) + 2));
                                                            uint32_t t523 = (uint32_t)t522;
                                                            uint64_t t524 = gm_f_mask64_vvoc1f6(t523);
                                                            uint64_t t525 = (uint64_t)(t520 & t524);
                                                            GM_ST(uint64_t, (((uint8_t *)t509) + (uintptr_t)t511 * 8), t525);
                                                            goto gm_lb9;
                                                        }
gm_lb27:;
                                                        {
                                                            uint8_t t526 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t527 = (uint8_t)(t526 == ((uint8_t)20ULL));
                                                            if (!t527) {
                                                                goto gm_lb28;
                                                            }
                                                            void * t528 = F.l6;
                                                            void * t529 = F.l12;
                                                            uint32_t t530 = GM_LD(uint32_t, (((uint8_t *)t529) + 4));
                                                            void * t531 = F.l6;
                                                            void * t532 = F.l12;
                                                            uint32_t t533 = GM_LD(uint32_t, (((uint8_t *)t532) + 8));
                                                            uint64_t t534 = GM_LD(uint64_t, (((uint8_t *)t531) + (uintptr_t)t533 * 8));
                                                            void * t535 = F.l6;
                                                            void * t536 = F.l12;
                                                            uint32_t t537 = GM_LD(uint32_t, (((uint8_t *)t536) + 12));
                                                            uint64_t t538 = GM_LD(uint64_t, (((uint8_t *)t535) + (uintptr_t)t537 * 8));
                                                            uint64_t t539 = (uint64_t)((uint64_t)t534 - (uint64_t)t538);
                                                            void * t540 = F.l12;
                                                            uint16_t t541 = GM_LD(uint16_t, (((uint8_t *)t540) + 2));
                                                            uint32_t t542 = (uint32_t)t541;
                                                            uint64_t t543 = gm_f_mask64_vvoc1f6(t542);
                                                            uint64_t t544 = (uint64_t)(t539 & t543);
                                                            GM_ST(uint64_t, (((uint8_t *)t528) + (uintptr_t)t530 * 8), t544);
                                                            goto gm_lb9;
                                                        }
gm_lb28:;
                                                        {
                                                            uint8_t t545 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t546 = (uint8_t)(t545 == ((uint8_t)21ULL));
                                                            if (!t546) {
                                                                goto gm_lb29;
                                                            }
                                                            void * t547 = F.l6;
                                                            void * t548 = F.l12;
                                                            uint32_t t549 = GM_LD(uint32_t, (((uint8_t *)t548) + 4));
                                                            void * t550 = F.l6;
                                                            void * t551 = F.l12;
                                                            uint32_t t552 = GM_LD(uint32_t, (((uint8_t *)t551) + 8));
                                                            uint64_t t553 = GM_LD(uint64_t, (((uint8_t *)t550) + (uintptr_t)t552 * 8));
                                                            void * t554 = F.l6;
                                                            void * t555 = F.l12;
                                                            uint32_t t556 = GM_LD(uint32_t, (((uint8_t *)t555) + 12));
                                                            uint64_t t557 = GM_LD(uint64_t, (((uint8_t *)t554) + (uintptr_t)t556 * 8));
                                                            uint64_t t558 = (uint64_t)((uint64_t)t553 * (uint64_t)t557);
                                                            void * t559 = F.l12;
                                                            uint16_t t560 = GM_LD(uint16_t, (((uint8_t *)t559) + 2));
                                                            uint32_t t561 = (uint32_t)t560;
                                                            uint64_t t562 = gm_f_mask64_vvoc1f6(t561);
                                                            uint64_t t563 = (uint64_t)(t558 & t562);
                                                            GM_ST(uint64_t, (((uint8_t *)t547) + (uintptr_t)t549 * 8), t563);
                                                            goto gm_lb9;
                                                        }
gm_lb29:;
                                                        {
                                                            uint8_t t564 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t565 = (uint8_t)(t564 == ((uint8_t)22ULL));
                                                            if (!t565) {
                                                                goto gm_lb30;
                                                            }
                                                            void * t566 = F.l6;
                                                            void * t567 = F.l12;
                                                            uint32_t t568 = GM_LD(uint32_t, (((uint8_t *)t567) + 4));
                                                            void * t569 = F.l6;
                                                            void * t570 = F.l12;
                                                            uint32_t t571 = GM_LD(uint32_t, (((uint8_t *)t570) + 8));
                                                            uint64_t t572 = GM_LD(uint64_t, (((uint8_t *)t569) + (uintptr_t)t571 * 8));
                                                            double t573;
                                                            memset(&t573, 0, sizeof t573); memcpy(&t573, ((uint8_t *)&t572), sizeof t573 < 8 ? sizeof t573 : 8);
                                                            void * t574 = F.l6;
                                                            void * t575 = F.l12;
                                                            uint32_t t576 = GM_LD(uint32_t, (((uint8_t *)t575) + 12));
                                                            uint64_t t577 = GM_LD(uint64_t, (((uint8_t *)t574) + (uintptr_t)t576 * 8));
                                                            double t578;
                                                            memset(&t578, 0, sizeof t578); memcpy(&t578, ((uint8_t *)&t577), sizeof t578 < 8 ? sizeof t578 : 8);
                                                            double t579 = (t573 + t578);
                                                            uint64_t t580;
                                                            memset(&t580, 0, sizeof t580); memcpy(&t580, ((uint8_t *)&t579), sizeof t580 < 8 ? sizeof t580 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t566) + (uintptr_t)t568 * 8), t580);
                                                            goto gm_lb9;
                                                        }
gm_lb30:;
                                                        {
                                                            uint8_t t581 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t582 = (uint8_t)(t581 == ((uint8_t)23ULL));
                                                            if (!t582) {
                                                                goto gm_lb31;
                                                            }
                                                            void * t583 = F.l6;
                                                            void * t584 = F.l12;
                                                            uint32_t t585 = GM_LD(uint32_t, (((uint8_t *)t584) + 4));
                                                            void * t586 = F.l6;
                                                            void * t587 = F.l12;
                                                            uint32_t t588 = GM_LD(uint32_t, (((uint8_t *)t587) + 8));
                                                            uint64_t t589 = GM_LD(uint64_t, (((uint8_t *)t586) + (uintptr_t)t588 * 8));
                                                            double t590;
                                                            memset(&t590, 0, sizeof t590); memcpy(&t590, ((uint8_t *)&t589), sizeof t590 < 8 ? sizeof t590 : 8);
                                                            void * t591 = F.l6;
                                                            void * t592 = F.l12;
                                                            uint32_t t593 = GM_LD(uint32_t, (((uint8_t *)t592) + 12));
                                                            uint64_t t594 = GM_LD(uint64_t, (((uint8_t *)t591) + (uintptr_t)t593 * 8));
                                                            double t595;
                                                            memset(&t595, 0, sizeof t595); memcpy(&t595, ((uint8_t *)&t594), sizeof t595 < 8 ? sizeof t595 : 8);
                                                            double t596 = (t590 - t595);
                                                            uint64_t t597;
                                                            memset(&t597, 0, sizeof t597); memcpy(&t597, ((uint8_t *)&t596), sizeof t597 < 8 ? sizeof t597 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t583) + (uintptr_t)t585 * 8), t597);
                                                            goto gm_lb9;
                                                        }
gm_lb31:;
                                                        {
                                                            uint8_t t598 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t599 = (uint8_t)(t598 == ((uint8_t)24ULL));
                                                            if (!t599) {
                                                                goto gm_lb32;
                                                            }
                                                            void * t600 = F.l6;
                                                            void * t601 = F.l12;
                                                            uint32_t t602 = GM_LD(uint32_t, (((uint8_t *)t601) + 4));
                                                            void * t603 = F.l6;
                                                            void * t604 = F.l12;
                                                            uint32_t t605 = GM_LD(uint32_t, (((uint8_t *)t604) + 8));
                                                            uint64_t t606 = GM_LD(uint64_t, (((uint8_t *)t603) + (uintptr_t)t605 * 8));
                                                            double t607;
                                                            memset(&t607, 0, sizeof t607); memcpy(&t607, ((uint8_t *)&t606), sizeof t607 < 8 ? sizeof t607 : 8);
                                                            void * t608 = F.l6;
                                                            void * t609 = F.l12;
                                                            uint32_t t610 = GM_LD(uint32_t, (((uint8_t *)t609) + 12));
                                                            uint64_t t611 = GM_LD(uint64_t, (((uint8_t *)t608) + (uintptr_t)t610 * 8));
                                                            double t612;
                                                            memset(&t612, 0, sizeof t612); memcpy(&t612, ((uint8_t *)&t611), sizeof t612 < 8 ? sizeof t612 : 8);
                                                            double t613 = (t607 * t612);
                                                            uint64_t t614;
                                                            memset(&t614, 0, sizeof t614); memcpy(&t614, ((uint8_t *)&t613), sizeof t614 < 8 ? sizeof t614 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t600) + (uintptr_t)t602 * 8), t614);
                                                            goto gm_lb9;
                                                        }
gm_lb32:;
                                                        {
                                                            uint8_t t615 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t616 = (uint8_t)(t615 == ((uint8_t)25ULL));
                                                            if (!t616) {
                                                                goto gm_lb33;
                                                            }
                                                            void * t617 = F.l6;
                                                            void * t618 = F.l12;
                                                            uint32_t t619 = GM_LD(uint32_t, (((uint8_t *)t618) + 4));
                                                            void * t620 = F.l6;
                                                            void * t621 = F.l12;
                                                            uint32_t t622 = GM_LD(uint32_t, (((uint8_t *)t621) + 8));
                                                            uint64_t t623 = GM_LD(uint64_t, (((uint8_t *)t620) + (uintptr_t)t622 * 8));
                                                            double t624;
                                                            memset(&t624, 0, sizeof t624); memcpy(&t624, ((uint8_t *)&t623), sizeof t624 < 8 ? sizeof t624 : 8);
                                                            void * t625 = F.l6;
                                                            void * t626 = F.l12;
                                                            uint32_t t627 = GM_LD(uint32_t, (((uint8_t *)t626) + 12));
                                                            uint64_t t628 = GM_LD(uint64_t, (((uint8_t *)t625) + (uintptr_t)t627 * 8));
                                                            double t629;
                                                            memset(&t629, 0, sizeof t629); memcpy(&t629, ((uint8_t *)&t628), sizeof t629 < 8 ? sizeof t629 : 8);
                                                            double t630 = (t624 / t629);
                                                            uint64_t t631;
                                                            memset(&t631, 0, sizeof t631); memcpy(&t631, ((uint8_t *)&t630), sizeof t631 < 8 ? sizeof t631 : 8);
                                                            GM_ST(uint64_t, (((uint8_t *)t617) + (uintptr_t)t619 * 8), t631);
                                                            goto gm_lb9;
                                                        }
gm_lb33:;
                                                        {
                                                            uint8_t t632 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t633 = (uint8_t)(t632 == ((uint8_t)26ULL));
                                                            if (!t633) {
                                                                goto gm_lb34;
                                                            }
                                                            void * t634 = F.l6;
                                                            void * t635 = F.l12;
                                                            uint32_t t636 = GM_LD(uint32_t, (((uint8_t *)t635) + 4));
                                                            void * t637 = F.l6;
                                                            void * t638 = F.l12;
                                                            uint32_t t639 = GM_LD(uint32_t, (((uint8_t *)t638) + 8));
                                                            uint64_t t640 = GM_LD(uint64_t, (((uint8_t *)t637) + (uintptr_t)t639 * 8));
                                                            void * t641 = F.l6;
                                                            void * t642 = F.l12;
                                                            uint32_t t643 = GM_LD(uint32_t, (((uint8_t *)t642) + 12));
                                                            uint64_t t644 = GM_LD(uint64_t, (((uint8_t *)t641) + (uintptr_t)t643 * 8));
                                                            uint64_t t645 = (uint64_t)(t640 & t644);
                                                            GM_ST(uint64_t, (((uint8_t *)t634) + (uintptr_t)t636 * 8), t645);
                                                            goto gm_lb9;
                                                        }
gm_lb34:;
                                                        {
                                                            uint8_t t646 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t647 = (uint8_t)(t646 == ((uint8_t)27ULL));
                                                            if (!t647) {
                                                                goto gm_lb35;
                                                            }
                                                            void * t648 = F.l6;
                                                            void * t649 = F.l12;
                                                            uint32_t t650 = GM_LD(uint32_t, (((uint8_t *)t649) + 4));
                                                            void * t651 = F.l6;
                                                            void * t652 = F.l12;
                                                            uint32_t t653 = GM_LD(uint32_t, (((uint8_t *)t652) + 8));
                                                            uint64_t t654 = GM_LD(uint64_t, (((uint8_t *)t651) + (uintptr_t)t653 * 8));
                                                            void * t655 = F.l6;
                                                            void * t656 = F.l12;
                                                            uint32_t t657 = GM_LD(uint32_t, (((uint8_t *)t656) + 12));
                                                            uint64_t t658 = GM_LD(uint64_t, (((uint8_t *)t655) + (uintptr_t)t657 * 8));
                                                            uint64_t t659 = (uint64_t)(t654 | t658);
                                                            GM_ST(uint64_t, (((uint8_t *)t648) + (uintptr_t)t650 * 8), t659);
                                                            goto gm_lb9;
                                                        }
gm_lb35:;
                                                        {
                                                            uint8_t t660 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t661 = (uint8_t)(t660 == ((uint8_t)28ULL));
                                                            if (!t661) {
                                                                goto gm_lb36;
                                                            }
                                                            void * t662 = F.l6;
                                                            void * t663 = F.l12;
                                                            uint32_t t664 = GM_LD(uint32_t, (((uint8_t *)t663) + 4));
                                                            void * t665 = F.l6;
                                                            void * t666 = F.l12;
                                                            uint32_t t667 = GM_LD(uint32_t, (((uint8_t *)t666) + 8));
                                                            uint64_t t668 = GM_LD(uint64_t, (((uint8_t *)t665) + (uintptr_t)t667 * 8));
                                                            void * t669 = F.l6;
                                                            void * t670 = F.l12;
                                                            uint32_t t671 = GM_LD(uint32_t, (((uint8_t *)t670) + 12));
                                                            uint64_t t672 = GM_LD(uint64_t, (((uint8_t *)t669) + (uintptr_t)t671 * 8));
                                                            uint64_t t673 = (uint64_t)(t668 ^ t672);
                                                            GM_ST(uint64_t, (((uint8_t *)t662) + (uintptr_t)t664 * 8), t673);
                                                            goto gm_lb9;
                                                        }
gm_lb36:;
                                                        {
                                                            uint8_t t674 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t675 = (uint8_t)(t674 == ((uint8_t)29ULL));
                                                            if (!t675) {
                                                                goto gm_lb37;
                                                            }
                                                            void * t676 = F.l6;
                                                            void * t677 = F.l12;
                                                            uint32_t t678 = GM_LD(uint32_t, (((uint8_t *)t677) + 4));
                                                            void * t679 = (void *)(((uint8_t *)t676) + (uintptr_t)t678 * 8);
                                                            F.l16 = t679;
                                                            void * t680 = F.l16;
                                                            void * t681 = F.l16;
                                                            uint64_t t682 = GM_LD(uint64_t, ((uint8_t *)t681));
                                                            void * t683 = F.l12;
                                                            uint32_t t684 = GM_LD(uint32_t, (((uint8_t *)t683) + 8));
                                                            uint64_t t685 = (uint64_t)t684;
                                                            void * t686 = F.l12;
                                                            uint32_t t687 = GM_LD(uint32_t, (((uint8_t *)t686) + 12));
                                                            uint64_t t688 = (uint64_t)t687;
                                                            unsigned __int128 n689 = (unsigned __int128)((uint64_t)32ULL);
                                                            if (n689 >= 64) gm_trap_shift((uint64_t)n689, "u64", gm_srcgc0h5so8ul3j, 329, 54);
                                                            uint64_t t690 = (uint64_t)((uint64_t)t688 << (int)n689);
                                                            uint64_t t691 = (uint64_t)(t685 | t690);
                                                            uint64_t t692 = (uint64_t)((uint64_t)t682 + (uint64_t)t691);
                                                            GM_ST(uint64_t, ((uint8_t *)t680), t692);
                                                            goto gm_lb9;
                                                        }
gm_lb37:;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t693 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t694 = (uint8_t)(t693 == ((uint8_t)30ULL));
                                                            if (!t694) {
                                                                goto gm_lb38;
                                                            }
                                                            void * t695 = F.l6;
                                                            void * t696 = F.l12;
                                                            uint32_t t697 = GM_LD(uint32_t, (((uint8_t *)t696) + 4));
                                                            void * t698 = F.l6;
                                                            void * t699 = F.l12;
                                                            uint32_t t700 = GM_LD(uint32_t, (((uint8_t *)t699) + 8));
                                                            uint64_t t701 = GM_LD(uint64_t, (((uint8_t *)t698) + (uintptr_t)t700 * 8));
                                                            uint8_t t702 = ((t701 == ((uint64_t)0ULL)));
                                                            if (t702) {
                                                                F.l83 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l83 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t703 = F.l83;
                                                            GM_ST(uint64_t, (((uint8_t *)t695) + (uintptr_t)t697 * 8), t703);
                                                            goto gm_lb9;
                                                        }
gm_lb38:;
                                                        {
                                                            uint8_t t704 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t705 = (uint8_t)(t704 == ((uint8_t)31ULL));
                                                            if (!t705) {
                                                                goto gm_lb39;
                                                            }
                                                            void * t706 = F.l6;
                                                            void * t707 = F.l12;
                                                            uint32_t t708 = GM_LD(uint32_t, (((uint8_t *)t707) + 4));
                                                            void * t709 = F.l6;
                                                            void * t710 = F.l12;
                                                            uint32_t t711 = GM_LD(uint32_t, (((uint8_t *)t710) + 8));
                                                            uint64_t t712 = GM_LD(uint64_t, (((uint8_t *)t709) + (uintptr_t)t711 * 8));
                                                            void * t713 = F.l12;
                                                            uint16_t t714 = GM_LD(uint16_t, (((uint8_t *)t713) + 2));
                                                            uint32_t t715 = (uint32_t)t714;
                                                            uint64_t t716 = gm_f_mask64_vvoc1f6(t715);
                                                            uint64_t t717 = (uint64_t)(t712 & t716);
                                                            GM_ST(uint64_t, (((uint8_t *)t706) + (uintptr_t)t708 * 8), t717);
                                                            goto gm_lb9;
                                                        }
gm_lb39:;
                                                        {
                                                            uint8_t t718 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t719 = (uint8_t)(t718 == ((uint8_t)32ULL));
                                                            if (!t719) {
                                                                goto gm_lb40;
                                                            }
                                                            void * t720 = F.l6;
                                                            void * t721 = F.l12;
                                                            uint32_t t722 = GM_LD(uint32_t, (((uint8_t *)t721) + 4));
                                                            void * t723 = F.l6;
                                                            void * t724 = F.l12;
                                                            uint32_t t725 = GM_LD(uint32_t, (((uint8_t *)t724) + 8));
                                                            uint64_t t726 = GM_LD(uint64_t, (((uint8_t *)t723) + (uintptr_t)t725 * 8));
                                                            void * t727 = F.l12;
                                                            uint8_t t728 = GM_LD(uint8_t, (((uint8_t *)t727) + 1));
                                                            uint32_t t729 = (uint32_t)t728;
                                                            int64_t t730 = gm_f_sext_g6f00aa(t726, t729);
                                                            uint64_t t731;
                                                            memset(&t731, 0, sizeof t731); memcpy(&t731, ((uint8_t *)&t730), sizeof t731 < 8 ? sizeof t731 : 8);
                                                            void * t732 = F.l12;
                                                            uint16_t t733 = GM_LD(uint16_t, (((uint8_t *)t732) + 2));
                                                            uint32_t t734 = (uint32_t)t733;
                                                            uint64_t t735 = gm_f_mask64_vvoc1f6(t734);
                                                            uint64_t t736 = (uint64_t)(t731 & t735);
                                                            GM_ST(uint64_t, (((uint8_t *)t720) + (uintptr_t)t722 * 8), t736);
                                                            goto gm_lb9;
                                                        }
gm_lb40:;
                                                        {
                                                            uint8_t t737 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t738 = (uint8_t)(t737 == ((uint8_t)33ULL));
                                                            if (!t738) {
                                                                goto gm_lb41;
                                                            }
                                                            void * t739 = F.l6;
                                                            void * t740 = F.l12;
                                                            uint32_t t741 = GM_LD(uint32_t, (((uint8_t *)t740) + 4));
                                                            void * t742 = F.l6;
                                                            void * t743 = F.l12;
                                                            uint32_t t744 = GM_LD(uint32_t, (((uint8_t *)t743) + 8));
                                                            uint64_t t745 = GM_LD(uint64_t, (((uint8_t *)t742) + (uintptr_t)t744 * 8));
                                                            void * t746 = F.l6;
                                                            void * t747 = F.l12;
                                                            uint32_t t748 = GM_LD(uint32_t, (((uint8_t *)t747) + 12));
                                                            uint64_t t749 = GM_LD(uint64_t, (((uint8_t *)t746) + (uintptr_t)t748 * 8));
                                                            uint8_t t750 = (t745 < t749);
                                                            if (t750) {
                                                                F.l84 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l84 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t751 = F.l84;
                                                            GM_ST(uint64_t, (((uint8_t *)t739) + (uintptr_t)t741 * 8), t751);
                                                            goto gm_lb9;
                                                        }
gm_lb41:;
                                                        {
                                                            uint8_t t752 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t753 = (uint8_t)(t752 == ((uint8_t)34ULL));
                                                            if (!t753) {
                                                                goto gm_lb42;
                                                            }
                                                            void * t754 = F.l6;
                                                            void * t755 = F.l12;
                                                            uint32_t t756 = GM_LD(uint32_t, (((uint8_t *)t755) + 4));
                                                            void * t757 = F.l6;
                                                            void * t758 = F.l12;
                                                            uint32_t t759 = GM_LD(uint32_t, (((uint8_t *)t758) + 8));
                                                            uint64_t t760 = GM_LD(uint64_t, (((uint8_t *)t757) + (uintptr_t)t759 * 8));
                                                            void * t761 = F.l6;
                                                            void * t762 = F.l12;
                                                            uint32_t t763 = GM_LD(uint32_t, (((uint8_t *)t762) + 12));
                                                            uint64_t t764 = GM_LD(uint64_t, (((uint8_t *)t761) + (uintptr_t)t763 * 8));
                                                            uint8_t t765 = (t760 <= t764);
                                                            if (t765) {
                                                                F.l85 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l85 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t766 = F.l85;
                                                            GM_ST(uint64_t, (((uint8_t *)t754) + (uintptr_t)t756 * 8), t766);
                                                            goto gm_lb9;
                                                        }
gm_lb42:;
                                                        {
                                                            uint8_t t767 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t768 = (uint8_t)(t767 == ((uint8_t)35ULL));
                                                            if (!t768) {
                                                                goto gm_lb43;
                                                            }
                                                            void * t769 = F.l6;
                                                            void * t770 = F.l12;
                                                            uint32_t t771 = GM_LD(uint32_t, (((uint8_t *)t770) + 4));
                                                            void * t772 = F.l6;
                                                            void * t773 = F.l12;
                                                            uint32_t t774 = GM_LD(uint32_t, (((uint8_t *)t773) + 8));
                                                            uint64_t t775 = GM_LD(uint64_t, (((uint8_t *)t772) + (uintptr_t)t774 * 8));
                                                            int64_t t776;
                                                            memset(&t776, 0, sizeof t776); memcpy(&t776, ((uint8_t *)&t775), sizeof t776 < 8 ? sizeof t776 : 8);
                                                            void * t777 = F.l6;
                                                            void * t778 = F.l12;
                                                            uint32_t t779 = GM_LD(uint32_t, (((uint8_t *)t778) + 12));
                                                            uint64_t t780 = GM_LD(uint64_t, (((uint8_t *)t777) + (uintptr_t)t779 * 8));
                                                            int64_t t781;
                                                            memset(&t781, 0, sizeof t781); memcpy(&t781, ((uint8_t *)&t780), sizeof t781 < 8 ? sizeof t781 : 8);
                                                            uint8_t t782 = (t776 < t781);
                                                            if (t782) {
                                                                F.l86 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l86 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t783 = F.l86;
                                                            GM_ST(uint64_t, (((uint8_t *)t769) + (uintptr_t)t771 * 8), t783);
                                                            goto gm_lb9;
                                                        }
gm_lb43:;
                                                        {
                                                            uint8_t t784 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t785 = (uint8_t)(t784 == ((uint8_t)36ULL));
                                                            if (!t785) {
                                                                goto gm_lb44;
                                                            }
                                                            void * t786 = F.l6;
                                                            void * t787 = F.l12;
                                                            uint32_t t788 = GM_LD(uint32_t, (((uint8_t *)t787) + 4));
                                                            void * t789 = F.l6;
                                                            void * t790 = F.l12;
                                                            uint32_t t791 = GM_LD(uint32_t, (((uint8_t *)t790) + 8));
                                                            uint64_t t792 = GM_LD(uint64_t, (((uint8_t *)t789) + (uintptr_t)t791 * 8));
                                                            int64_t t793;
                                                            memset(&t793, 0, sizeof t793); memcpy(&t793, ((uint8_t *)&t792), sizeof t793 < 8 ? sizeof t793 : 8);
                                                            void * t794 = F.l6;
                                                            void * t795 = F.l12;
                                                            uint32_t t796 = GM_LD(uint32_t, (((uint8_t *)t795) + 12));
                                                            uint64_t t797 = GM_LD(uint64_t, (((uint8_t *)t794) + (uintptr_t)t796 * 8));
                                                            int64_t t798;
                                                            memset(&t798, 0, sizeof t798); memcpy(&t798, ((uint8_t *)&t797), sizeof t798 < 8 ? sizeof t798 : 8);
                                                            uint8_t t799 = (t793 <= t798);
                                                            if (t799) {
                                                                F.l87 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l87 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t800 = F.l87;
                                                            GM_ST(uint64_t, (((uint8_t *)t786) + (uintptr_t)t788 * 8), t800);
                                                            goto gm_lb9;
                                                        }
gm_lb44:;
                                                        {
                                                            uint8_t t801 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t802 = (uint8_t)(t801 == ((uint8_t)37ULL));
                                                            if (!t802) {
                                                                goto gm_lb45;
                                                            }
                                                            void * t803 = F.l6;
                                                            void * t804 = F.l12;
                                                            uint32_t t805 = GM_LD(uint32_t, (((uint8_t *)t804) + 4));
                                                            void * t806 = F.l6;
                                                            void * t807 = F.l12;
                                                            uint32_t t808 = GM_LD(uint32_t, (((uint8_t *)t807) + 8));
                                                            uint64_t t809 = GM_LD(uint64_t, (((uint8_t *)t806) + (uintptr_t)t808 * 8));
                                                            void * t810 = F.l12;
                                                            uint16_t t811 = GM_LD(uint16_t, (((uint8_t *)t810) + 2));
                                                            uint32_t t812 = (uint32_t)t811;
                                                            int64_t t813 = gm_f_sext_g6f00aa(t809, t812);
                                                            void * t814 = F.l6;
                                                            void * t815 = F.l12;
                                                            uint32_t t816 = GM_LD(uint32_t, (((uint8_t *)t815) + 12));
                                                            uint64_t t817 = GM_LD(uint64_t, (((uint8_t *)t814) + (uintptr_t)t816 * 8));
                                                            void * t818 = F.l12;
                                                            uint16_t t819 = GM_LD(uint16_t, (((uint8_t *)t818) + 2));
                                                            uint32_t t820 = (uint32_t)t819;
                                                            int64_t t821 = gm_f_sext_g6f00aa(t817, t820);
                                                            uint8_t t822 = (t813 < t821);
                                                            if (t822) {
                                                                F.l88 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l88 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t823 = F.l88;
                                                            GM_ST(uint64_t, (((uint8_t *)t803) + (uintptr_t)t805 * 8), t823);
                                                            goto gm_lb9;
                                                        }
gm_lb45:;
                                                        {
                                                            uint8_t t824 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t825 = (uint8_t)(t824 == ((uint8_t)38ULL));
                                                            if (!t825) {
                                                                goto gm_lb46;
                                                            }
                                                            void * t826 = F.l6;
                                                            void * t827 = F.l12;
                                                            uint32_t t828 = GM_LD(uint32_t, (((uint8_t *)t827) + 4));
                                                            void * t829 = F.l6;
                                                            void * t830 = F.l12;
                                                            uint32_t t831 = GM_LD(uint32_t, (((uint8_t *)t830) + 8));
                                                            uint64_t t832 = GM_LD(uint64_t, (((uint8_t *)t829) + (uintptr_t)t831 * 8));
                                                            void * t833 = F.l12;
                                                            uint16_t t834 = GM_LD(uint16_t, (((uint8_t *)t833) + 2));
                                                            uint32_t t835 = (uint32_t)t834;
                                                            int64_t t836 = gm_f_sext_g6f00aa(t832, t835);
                                                            void * t837 = F.l6;
                                                            void * t838 = F.l12;
                                                            uint32_t t839 = GM_LD(uint32_t, (((uint8_t *)t838) + 12));
                                                            uint64_t t840 = GM_LD(uint64_t, (((uint8_t *)t837) + (uintptr_t)t839 * 8));
                                                            void * t841 = F.l12;
                                                            uint16_t t842 = GM_LD(uint16_t, (((uint8_t *)t841) + 2));
                                                            uint32_t t843 = (uint32_t)t842;
                                                            int64_t t844 = gm_f_sext_g6f00aa(t840, t843);
                                                            uint8_t t845 = (t836 <= t844);
                                                            if (t845) {
                                                                F.l89 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l89 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t846 = F.l89;
                                                            GM_ST(uint64_t, (((uint8_t *)t826) + (uintptr_t)t828 * 8), t846);
                                                            goto gm_lb9;
                                                        }
gm_lb46:;
                                                        {
                                                            uint8_t t847 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t848 = (uint8_t)(t847 == ((uint8_t)39ULL));
                                                            if (!t848) {
                                                                goto gm_lb47;
                                                            }
                                                            void * t849 = F.l6;
                                                            void * t850 = F.l12;
                                                            uint32_t t851 = GM_LD(uint32_t, (((uint8_t *)t850) + 4));
                                                            void * t852 = F.l6;
                                                            void * t853 = F.l12;
                                                            uint32_t t854 = GM_LD(uint32_t, (((uint8_t *)t853) + 8));
                                                            uint64_t t855 = GM_LD(uint64_t, (((uint8_t *)t852) + (uintptr_t)t854 * 8));
                                                            double t856;
                                                            memset(&t856, 0, sizeof t856); memcpy(&t856, ((uint8_t *)&t855), sizeof t856 < 8 ? sizeof t856 : 8);
                                                            void * t857 = F.l6;
                                                            void * t858 = F.l12;
                                                            uint32_t t859 = GM_LD(uint32_t, (((uint8_t *)t858) + 12));
                                                            uint64_t t860 = GM_LD(uint64_t, (((uint8_t *)t857) + (uintptr_t)t859 * 8));
                                                            double t861;
                                                            memset(&t861, 0, sizeof t861); memcpy(&t861, ((uint8_t *)&t860), sizeof t861 < 8 ? sizeof t861 : 8);
                                                            uint8_t t862 = (t856 < t861);
                                                            if (t862) {
                                                                F.l90 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l90 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t863 = F.l90;
                                                            GM_ST(uint64_t, (((uint8_t *)t849) + (uintptr_t)t851 * 8), t863);
                                                            goto gm_lb9;
                                                        }
gm_lb47:;
                                                        {
                                                            uint8_t t864 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t865 = (uint8_t)(t864 == ((uint8_t)40ULL));
                                                            if (!t865) {
                                                                goto gm_lb48;
                                                            }
                                                            void * t866 = F.l6;
                                                            void * t867 = F.l12;
                                                            uint32_t t868 = GM_LD(uint32_t, (((uint8_t *)t867) + 4));
                                                            void * t869 = F.l6;
                                                            void * t870 = F.l12;
                                                            uint32_t t871 = GM_LD(uint32_t, (((uint8_t *)t870) + 8));
                                                            uint64_t t872 = GM_LD(uint64_t, (((uint8_t *)t869) + (uintptr_t)t871 * 8));
                                                            double t873;
                                                            memset(&t873, 0, sizeof t873); memcpy(&t873, ((uint8_t *)&t872), sizeof t873 < 8 ? sizeof t873 : 8);
                                                            void * t874 = F.l6;
                                                            void * t875 = F.l12;
                                                            uint32_t t876 = GM_LD(uint32_t, (((uint8_t *)t875) + 12));
                                                            uint64_t t877 = GM_LD(uint64_t, (((uint8_t *)t874) + (uintptr_t)t876 * 8));
                                                            double t878;
                                                            memset(&t878, 0, sizeof t878); memcpy(&t878, ((uint8_t *)&t877), sizeof t878 < 8 ? sizeof t878 : 8);
                                                            uint8_t t879 = (t873 <= t878);
                                                            if (t879) {
                                                                F.l91 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l91 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t880 = F.l91;
                                                            GM_ST(uint64_t, (((uint8_t *)t866) + (uintptr_t)t868 * 8), t880);
                                                            goto gm_lb9;
                                                        }
gm_lb48:;
                                                        {
                                                            uint8_t t881 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t882 = (uint8_t)(t881 == ((uint8_t)41ULL));
                                                            if (!t882) {
                                                                goto gm_lb49;
                                                            }
                                                            void * t883 = F.l6;
                                                            void * t884 = F.l12;
                                                            uint32_t t885 = GM_LD(uint32_t, (((uint8_t *)t884) + 4));
                                                            void * t886 = F.l6;
                                                            void * t887 = F.l12;
                                                            uint32_t t888 = GM_LD(uint32_t, (((uint8_t *)t887) + 8));
                                                            uint64_t t889 = GM_LD(uint64_t, (((uint8_t *)t886) + (uintptr_t)t888 * 8));
                                                            void * t890 = F.l6;
                                                            void * t891 = F.l12;
                                                            uint32_t t892 = GM_LD(uint32_t, (((uint8_t *)t891) + 12));
                                                            uint64_t t893 = GM_LD(uint64_t, (((uint8_t *)t890) + (uintptr_t)t892 * 8));
                                                            uint8_t t894 = ((t889 == t893));
                                                            if (t894) {
                                                                F.l92 = ((uint64_t)1ULL);
                                                            } else {
                                                                F.l92 = ((uint64_t)0ULL);
                                                            }
                                                            uint64_t t895 = F.l92;
                                                            GM_ST(uint64_t, (((uint8_t *)t883) + (uintptr_t)t885 * 8), t895);
                                                            goto gm_lb9;
                                                        }
gm_lb49:;
                                                        {
                                                            uint8_t t896 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t897 = (uint8_t)(t896 == ((uint8_t)42ULL));
                                                            if (!t897) {
                                                                goto gm_lb50;
                                                            }
                                                            void * t898 = F.l6;
                                                            void * t899 = F.l12;
                                                            uint32_t t900 = GM_LD(uint32_t, (((uint8_t *)t899) + 4));
                                                            void * t901 = F.l6;
                                                            void * t902 = F.l12;
                                                            uint32_t t903 = GM_LD(uint32_t, (((uint8_t *)t902) + 8));
                                                            uint64_t t904 = GM_LD(uint64_t, (((uint8_t *)t901) + (uintptr_t)t903 * 8));
                                                            void * t905 = F.l6;
                                                            void * t906 = F.l12;
                                                            uint32_t t907 = GM_LD(uint32_t, (((uint8_t *)t906) + 12));
                                                            uint64_t t908 = GM_LD(uint64_t, (((uint8_t *)t905) + (uintptr_t)t907 * 8));
                                                            uint8_t t909 = ((t904 == t908));
                                                            if (t909) {
                                                                F.l93 = ((uint64_t)0ULL);
                                                            } else {
                                                                F.l93 = ((uint64_t)1ULL);
                                                            }
                                                            uint64_t t910 = F.l93;
                                                            GM_ST(uint64_t, (((uint8_t *)t898) + (uintptr_t)t900 * 8), t910);
                                                            goto gm_lb9;
                                                        }
gm_lb50:;
                                                        {
                                                            uint8_t t911 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t912 = (uint8_t)(t911 == ((uint8_t)43ULL));
                                                            if (!t912) {
                                                                goto gm_lb51;
                                                            }
                                                            void * t913 = F.l6;
                                                            void * t914 = F.l12;
                                                            uint32_t t915 = GM_LD(uint32_t, (((uint8_t *)t914) + 4));
                                                            uint64_t t916 = GM_LD(uint64_t, (((uint8_t *)t913) + (uintptr_t)t915 * 8));
                                                            void * t917 = F.l6;
                                                            void * t918 = F.l12;
                                                            uint32_t t919 = GM_LD(uint32_t, (((uint8_t *)t918) + 8));
                                                            uint64_t t920 = GM_LD(uint64_t, (((uint8_t *)t917) + (uintptr_t)t919 * 8));
                                                            uint8_t t921 = (t916 < t920);
                                                            uint8_t t922 = (uint8_t)!t921;
                                                            if (t922) {
                                                                void * t923 = F.l7;
                                                                void * t924 = F.l12;
                                                                uint32_t t925 = GM_LD(uint32_t, (((uint8_t *)t924) + 12));
                                                                uint64_t t926 = (uint64_t)t925;
                                                                void * t927 = gm_f_bc_at_91tc4br(t923, t926);
                                                                F.l9 = t927;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb51:;
                                                        {
                                                            uint8_t t928 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t929 = (uint8_t)(t928 == ((uint8_t)44ULL));
                                                            if (!t929) {
                                                                goto gm_lb52;
                                                            }
                                                            void * t930 = F.l6;
                                                            void * t931 = F.l12;
                                                            uint32_t t932 = GM_LD(uint32_t, (((uint8_t *)t931) + 4));
                                                            uint64_t t933 = GM_LD(uint64_t, (((uint8_t *)t930) + (uintptr_t)t932 * 8));
                                                            void * t934 = F.l6;
                                                            void * t935 = F.l12;
                                                            uint32_t t936 = GM_LD(uint32_t, (((uint8_t *)t935) + 8));
                                                            uint64_t t937 = GM_LD(uint64_t, (((uint8_t *)t934) + (uintptr_t)t936 * 8));
                                                            uint8_t t938 = (t933 <= t937);
                                                            uint8_t t939 = (uint8_t)!t938;
                                                            if (t939) {
                                                                void * t940 = F.l7;
                                                                void * t941 = F.l12;
                                                                uint32_t t942 = GM_LD(uint32_t, (((uint8_t *)t941) + 12));
                                                                uint64_t t943 = (uint64_t)t942;
                                                                void * t944 = gm_f_bc_at_91tc4br(t940, t943);
                                                                F.l9 = t944;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb52:;
                                                        {
                                                            uint8_t t945 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t946 = (uint8_t)(t945 == ((uint8_t)45ULL));
                                                            if (!t946) {
                                                                goto gm_lb53;
                                                            }
                                                            void * t947 = F.l6;
                                                            void * t948 = F.l12;
                                                            uint32_t t949 = GM_LD(uint32_t, (((uint8_t *)t948) + 4));
                                                            uint64_t t950 = GM_LD(uint64_t, (((uint8_t *)t947) + (uintptr_t)t949 * 8));
                                                            int64_t t951;
                                                            memset(&t951, 0, sizeof t951); memcpy(&t951, ((uint8_t *)&t950), sizeof t951 < 8 ? sizeof t951 : 8);
                                                            void * t952 = F.l6;
                                                            void * t953 = F.l12;
                                                            uint32_t t954 = GM_LD(uint32_t, (((uint8_t *)t953) + 8));
                                                            uint64_t t955 = GM_LD(uint64_t, (((uint8_t *)t952) + (uintptr_t)t954 * 8));
                                                            int64_t t956;
                                                            memset(&t956, 0, sizeof t956); memcpy(&t956, ((uint8_t *)&t955), sizeof t956 < 8 ? sizeof t956 : 8);
                                                            uint8_t t957 = (t951 < t956);
                                                            uint8_t t958 = (uint8_t)!t957;
                                                            if (t958) {
                                                                void * t959 = F.l7;
                                                                void * t960 = F.l12;
                                                                uint32_t t961 = GM_LD(uint32_t, (((uint8_t *)t960) + 12));
                                                                uint64_t t962 = (uint64_t)t961;
                                                                void * t963 = gm_f_bc_at_91tc4br(t959, t962);
                                                                F.l9 = t963;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb53:;
                                                        {
                                                            uint8_t t964 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t965 = (uint8_t)(t964 == ((uint8_t)46ULL));
                                                            if (!t965) {
                                                                goto gm_lb54;
                                                            }
                                                            void * t966 = F.l6;
                                                            void * t967 = F.l12;
                                                            uint32_t t968 = GM_LD(uint32_t, (((uint8_t *)t967) + 4));
                                                            uint64_t t969 = GM_LD(uint64_t, (((uint8_t *)t966) + (uintptr_t)t968 * 8));
                                                            int64_t t970;
                                                            memset(&t970, 0, sizeof t970); memcpy(&t970, ((uint8_t *)&t969), sizeof t970 < 8 ? sizeof t970 : 8);
                                                            void * t971 = F.l6;
                                                            void * t972 = F.l12;
                                                            uint32_t t973 = GM_LD(uint32_t, (((uint8_t *)t972) + 8));
                                                            uint64_t t974 = GM_LD(uint64_t, (((uint8_t *)t971) + (uintptr_t)t973 * 8));
                                                            int64_t t975;
                                                            memset(&t975, 0, sizeof t975); memcpy(&t975, ((uint8_t *)&t974), sizeof t975 < 8 ? sizeof t975 : 8);
                                                            uint8_t t976 = (t970 <= t975);
                                                            uint8_t t977 = (uint8_t)!t976;
                                                            if (t977) {
                                                                void * t978 = F.l7;
                                                                void * t979 = F.l12;
                                                                uint32_t t980 = GM_LD(uint32_t, (((uint8_t *)t979) + 12));
                                                                uint64_t t981 = (uint64_t)t980;
                                                                void * t982 = gm_f_bc_at_91tc4br(t978, t981);
                                                                F.l9 = t982;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb54:;
                                                        {
                                                            uint8_t t983 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t984 = (uint8_t)(t983 == ((uint8_t)47ULL));
                                                            if (!t984) {
                                                                goto gm_lb55;
                                                            }
                                                            void * t985 = F.l6;
                                                            void * t986 = F.l12;
                                                            uint32_t t987 = GM_LD(uint32_t, (((uint8_t *)t986) + 4));
                                                            uint64_t t988 = GM_LD(uint64_t, (((uint8_t *)t985) + (uintptr_t)t987 * 8));
                                                            void * t989 = F.l12;
                                                            uint16_t t990 = GM_LD(uint16_t, (((uint8_t *)t989) + 2));
                                                            uint32_t t991 = (uint32_t)t990;
                                                            int64_t t992 = gm_f_sext_g6f00aa(t988, t991);
                                                            void * t993 = F.l6;
                                                            void * t994 = F.l12;
                                                            uint32_t t995 = GM_LD(uint32_t, (((uint8_t *)t994) + 8));
                                                            uint64_t t996 = GM_LD(uint64_t, (((uint8_t *)t993) + (uintptr_t)t995 * 8));
                                                            void * t997 = F.l12;
                                                            uint16_t t998 = GM_LD(uint16_t, (((uint8_t *)t997) + 2));
                                                            uint32_t t999 = (uint32_t)t998;
                                                            int64_t t1000 = gm_f_sext_g6f00aa(t996, t999);
                                                            uint8_t t1001 = (t992 < t1000);
                                                            uint8_t t1002 = (uint8_t)!t1001;
                                                            if (t1002) {
                                                                void * t1003 = F.l7;
                                                                void * t1004 = F.l12;
                                                                uint32_t t1005 = GM_LD(uint32_t, (((uint8_t *)t1004) + 12));
                                                                uint64_t t1006 = (uint64_t)t1005;
                                                                void * t1007 = gm_f_bc_at_91tc4br(t1003, t1006);
                                                                F.l9 = t1007;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb55:;
                                                        {
                                                            uint8_t t1008 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1009 = (uint8_t)(t1008 == ((uint8_t)48ULL));
                                                            if (!t1009) {
                                                                goto gm_lb56;
                                                            }
                                                            void * t1010 = F.l6;
                                                            void * t1011 = F.l12;
                                                            uint32_t t1012 = GM_LD(uint32_t, (((uint8_t *)t1011) + 4));
                                                            uint64_t t1013 = GM_LD(uint64_t, (((uint8_t *)t1010) + (uintptr_t)t1012 * 8));
                                                            void * t1014 = F.l12;
                                                            uint16_t t1015 = GM_LD(uint16_t, (((uint8_t *)t1014) + 2));
                                                            uint32_t t1016 = (uint32_t)t1015;
                                                            int64_t t1017 = gm_f_sext_g6f00aa(t1013, t1016);
                                                            void * t1018 = F.l6;
                                                            void * t1019 = F.l12;
                                                            uint32_t t1020 = GM_LD(uint32_t, (((uint8_t *)t1019) + 8));
                                                            uint64_t t1021 = GM_LD(uint64_t, (((uint8_t *)t1018) + (uintptr_t)t1020 * 8));
                                                            void * t1022 = F.l12;
                                                            uint16_t t1023 = GM_LD(uint16_t, (((uint8_t *)t1022) + 2));
                                                            uint32_t t1024 = (uint32_t)t1023;
                                                            int64_t t1025 = gm_f_sext_g6f00aa(t1021, t1024);
                                                            uint8_t t1026 = (t1017 <= t1025);
                                                            uint8_t t1027 = (uint8_t)!t1026;
                                                            if (t1027) {
                                                                void * t1028 = F.l7;
                                                                void * t1029 = F.l12;
                                                                uint32_t t1030 = GM_LD(uint32_t, (((uint8_t *)t1029) + 12));
                                                                uint64_t t1031 = (uint64_t)t1030;
                                                                void * t1032 = gm_f_bc_at_91tc4br(t1028, t1031);
                                                                F.l9 = t1032;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb56:;
                                                        {
                                                            uint8_t t1033 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1034 = (uint8_t)(t1033 == ((uint8_t)49ULL));
                                                            if (!t1034) {
                                                                goto gm_lb57;
                                                            }
                                                            void * t1035 = F.l6;
                                                            void * t1036 = F.l12;
                                                            uint32_t t1037 = GM_LD(uint32_t, (((uint8_t *)t1036) + 4));
                                                            uint64_t t1038 = GM_LD(uint64_t, (((uint8_t *)t1035) + (uintptr_t)t1037 * 8));
                                                            double t1039;
                                                            memset(&t1039, 0, sizeof t1039); memcpy(&t1039, ((uint8_t *)&t1038), sizeof t1039 < 8 ? sizeof t1039 : 8);
                                                            void * t1040 = F.l6;
                                                            void * t1041 = F.l12;
                                                            uint32_t t1042 = GM_LD(uint32_t, (((uint8_t *)t1041) + 8));
                                                            uint64_t t1043 = GM_LD(uint64_t, (((uint8_t *)t1040) + (uintptr_t)t1042 * 8));
                                                            double t1044;
                                                            memset(&t1044, 0, sizeof t1044); memcpy(&t1044, ((uint8_t *)&t1043), sizeof t1044 < 8 ? sizeof t1044 : 8);
                                                            uint8_t t1045 = (t1039 < t1044);
                                                            uint8_t t1046 = (uint8_t)!t1045;
                                                            if (t1046) {
                                                                void * t1047 = F.l7;
                                                                void * t1048 = F.l12;
                                                                uint32_t t1049 = GM_LD(uint32_t, (((uint8_t *)t1048) + 12));
                                                                uint64_t t1050 = (uint64_t)t1049;
                                                                void * t1051 = gm_f_bc_at_91tc4br(t1047, t1050);
                                                                F.l9 = t1051;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb57:;
                                                        {
                                                            uint8_t t1052 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1053 = (uint8_t)(t1052 == ((uint8_t)50ULL));
                                                            if (!t1053) {
                                                                goto gm_lb58;
                                                            }
                                                            void * t1054 = F.l6;
                                                            void * t1055 = F.l12;
                                                            uint32_t t1056 = GM_LD(uint32_t, (((uint8_t *)t1055) + 4));
                                                            uint64_t t1057 = GM_LD(uint64_t, (((uint8_t *)t1054) + (uintptr_t)t1056 * 8));
                                                            double t1058;
                                                            memset(&t1058, 0, sizeof t1058); memcpy(&t1058, ((uint8_t *)&t1057), sizeof t1058 < 8 ? sizeof t1058 : 8);
                                                            void * t1059 = F.l6;
                                                            void * t1060 = F.l12;
                                                            uint32_t t1061 = GM_LD(uint32_t, (((uint8_t *)t1060) + 8));
                                                            uint64_t t1062 = GM_LD(uint64_t, (((uint8_t *)t1059) + (uintptr_t)t1061 * 8));
                                                            double t1063;
                                                            memset(&t1063, 0, sizeof t1063); memcpy(&t1063, ((uint8_t *)&t1062), sizeof t1063 < 8 ? sizeof t1063 : 8);
                                                            uint8_t t1064 = (t1058 <= t1063);
                                                            uint8_t t1065 = (uint8_t)!t1064;
                                                            if (t1065) {
                                                                void * t1066 = F.l7;
                                                                void * t1067 = F.l12;
                                                                uint32_t t1068 = GM_LD(uint32_t, (((uint8_t *)t1067) + 12));
                                                                uint64_t t1069 = (uint64_t)t1068;
                                                                void * t1070 = gm_f_bc_at_91tc4br(t1066, t1069);
                                                                F.l9 = t1070;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb58:;
                                                        {
                                                            uint8_t t1071 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1072 = (uint8_t)(t1071 == ((uint8_t)51ULL));
                                                            if (!t1072) {
                                                                goto gm_lb59;
                                                            }
                                                            void * t1073 = F.l6;
                                                            void * t1074 = F.l12;
                                                            uint32_t t1075 = GM_LD(uint32_t, (((uint8_t *)t1074) + 4));
                                                            uint64_t t1076 = GM_LD(uint64_t, (((uint8_t *)t1073) + (uintptr_t)t1075 * 8));
                                                            void * t1077 = F.l6;
                                                            void * t1078 = F.l12;
                                                            uint32_t t1079 = GM_LD(uint32_t, (((uint8_t *)t1078) + 8));
                                                            uint64_t t1080 = GM_LD(uint64_t, (((uint8_t *)t1077) + (uintptr_t)t1079 * 8));
                                                            uint8_t t1081 = ((t1076 == t1080));
                                                            if (t1081) {
                                                                void * t1082 = F.l7;
                                                                void * t1083 = F.l12;
                                                                uint32_t t1084 = GM_LD(uint32_t, (((uint8_t *)t1083) + 12));
                                                                uint64_t t1085 = (uint64_t)t1084;
                                                                void * t1086 = gm_f_bc_at_91tc4br(t1082, t1085);
                                                                F.l9 = t1086;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb59:;
                                                        {
                                                            uint8_t t1087 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1088 = (uint8_t)(t1087 == ((uint8_t)52ULL));
                                                            if (!t1088) {
                                                                goto gm_lb60;
                                                            }
                                                            void * t1089 = F.l6;
                                                            void * t1090 = F.l12;
                                                            uint32_t t1091 = GM_LD(uint32_t, (((uint8_t *)t1090) + 4));
                                                            uint64_t t1092 = GM_LD(uint64_t, (((uint8_t *)t1089) + (uintptr_t)t1091 * 8));
                                                            void * t1093 = F.l6;
                                                            void * t1094 = F.l12;
                                                            uint32_t t1095 = GM_LD(uint32_t, (((uint8_t *)t1094) + 8));
                                                            uint64_t t1096 = GM_LD(uint64_t, (((uint8_t *)t1093) + (uintptr_t)t1095 * 8));
                                                            uint8_t t1097 = (!(t1092 == t1096));
                                                            if (t1097) {
                                                                void * t1098 = F.l7;
                                                                void * t1099 = F.l12;
                                                                uint32_t t1100 = GM_LD(uint32_t, (((uint8_t *)t1099) + 12));
                                                                uint64_t t1101 = (uint64_t)t1100;
                                                                void * t1102 = gm_f_bc_at_91tc4br(t1098, t1101);
                                                                F.l9 = t1102;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb60:;
                                                        {
                                                            uint8_t t1103 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1104 = (uint8_t)(t1103 == ((uint8_t)53ULL));
                                                            if (!t1104) {
                                                                goto gm_lb61;
                                                            }
                                                            void * t1105 = F.l7;
                                                            void * t1106 = F.l12;
                                                            uint32_t t1107 = GM_LD(uint32_t, (((uint8_t *)t1106) + 4));
                                                            uint64_t t1108 = (uint64_t)t1107;
                                                            void * t1109 = gm_f_bc_at_91tc4br(t1105, t1108);
                                                            F.l9 = t1109;
                                                            goto gm_lb8;
                                                        }
gm_lb61:;
                                                        {
                                                            uint8_t t1110 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1111 = (uint8_t)(t1110 == ((uint8_t)54ULL));
                                                            if (!t1111) {
                                                                goto gm_lb62;
                                                            }
                                                            void * t1112 = F.l6;
                                                            void * t1113 = F.l12;
                                                            uint32_t t1114 = GM_LD(uint32_t, (((uint8_t *)t1113) + 4));
                                                            uint64_t t1115 = GM_LD(uint64_t, (((uint8_t *)t1112) + (uintptr_t)t1114 * 8));
                                                            uint8_t t1116 = ((t1115 == ((uint64_t)0ULL)));
                                                            if (t1116) {
                                                                void * t1117 = F.l7;
                                                                void * t1118 = F.l12;
                                                                uint32_t t1119 = GM_LD(uint32_t, (((uint8_t *)t1118) + 12));
                                                                uint64_t t1120 = (uint64_t)t1119;
                                                                void * t1121 = gm_f_bc_at_91tc4br(t1117, t1120);
                                                                F.l9 = t1121;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb62:;
                                                        {
                                                            uint8_t t1122 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1123 = (uint8_t)(t1122 == ((uint8_t)55ULL));
                                                            if (!t1123) {
                                                                goto gm_lb63;
                                                            }
                                                            void * t1124 = F.l6;
                                                            void * t1125 = F.l12;
                                                            uint32_t t1126 = GM_LD(uint32_t, (((uint8_t *)t1125) + 4));
                                                            uint64_t t1127 = GM_LD(uint64_t, (((uint8_t *)t1124) + (uintptr_t)t1126 * 8));
                                                            uint8_t t1128 = (!(t1127 == ((uint64_t)0ULL)));
                                                            if (t1128) {
                                                                void * t1129 = F.l7;
                                                                void * t1130 = F.l12;
                                                                uint32_t t1131 = GM_LD(uint32_t, (((uint8_t *)t1130) + 12));
                                                                uint64_t t1132 = (uint64_t)t1131;
                                                                void * t1133 = gm_f_bc_at_91tc4br(t1129, t1132);
                                                                F.l9 = t1133;
                                                                goto gm_lb8;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb63:;
                                                        {
                                                            uint8_t t1134 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1135 = (uint8_t)(t1134 == ((uint8_t)56ULL));
                                                            if (!t1135) {
                                                                goto gm_lb64;
                                                            }
                                                            void * t1136 = F.l0;
                                                            uint64_t t1137 = GM_LD(uint64_t, ((((uint8_t *)t1136) + 1600) + 8));
                                                            uint8_t t1138 = (t1137 > ((uint64_t)1ULL));
                                                            if (t1138) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1139 = F.l7;
                                                            void * t1140 = F.l12;
                                                            uint32_t t1141 = GM_LD(uint32_t, (((uint8_t *)t1140) + 4));
                                                            uint64_t t1142 = (uint64_t)t1141;
                                                            void * t1143 = gm_f_bc_at_91tc4br(t1139, t1142);
                                                            F.l9 = t1143;
                                                            goto gm_lb8;
                                                        }
gm_lb64:;
                                                        {
                                                            uint8_t t1144 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1145 = (uint8_t)(t1144 == ((uint8_t)57ULL));
                                                            if (!t1145) {
                                                                goto gm_lb65;
                                                            }
                                                            void * t1146 = F.l6;
                                                            void * t1147 = F.l12;
                                                            uint32_t t1148 = GM_LD(uint32_t, (((uint8_t *)t1147) + 4));
                                                            void * t1149 = F.l6;
                                                            void * t1150 = F.l12;
                                                            uint32_t t1151 = GM_LD(uint32_t, (((uint8_t *)t1150) + 8));
                                                            uint64_t t1152 = (uint64_t)t1151;
                                                            void * t1153 = gm_f_fat_pnqciib(t1149, t1152);
                                                            uint64_t t1154 = gm_f_ld1_adb1ani(t1153);
                                                            GM_ST(uint64_t, (((uint8_t *)t1146) + (uintptr_t)t1148 * 8), t1154);
                                                            goto gm_lb9;
                                                        }
gm_lb65:;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t1155 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1156 = (uint8_t)(t1155 == ((uint8_t)58ULL));
                                                            if (!t1156) {
                                                                goto gm_lb66;
                                                            }
                                                            void * t1157 = F.l6;
                                                            void * t1158 = F.l12;
                                                            uint32_t t1159 = GM_LD(uint32_t, (((uint8_t *)t1158) + 4));
                                                            void * t1160 = F.l6;
                                                            void * t1161 = F.l12;
                                                            uint32_t t1162 = GM_LD(uint32_t, (((uint8_t *)t1161) + 8));
                                                            uint64_t t1163 = (uint64_t)t1162;
                                                            void * t1164 = gm_f_fat_pnqciib(t1160, t1163);
                                                            uint64_t t1165 = gm_f_ld2_gce8h7a(t1164);
                                                            GM_ST(uint64_t, (((uint8_t *)t1157) + (uintptr_t)t1159 * 8), t1165);
                                                            goto gm_lb9;
                                                        }
gm_lb66:;
                                                        {
                                                            uint8_t t1166 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1167 = (uint8_t)(t1166 == ((uint8_t)59ULL));
                                                            if (!t1167) {
                                                                goto gm_lb67;
                                                            }
                                                            void * t1168 = F.l6;
                                                            void * t1169 = F.l12;
                                                            uint32_t t1170 = GM_LD(uint32_t, (((uint8_t *)t1169) + 4));
                                                            void * t1171 = F.l6;
                                                            void * t1172 = F.l12;
                                                            uint32_t t1173 = GM_LD(uint32_t, (((uint8_t *)t1172) + 8));
                                                            uint64_t t1174 = (uint64_t)t1173;
                                                            void * t1175 = gm_f_fat_pnqciib(t1171, t1174);
                                                            uint64_t t1176 = gm_f_ld4_lj8nmpt(t1175);
                                                            GM_ST(uint64_t, (((uint8_t *)t1168) + (uintptr_t)t1170 * 8), t1176);
                                                            goto gm_lb9;
                                                        }
gm_lb67:;
                                                        {
                                                            uint8_t t1177 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1178 = (uint8_t)(t1177 == ((uint8_t)60ULL));
                                                            if (!t1178) {
                                                                goto gm_lb68;
                                                            }
                                                            void * t1179 = F.l6;
                                                            void * t1180 = F.l12;
                                                            uint32_t t1181 = GM_LD(uint32_t, (((uint8_t *)t1180) + 4));
                                                            void * t1182 = F.l6;
                                                            void * t1183 = F.l12;
                                                            uint32_t t1184 = GM_LD(uint32_t, (((uint8_t *)t1183) + 8));
                                                            uint64_t t1185 = (uint64_t)t1184;
                                                            void * t1186 = gm_f_fat_pnqciib(t1182, t1185);
                                                            uint64_t t1187 = gm_f_ld8_ecs41ho(t1186);
                                                            GM_ST(uint64_t, (((uint8_t *)t1179) + (uintptr_t)t1181 * 8), t1187);
                                                            goto gm_lb9;
                                                        }
gm_lb68:;
                                                        {
                                                            uint8_t t1188 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1189 = (uint8_t)(t1188 == ((uint8_t)61ULL));
                                                            if (!t1189) {
                                                                goto gm_lb69;
                                                            }
                                                            void * t1190 = F.l6;
                                                            void * t1191 = F.l12;
                                                            uint32_t t1192 = GM_LD(uint32_t, (((uint8_t *)t1191) + 4));
                                                            uint64_t t1193 = (uint64_t)t1192;
                                                            void * t1194 = gm_f_fat_pnqciib(t1190, t1193);
                                                            void * t1195 = F.l6;
                                                            void * t1196 = F.l12;
                                                            uint32_t t1197 = GM_LD(uint32_t, (((uint8_t *)t1196) + 8));
                                                            uint64_t t1198 = GM_LD(uint64_t, (((uint8_t *)t1195) + (uintptr_t)t1197 * 8));
                                                            gm_f_st1_aqrj474(t1194, t1198);
                                                            goto gm_lb9;
                                                        }
gm_lb69:;
                                                        {
                                                            uint8_t t1199 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1200 = (uint8_t)(t1199 == ((uint8_t)62ULL));
                                                            if (!t1200) {
                                                                goto gm_lb70;
                                                            }
                                                            void * t1201 = F.l6;
                                                            void * t1202 = F.l12;
                                                            uint32_t t1203 = GM_LD(uint32_t, (((uint8_t *)t1202) + 4));
                                                            uint64_t t1204 = (uint64_t)t1203;
                                                            void * t1205 = gm_f_fat_pnqciib(t1201, t1204);
                                                            void * t1206 = F.l6;
                                                            void * t1207 = F.l12;
                                                            uint32_t t1208 = GM_LD(uint32_t, (((uint8_t *)t1207) + 8));
                                                            uint64_t t1209 = GM_LD(uint64_t, (((uint8_t *)t1206) + (uintptr_t)t1208 * 8));
                                                            gm_f_st2_lkdmkcq(t1205, t1209);
                                                            goto gm_lb9;
                                                        }
gm_lb70:;
                                                        {
                                                            uint8_t t1210 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1211 = (uint8_t)(t1210 == ((uint8_t)63ULL));
                                                            if (!t1211) {
                                                                goto gm_lb71;
                                                            }
                                                            void * t1212 = F.l6;
                                                            void * t1213 = F.l12;
                                                            uint32_t t1214 = GM_LD(uint32_t, (((uint8_t *)t1213) + 4));
                                                            uint64_t t1215 = (uint64_t)t1214;
                                                            void * t1216 = gm_f_fat_pnqciib(t1212, t1215);
                                                            void * t1217 = F.l6;
                                                            void * t1218 = F.l12;
                                                            uint32_t t1219 = GM_LD(uint32_t, (((uint8_t *)t1218) + 8));
                                                            uint64_t t1220 = GM_LD(uint64_t, (((uint8_t *)t1217) + (uintptr_t)t1219 * 8));
                                                            gm_f_st4_38u38jn(t1216, t1220);
                                                            goto gm_lb9;
                                                        }
gm_lb71:;
                                                        {
                                                            uint8_t t1221 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1222 = (uint8_t)(t1221 == ((uint8_t)64ULL));
                                                            if (!t1222) {
                                                                goto gm_lb72;
                                                            }
                                                            void * t1223 = F.l6;
                                                            void * t1224 = F.l12;
                                                            uint32_t t1225 = GM_LD(uint32_t, (((uint8_t *)t1224) + 4));
                                                            uint64_t t1226 = (uint64_t)t1225;
                                                            void * t1227 = gm_f_fat_pnqciib(t1223, t1226);
                                                            void * t1228 = F.l6;
                                                            void * t1229 = F.l12;
                                                            uint32_t t1230 = GM_LD(uint32_t, (((uint8_t *)t1229) + 8));
                                                            uint64_t t1231 = GM_LD(uint64_t, (((uint8_t *)t1228) + (uintptr_t)t1230 * 8));
                                                            gm_f_st8_6aops52(t1227, t1231);
                                                            goto gm_lb9;
                                                        }
gm_lb72:;
                                                        {
                                                            uint8_t t1232 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1233 = (uint8_t)(t1232 == ((uint8_t)65ULL));
                                                            if (!t1233) {
                                                                goto gm_lb73;
                                                            }
                                                            void * t1234 = F.l6;
                                                            void * t1235 = F.l12;
                                                            uint32_t t1236 = GM_LD(uint32_t, (((uint8_t *)t1235) + 4));
                                                            void * t1237 = F.l6;
                                                            void * t1238 = F.l12;
                                                            uint32_t t1239 = GM_LD(uint32_t, (((uint8_t *)t1238) + 8));
                                                            uint64_t t1240 = (uint64_t)t1239;
                                                            void * t1241 = F.l6;
                                                            void * t1242 = F.l12;
                                                            uint32_t t1243 = GM_LD(uint32_t, (((uint8_t *)t1242) + 12));
                                                            uint64_t t1244 = GM_LD(uint64_t, (((uint8_t *)t1241) + (uintptr_t)t1243 * 8));
                                                            uint64_t t1245 = gm_f_us_cuv01fp(t1244);
                                                            uint64_t r1246; bool o1247 = __builtin_add_overflow(t1240, t1245, &r1246);
                                                            if (o1247) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 409, 53);
                                                            uint64_t t1248 = r1246;
                                                            void * t1249 = gm_f_fat_pnqciib(t1237, t1248);
                                                            void * t1250 = F.l12;
                                                            uint8_t t1251 = GM_LD(uint8_t, (((uint8_t *)t1250) + 1));
                                                            uint64_t t1252 = gm_f_ldn_94iknnm(t1249, t1251);
                                                            GM_ST(uint64_t, (((uint8_t *)t1234) + (uintptr_t)t1236 * 8), t1252);
                                                            goto gm_lb9;
                                                        }
gm_lb73:;
                                                        {
                                                            uint8_t t1253 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1254 = (uint8_t)(t1253 == ((uint8_t)66ULL));
                                                            if (!t1254) {
                                                                goto gm_lb74;
                                                            }
                                                            void * t1255 = F.l6;
                                                            void * t1256 = F.l12;
                                                            uint32_t t1257 = GM_LD(uint32_t, (((uint8_t *)t1256) + 4));
                                                            uint64_t t1258 = (uint64_t)t1257;
                                                            void * t1259 = F.l6;
                                                            void * t1260 = F.l12;
                                                            uint32_t t1261 = GM_LD(uint32_t, (((uint8_t *)t1260) + 8));
                                                            uint64_t t1262 = GM_LD(uint64_t, (((uint8_t *)t1259) + (uintptr_t)t1261 * 8));
                                                            uint64_t t1263 = gm_f_us_cuv01fp(t1262);
                                                            uint64_t r1264; bool o1265 = __builtin_add_overflow(t1258, t1263, &r1264);
                                                            if (o1265) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 410, 42);
                                                            uint64_t t1266 = r1264;
                                                            void * t1267 = gm_f_fat_pnqciib(t1255, t1266);
                                                            void * t1268 = F.l12;
                                                            uint8_t t1269 = GM_LD(uint8_t, (((uint8_t *)t1268) + 1));
                                                            void * t1270 = F.l6;
                                                            void * t1271 = F.l12;
                                                            uint32_t t1272 = GM_LD(uint32_t, (((uint8_t *)t1271) + 12));
                                                            uint64_t t1273 = GM_LD(uint64_t, (((uint8_t *)t1270) + (uintptr_t)t1272 * 8));
                                                            gm_f_stn_cbrtno6(t1267, t1269, t1273);
                                                            goto gm_lb9;
                                                        }
gm_lb74:;
                                                        {
                                                            uint8_t t1274 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1275 = (uint8_t)(t1274 == ((uint8_t)67ULL));
                                                            if (!t1275) {
                                                                goto gm_lb75;
                                                            }
                                                            void * t1276 = F.l0;
                                                            void * t1277 = (void *)(((uint8_t *)t1276) + 112);
                                                            void * t1278 = F.l6;
                                                            void * t1279 = F.l12;
                                                            uint32_t t1280 = GM_LD(uint32_t, (((uint8_t *)t1279) + 8));
                                                            uint64_t t1281 = GM_LD(uint64_t, (((uint8_t *)t1278) + (uintptr_t)t1280 * 8));
                                                            void * t1282 = F.l12;
                                                            uint32_t t1283 = GM_LD(uint32_t, (((uint8_t *)t1282) + 12));
                                                            uint64_t t1284 = (uint64_t)t1283;
                                                            uint64_t t1285 = (uint64_t)((uint64_t)t1281 + (uint64_t)t1284);
                                                            void * t1286 = gm_f_view_qalkbv1(t1277, t1285, ((uint64_t)1ULL), ((uint8_t)0));
                                                            F.l94 = t1286;
                                                            uint8_t t1287 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l94)) != 0);
                                                            if (t1287) {
                                                                void * t1288 = GM_LD(void *, ((uint8_t *)&F.l94));
                                                                F.l17 = t1288;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1289 = F.l6;
                                                            void * t1290 = F.l12;
                                                            uint32_t t1291 = GM_LD(uint32_t, (((uint8_t *)t1290) + 4));
                                                            void * t1292 = F.l17;
                                                            uint64_t t1293 = gm_f_ld1_adb1ani(t1292);
                                                            GM_ST(uint64_t, (((uint8_t *)t1289) + (uintptr_t)t1291 * 8), t1293);
                                                            goto gm_lb9;
                                                        }
gm_lb75:;
                                                        {
                                                            uint8_t t1294 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1295 = (uint8_t)(t1294 == ((uint8_t)68ULL));
                                                            if (!t1295) {
                                                                goto gm_lb76;
                                                            }
                                                            void * t1296 = F.l0;
                                                            void * t1297 = F.l6;
                                                            void * t1298 = F.l12;
                                                            uint32_t t1299 = GM_LD(uint32_t, (((uint8_t *)t1298) + 8));
                                                            uint64_t t1300 = GM_LD(uint64_t, (((uint8_t *)t1297) + (uintptr_t)t1299 * 8));
                                                            void * t1301 = F.l12;
                                                            uint32_t t1302 = GM_LD(uint32_t, (((uint8_t *)t1301) + 12));
                                                            uint64_t t1303 = (uint64_t)t1302;
                                                            uint64_t t1304 = (uint64_t)((uint64_t)t1300 + (uint64_t)t1303);
                                                            void * t1305 = F.l12;
                                                            uint16_t t1306 = GM_LD(uint16_t, (((uint8_t *)t1305) + 2));
                                                            uint64_t t1307 = (uint64_t)t1306;
                                                            void * t1308 = gm_f_vm_view_fo2var1(t1296, t1304, ((uint64_t)2ULL), t1307, ((uint8_t)0));
                                                            F.l95 = t1308;
                                                            uint8_t t1309 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l95)) != 0);
                                                            if (t1309) {
                                                                void * t1310 = GM_LD(void *, ((uint8_t *)&F.l95));
                                                                F.l18 = t1310;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1311 = F.l6;
                                                            void * t1312 = F.l12;
                                                            uint32_t t1313 = GM_LD(uint32_t, (((uint8_t *)t1312) + 4));
                                                            void * t1314 = F.l18;
                                                            uint64_t t1315 = gm_f_ld2_gce8h7a(t1314);
                                                            GM_ST(uint64_t, (((uint8_t *)t1311) + (uintptr_t)t1313 * 8), t1315);
                                                            goto gm_lb9;
                                                        }
gm_lb76:;
                                                        {
                                                            uint8_t t1316 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1317 = (uint8_t)(t1316 == ((uint8_t)69ULL));
                                                            if (!t1317) {
                                                                goto gm_lb77;
                                                            }
                                                            void * t1318 = F.l0;
                                                            void * t1319 = F.l6;
                                                            void * t1320 = F.l12;
                                                            uint32_t t1321 = GM_LD(uint32_t, (((uint8_t *)t1320) + 8));
                                                            uint64_t t1322 = GM_LD(uint64_t, (((uint8_t *)t1319) + (uintptr_t)t1321 * 8));
                                                            void * t1323 = F.l12;
                                                            uint32_t t1324 = GM_LD(uint32_t, (((uint8_t *)t1323) + 12));
                                                            uint64_t t1325 = (uint64_t)t1324;
                                                            uint64_t t1326 = (uint64_t)((uint64_t)t1322 + (uint64_t)t1325);
                                                            void * t1327 = F.l12;
                                                            uint16_t t1328 = GM_LD(uint16_t, (((uint8_t *)t1327) + 2));
                                                            uint64_t t1329 = (uint64_t)t1328;
                                                            void * t1330 = gm_f_vm_view_fo2var1(t1318, t1326, ((uint64_t)4ULL), t1329, ((uint8_t)0));
                                                            F.l96 = t1330;
                                                            uint8_t t1331 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l96)) != 0);
                                                            if (t1331) {
                                                                void * t1332 = GM_LD(void *, ((uint8_t *)&F.l96));
                                                                F.l19 = t1332;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1333 = F.l6;
                                                            void * t1334 = F.l12;
                                                            uint32_t t1335 = GM_LD(uint32_t, (((uint8_t *)t1334) + 4));
                                                            void * t1336 = F.l19;
                                                            uint64_t t1337 = gm_f_ld4_lj8nmpt(t1336);
                                                            GM_ST(uint64_t, (((uint8_t *)t1333) + (uintptr_t)t1335 * 8), t1337);
                                                            goto gm_lb9;
                                                        }
gm_lb77:;
                                                        {
                                                            uint8_t t1338 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1339 = (uint8_t)(t1338 == ((uint8_t)70ULL));
                                                            if (!t1339) {
                                                                goto gm_lb78;
                                                            }
                                                            void * t1340 = F.l0;
                                                            void * t1341 = F.l6;
                                                            void * t1342 = F.l12;
                                                            uint32_t t1343 = GM_LD(uint32_t, (((uint8_t *)t1342) + 8));
                                                            uint64_t t1344 = GM_LD(uint64_t, (((uint8_t *)t1341) + (uintptr_t)t1343 * 8));
                                                            void * t1345 = F.l12;
                                                            uint32_t t1346 = GM_LD(uint32_t, (((uint8_t *)t1345) + 12));
                                                            uint64_t t1347 = (uint64_t)t1346;
                                                            uint64_t t1348 = (uint64_t)((uint64_t)t1344 + (uint64_t)t1347);
                                                            void * t1349 = F.l12;
                                                            uint16_t t1350 = GM_LD(uint16_t, (((uint8_t *)t1349) + 2));
                                                            uint64_t t1351 = (uint64_t)t1350;
                                                            void * t1352 = gm_f_vm_view_fo2var1(t1340, t1348, ((uint64_t)8ULL), t1351, ((uint8_t)0));
                                                            F.l97 = t1352;
                                                            uint8_t t1353 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l97)) != 0);
                                                            if (t1353) {
                                                                void * t1354 = GM_LD(void *, ((uint8_t *)&F.l97));
                                                                F.l20 = t1354;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1355 = F.l6;
                                                            void * t1356 = F.l12;
                                                            uint32_t t1357 = GM_LD(uint32_t, (((uint8_t *)t1356) + 4));
                                                            void * t1358 = F.l20;
                                                            uint64_t t1359 = gm_f_ld8_ecs41ho(t1358);
                                                            GM_ST(uint64_t, (((uint8_t *)t1355) + (uintptr_t)t1357 * 8), t1359);
                                                            goto gm_lb9;
                                                        }
gm_lb78:;
                                                        {
                                                            uint8_t t1360 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1361 = (uint8_t)(t1360 == ((uint8_t)71ULL));
                                                            if (!t1361) {
                                                                goto gm_lb79;
                                                            }
                                                            void * t1362 = F.l0;
                                                            void * t1363 = (void *)(((uint8_t *)t1362) + 112);
                                                            void * t1364 = F.l6;
                                                            void * t1365 = F.l12;
                                                            uint32_t t1366 = GM_LD(uint32_t, (((uint8_t *)t1365) + 4));
                                                            uint64_t t1367 = GM_LD(uint64_t, (((uint8_t *)t1364) + (uintptr_t)t1366 * 8));
                                                            void * t1368 = F.l12;
                                                            uint32_t t1369 = GM_LD(uint32_t, (((uint8_t *)t1368) + 12));
                                                            uint64_t t1370 = (uint64_t)t1369;
                                                            uint64_t t1371 = (uint64_t)((uint64_t)t1367 + (uint64_t)t1370);
                                                            void * t1372 = gm_f_view_qalkbv1(t1363, t1371, ((uint64_t)1ULL), ((uint8_t)1));
                                                            F.l98 = t1372;
                                                            uint8_t t1373 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l98)) != 0);
                                                            if (t1373) {
                                                                void * t1374 = GM_LD(void *, ((uint8_t *)&F.l98));
                                                                F.l21 = t1374;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1375 = F.l21;
                                                            void * t1376 = F.l6;
                                                            void * t1377 = F.l12;
                                                            uint32_t t1378 = GM_LD(uint32_t, (((uint8_t *)t1377) + 8));
                                                            uint64_t t1379 = GM_LD(uint64_t, (((uint8_t *)t1376) + (uintptr_t)t1378 * 8));
                                                            gm_f_st1_aqrj474(t1375, t1379);
                                                            goto gm_lb9;
                                                        }
gm_lb79:;
                                                        {
                                                            uint8_t t1380 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1381 = (uint8_t)(t1380 == ((uint8_t)72ULL));
                                                            if (!t1381) {
                                                                goto gm_lb80;
                                                            }
                                                            void * t1382 = F.l0;
                                                            void * t1383 = F.l6;
                                                            void * t1384 = F.l12;
                                                            uint32_t t1385 = GM_LD(uint32_t, (((uint8_t *)t1384) + 4));
                                                            uint64_t t1386 = GM_LD(uint64_t, (((uint8_t *)t1383) + (uintptr_t)t1385 * 8));
                                                            void * t1387 = F.l12;
                                                            uint32_t t1388 = GM_LD(uint32_t, (((uint8_t *)t1387) + 12));
                                                            uint64_t t1389 = (uint64_t)t1388;
                                                            uint64_t t1390 = (uint64_t)((uint64_t)t1386 + (uint64_t)t1389);
                                                            void * t1391 = F.l12;
                                                            uint16_t t1392 = GM_LD(uint16_t, (((uint8_t *)t1391) + 2));
                                                            uint64_t t1393 = (uint64_t)t1392;
                                                            void * t1394 = gm_f_vm_view_fo2var1(t1382, t1390, ((uint64_t)2ULL), t1393, ((uint8_t)1));
                                                            F.l99 = t1394;
                                                            uint8_t t1395 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l99)) != 0);
                                                            if (t1395) {
                                                                void * t1396 = GM_LD(void *, ((uint8_t *)&F.l99));
                                                                F.l22 = t1396;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1397 = F.l22;
                                                            void * t1398 = F.l6;
                                                            void * t1399 = F.l12;
                                                            uint32_t t1400 = GM_LD(uint32_t, (((uint8_t *)t1399) + 8));
                                                            uint64_t t1401 = GM_LD(uint64_t, (((uint8_t *)t1398) + (uintptr_t)t1400 * 8));
                                                            gm_f_st2_lkdmkcq(t1397, t1401);
                                                            goto gm_lb9;
                                                        }
gm_lb80:;
                                                        {
                                                            uint8_t t1402 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1403 = (uint8_t)(t1402 == ((uint8_t)73ULL));
                                                            if (!t1403) {
                                                                goto gm_lb81;
                                                            }
                                                            void * t1404 = F.l0;
                                                            void * t1405 = F.l6;
                                                            void * t1406 = F.l12;
                                                            uint32_t t1407 = GM_LD(uint32_t, (((uint8_t *)t1406) + 4));
                                                            uint64_t t1408 = GM_LD(uint64_t, (((uint8_t *)t1405) + (uintptr_t)t1407 * 8));
                                                            void * t1409 = F.l12;
                                                            uint32_t t1410 = GM_LD(uint32_t, (((uint8_t *)t1409) + 12));
                                                            uint64_t t1411 = (uint64_t)t1410;
                                                            uint64_t t1412 = (uint64_t)((uint64_t)t1408 + (uint64_t)t1411);
                                                            void * t1413 = F.l12;
                                                            uint16_t t1414 = GM_LD(uint16_t, (((uint8_t *)t1413) + 2));
                                                            uint64_t t1415 = (uint64_t)t1414;
                                                            void * t1416 = gm_f_vm_view_fo2var1(t1404, t1412, ((uint64_t)4ULL), t1415, ((uint8_t)1));
                                                            F.l100 = t1416;
                                                            uint8_t t1417 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l100)) != 0);
                                                            if (t1417) {
                                                                void * t1418 = GM_LD(void *, ((uint8_t *)&F.l100));
                                                                F.l23 = t1418;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1419 = F.l23;
                                                            void * t1420 = F.l6;
                                                            void * t1421 = F.l12;
                                                            uint32_t t1422 = GM_LD(uint32_t, (((uint8_t *)t1421) + 8));
                                                            uint64_t t1423 = GM_LD(uint64_t, (((uint8_t *)t1420) + (uintptr_t)t1422 * 8));
                                                            gm_f_st4_38u38jn(t1419, t1423);
                                                            goto gm_lb9;
                                                        }
gm_lb81:;
                                                        {
                                                            uint8_t t1424 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1425 = (uint8_t)(t1424 == ((uint8_t)74ULL));
                                                            if (!t1425) {
                                                                goto gm_lb82;
                                                            }
                                                            void * t1426 = F.l0;
                                                            void * t1427 = F.l6;
                                                            void * t1428 = F.l12;
                                                            uint32_t t1429 = GM_LD(uint32_t, (((uint8_t *)t1428) + 4));
                                                            uint64_t t1430 = GM_LD(uint64_t, (((uint8_t *)t1427) + (uintptr_t)t1429 * 8));
                                                            void * t1431 = F.l12;
                                                            uint32_t t1432 = GM_LD(uint32_t, (((uint8_t *)t1431) + 12));
                                                            uint64_t t1433 = (uint64_t)t1432;
                                                            uint64_t t1434 = (uint64_t)((uint64_t)t1430 + (uint64_t)t1433);
                                                            void * t1435 = F.l12;
                                                            uint16_t t1436 = GM_LD(uint16_t, (((uint8_t *)t1435) + 2));
                                                            uint64_t t1437 = (uint64_t)t1436;
                                                            void * t1438 = gm_f_vm_view_fo2var1(t1426, t1434, ((uint64_t)8ULL), t1437, ((uint8_t)1));
                                                            F.l101 = t1438;
                                                            uint8_t t1439 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l101)) != 0);
                                                            if (t1439) {
                                                                void * t1440 = GM_LD(void *, ((uint8_t *)&F.l101));
                                                                F.l24 = t1440;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1441 = F.l24;
                                                            void * t1442 = F.l6;
                                                            void * t1443 = F.l12;
                                                            uint32_t t1444 = GM_LD(uint32_t, (((uint8_t *)t1443) + 8));
                                                            uint64_t t1445 = GM_LD(uint64_t, (((uint8_t *)t1442) + (uintptr_t)t1444 * 8));
                                                            gm_f_st8_6aops52(t1441, t1445);
                                                            goto gm_lb9;
                                                        }
gm_lb82:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t1446 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t1447 = (uint8_t)(t1446 == ((uint8_t)75ULL));
                                                                    if (!t1447) {
                                                                        goto gm_lb85;
                                                                    }
                                                                    goto gm_lb84;
                                                                }
gm_lb85:;
                                                                {
                                                                    uint8_t t1448 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t1449 = (uint8_t)(t1448 == ((uint8_t)77ULL));
                                                                    if (!t1449) {
                                                                        goto gm_lb86;
                                                                    }
                                                                    goto gm_lb84;
                                                                }
gm_lb86:;
                                                                goto gm_lb83;
                                                            }
gm_lb84:;
                                                            void * t1450 = F.l6;
                                                            void * t1451 = F.l12;
                                                            uint32_t t1452 = GM_LD(uint32_t, (((uint8_t *)t1451) + 12));
                                                            uint64_t t1453 = GM_LD(uint64_t, (((uint8_t *)t1450) + (uintptr_t)t1452 * 8));
                                                            F.l25 = t1453;
                                                            {
                                                                {
                                                                    void * t1454 = F.l12;
                                                                    gm_t9qkh0rsooc8d t1455 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t1454));
                                                                    uint8_t t1456 = GM_LD(uint8_t, (((uint8_t *)&t1455) + 0));
                                                                    uint8_t t1457 = (uint8_t)((t1456 == ((uint8_t)75ULL)));
                                                                    if (!t1457) {
                                                                        goto gm_lb88;
                                                                    }
                                                                    uint64_t t1458 = F.l25;
                                                                    void * t1459 = F.l6;
                                                                    void * t1460 = F.l12;
                                                                    uint32_t t1461 = GM_LD(uint32_t, (((uint8_t *)t1460) + 8));
                                                                    uint64_t t1462 = (uint64_t)t1461;
                                                                    uint64_t r1463; bool o1464 = __builtin_add_overflow(t1462, ((uint64_t)1ULL), &r1463);
                                                                    if (o1464) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 445, 55);
                                                                    uint64_t t1465 = r1463;
                                                                    uint64_t t1466 = GM_LD(uint64_t, (((uint8_t *)t1459) + (uintptr_t)t1465 * 8));
                                                                    uint8_t t1467 = (t1458 >= t1466);
                                                                    if (!t1467) {
                                                                        goto gm_lb88;
                                                                    }
                                                                    goto gm_lb6;
                                                                }
gm_lb88:;
                                                            }
gm_lb87:;
                                                            void * t1468 = F.l0;
                                                            void * t1469 = F.l6;
                                                            void * t1470 = F.l12;
                                                            uint32_t t1471 = GM_LD(uint32_t, (((uint8_t *)t1470) + 8));
                                                            uint64_t t1472 = GM_LD(uint64_t, (((uint8_t *)t1469) + (uintptr_t)t1471 * 8));
                                                            uint64_t t1473 = F.l25;
                                                            void * t1474 = F.l12;
                                                            uint16_t t1475 = GM_LD(uint16_t, (((uint8_t *)t1474) + 2));
                                                            uint64_t t1476 = (uint64_t)t1475;
                                                            uint64_t t1477 = (uint64_t)((uint64_t)t1473 * (uint64_t)t1476);
                                                            uint64_t t1478 = (uint64_t)((uint64_t)t1472 + (uint64_t)t1477);
                                                            void * t1479 = F.l12;
                                                            uint8_t t1480 = GM_LD(uint8_t, (((uint8_t *)t1479) + 1));
                                                            uint64_t t1481 = (uint64_t)t1480;
                                                            void * t1482 = F.l12;
                                                            uint8_t t1483 = GM_LD(uint8_t, (((uint8_t *)t1482) + 1));
                                                            uint64_t t1484 = (uint64_t)t1483;
                                                            void * t1485 = gm_f_vm_view_fo2var1(t1468, t1478, t1481, t1484, ((uint8_t)0));
                                                            F.l102 = t1485;
                                                            uint8_t t1486 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l102)) != 0);
                                                            if (t1486) {
                                                                void * t1487 = GM_LD(void *, ((uint8_t *)&F.l102));
                                                                F.l26 = t1487;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1488 = F.l6;
                                                            void * t1489 = F.l12;
                                                            uint32_t t1490 = GM_LD(uint32_t, (((uint8_t *)t1489) + 4));
                                                            void * t1491 = F.l26;
                                                            void * t1492 = F.l12;
                                                            uint8_t t1493 = GM_LD(uint8_t, (((uint8_t *)t1492) + 1));
                                                            uint64_t t1494 = gm_f_ldn_94iknnm(t1491, t1493);
                                                            GM_ST(uint64_t, (((uint8_t *)t1488) + (uintptr_t)t1490 * 8), t1494);
                                                            goto gm_lb9;
                                                        }
gm_lb83:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t1495 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t1496 = (uint8_t)(t1495 == ((uint8_t)76ULL));
                                                                    if (!t1496) {
                                                                        goto gm_lb91;
                                                                    }
                                                                    goto gm_lb90;
                                                                }
gm_lb91:;
                                                                {
                                                                    uint8_t t1497 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t1498 = (uint8_t)(t1497 == ((uint8_t)78ULL));
                                                                    if (!t1498) {
                                                                        goto gm_lb92;
                                                                    }
                                                                    goto gm_lb90;
                                                                }
gm_lb92:;
                                                                goto gm_lb89;
                                                            }
gm_lb90:;
                                                            void * t1499 = F.l6;
                                                            void * t1500 = F.l12;
                                                            uint32_t t1501 = GM_LD(uint32_t, (((uint8_t *)t1500) + 12));
                                                            uint64_t t1502 = GM_LD(uint64_t, (((uint8_t *)t1499) + (uintptr_t)t1501 * 8));
                                                            F.l27 = t1502;
                                                            {
                                                                {
                                                                    void * t1503 = F.l12;
                                                                    gm_t9qkh0rsooc8d t1504 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t1503));
                                                                    uint8_t t1505 = GM_LD(uint8_t, (((uint8_t *)&t1504) + 0));
                                                                    uint8_t t1506 = (uint8_t)((t1505 == ((uint8_t)76ULL)));
                                                                    if (!t1506) {
                                                                        goto gm_lb94;
                                                                    }
                                                                    uint64_t t1507 = F.l27;
                                                                    void * t1508 = F.l6;
                                                                    void * t1509 = F.l12;
                                                                    uint32_t t1510 = GM_LD(uint32_t, (((uint8_t *)t1509) + 4));
                                                                    uint64_t t1511 = (uint64_t)t1510;
                                                                    uint64_t r1512; bool o1513 = __builtin_add_overflow(t1511, ((uint64_t)1ULL), &r1512);
                                                                    if (o1513) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 451, 55);
                                                                    uint64_t t1514 = r1512;
                                                                    uint64_t t1515 = GM_LD(uint64_t, (((uint8_t *)t1508) + (uintptr_t)t1514 * 8));
                                                                    uint8_t t1516 = (t1507 >= t1515);
                                                                    if (!t1516) {
                                                                        goto gm_lb94;
                                                                    }
                                                                    goto gm_lb6;
                                                                }
gm_lb94:;
                                                            }
gm_lb93:;
                                                            void * t1517 = F.l0;
                                                            void * t1518 = F.l6;
                                                            void * t1519 = F.l12;
                                                            uint32_t t1520 = GM_LD(uint32_t, (((uint8_t *)t1519) + 4));
                                                            uint64_t t1521 = GM_LD(uint64_t, (((uint8_t *)t1518) + (uintptr_t)t1520 * 8));
                                                            uint64_t t1522 = F.l27;
                                                            void * t1523 = F.l12;
                                                            uint16_t t1524 = GM_LD(uint16_t, (((uint8_t *)t1523) + 2));
                                                            uint64_t t1525 = (uint64_t)t1524;
                                                            uint64_t t1526 = (uint64_t)((uint64_t)t1522 * (uint64_t)t1525);
                                                            uint64_t t1527 = (uint64_t)((uint64_t)t1521 + (uint64_t)t1526);
                                                            void * t1528 = F.l12;
                                                            uint8_t t1529 = GM_LD(uint8_t, (((uint8_t *)t1528) + 1));
                                                            uint64_t t1530 = (uint64_t)t1529;
                                                            void * t1531 = F.l12;
                                                            uint8_t t1532 = GM_LD(uint8_t, (((uint8_t *)t1531) + 1));
                                                            uint64_t t1533 = (uint64_t)t1532;
                                                            void * t1534 = gm_f_vm_view_fo2var1(t1517, t1527, t1530, t1533, ((uint8_t)1));
                                                            F.l103 = t1534;
                                                            uint8_t t1535 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l103)) != 0);
                                                            if (t1535) {
                                                                void * t1536 = GM_LD(void *, ((uint8_t *)&F.l103));
                                                                F.l28 = t1536;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1537 = F.l28;
                                                            void * t1538 = F.l12;
                                                            uint8_t t1539 = GM_LD(uint8_t, (((uint8_t *)t1538) + 1));
                                                            void * t1540 = F.l6;
                                                            void * t1541 = F.l12;
                                                            uint32_t t1542 = GM_LD(uint32_t, (((uint8_t *)t1541) + 8));
                                                            uint64_t t1543 = GM_LD(uint64_t, (((uint8_t *)t1540) + (uintptr_t)t1542 * 8));
                                                            gm_f_stn_cbrtno6(t1537, t1539, t1543);
                                                            goto gm_lb9;
                                                        }
gm_lb89:;
                                                        {
                                                            uint8_t t1544 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1545 = (uint8_t)(t1544 == ((uint8_t)79ULL));
                                                            if (!t1545) {
                                                                goto gm_lb95;
                                                            }
                                                            void * t1546 = F.l6;
                                                            void * t1547 = F.l12;
                                                            uint32_t t1548 = GM_LD(uint32_t, (((uint8_t *)t1547) + 4));
                                                            void * t1549 = F.l6;
                                                            void * t1550 = F.l12;
                                                            uint32_t t1551 = GM_LD(uint32_t, (((uint8_t *)t1550) + 4));
                                                            uint64_t t1552 = GM_LD(uint64_t, (((uint8_t *)t1549) + (uintptr_t)t1551 * 8));
                                                            void * t1553 = F.l6;
                                                            void * t1554 = F.l12;
                                                            uint32_t t1555 = GM_LD(uint32_t, (((uint8_t *)t1554) + 8));
                                                            uint64_t t1556 = GM_LD(uint64_t, (((uint8_t *)t1553) + (uintptr_t)t1555 * 8));
                                                            void * t1557 = F.l12;
                                                            uint32_t t1558 = GM_LD(uint32_t, (((uint8_t *)t1557) + 12));
                                                            uint64_t t1559 = (uint64_t)t1558;
                                                            uint64_t t1560 = (uint64_t)((uint64_t)t1556 * (uint64_t)t1559);
                                                            uint64_t t1561 = (uint64_t)((uint64_t)t1552 + (uint64_t)t1560);
                                                            GM_ST(uint64_t, (((uint8_t *)t1546) + (uintptr_t)t1548 * 8), t1561);
                                                            goto gm_lb9;
                                                        }
gm_lb95:;
                                                        {
                                                            uint8_t t1562 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1563 = (uint8_t)(t1562 == ((uint8_t)80ULL));
                                                            if (!t1563) {
                                                                goto gm_lb96;
                                                            }
                                                            void * t1564 = F.l6;
                                                            void * t1565 = F.l12;
                                                            uint32_t t1566 = GM_LD(uint32_t, (((uint8_t *)t1565) + 12));
                                                            uint64_t t1567 = GM_LD(uint64_t, (((uint8_t *)t1564) + (uintptr_t)t1566 * 8));
                                                            F.l29 = t1567;
                                                            uint64_t t1568 = F.l29;
                                                            void * t1569 = F.l12;
                                                            uint16_t t1570 = GM_LD(uint16_t, (((uint8_t *)t1569) + 2));
                                                            uint64_t t1571 = (uint64_t)t1570;
                                                            uint8_t t1572 = (t1568 >= t1571);
                                                            if (t1572) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1573 = F.l6;
                                                            void * t1574 = F.l12;
                                                            uint32_t t1575 = GM_LD(uint32_t, (((uint8_t *)t1574) + 4));
                                                            void * t1576 = F.l6;
                                                            void * t1577 = F.l12;
                                                            uint32_t t1578 = GM_LD(uint32_t, (((uint8_t *)t1577) + 8));
                                                            uint64_t t1579 = GM_LD(uint64_t, (((uint8_t *)t1576) + (uintptr_t)t1578 * 8));
                                                            uint64_t t1580 = F.l29;
                                                            unsigned __int128 n1581 = (unsigned __int128)t1580;
                                                            if (n1581 >= 64) gm_trap_shift((uint64_t)n1581, "u64", gm_srcgc0h5so8ul3j, 459, 33);
                                                            uint64_t t1582 = (uint64_t)(t1579 >> (int)n1581);
                                                            GM_ST(uint64_t, (((uint8_t *)t1573) + (uintptr_t)t1575 * 8), t1582);
                                                            goto gm_lb9;
                                                        }
gm_lb96:;
                                                        {
                                                            uint8_t t1583 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1584 = (uint8_t)(t1583 == ((uint8_t)81ULL));
                                                            if (!t1584) {
                                                                goto gm_lb97;
                                                            }
                                                            void * t1585 = F.l6;
                                                            void * t1586 = F.l12;
                                                            uint32_t t1587 = GM_LD(uint32_t, (((uint8_t *)t1586) + 12));
                                                            uint64_t t1588 = GM_LD(uint64_t, (((uint8_t *)t1585) + (uintptr_t)t1587 * 8));
                                                            F.l30 = t1588;
                                                            uint64_t t1589 = F.l30;
                                                            void * t1590 = F.l12;
                                                            uint16_t t1591 = GM_LD(uint16_t, (((uint8_t *)t1590) + 2));
                                                            uint64_t t1592 = (uint64_t)t1591;
                                                            uint8_t t1593 = (t1589 >= t1592);
                                                            if (t1593) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1594 = F.l6;
                                                            void * t1595 = F.l12;
                                                            uint32_t t1596 = GM_LD(uint32_t, (((uint8_t *)t1595) + 4));
                                                            void * t1597 = F.l6;
                                                            void * t1598 = F.l12;
                                                            uint32_t t1599 = GM_LD(uint32_t, (((uint8_t *)t1598) + 8));
                                                            uint64_t t1600 = GM_LD(uint64_t, (((uint8_t *)t1597) + (uintptr_t)t1599 * 8));
                                                            void * t1601 = F.l12;
                                                            uint16_t t1602 = GM_LD(uint16_t, (((uint8_t *)t1601) + 2));
                                                            uint32_t t1603 = (uint32_t)t1602;
                                                            int64_t t1604 = gm_f_sext_g6f00aa(t1600, t1603);
                                                            uint64_t t1605 = F.l30;
                                                            uint32_t t1606 = (uint32_t)t1605;
                                                            unsigned __int128 n1607 = (unsigned __int128)t1606;
                                                            if (n1607 >= 64) gm_trap_shift((uint64_t)n1607, "i64", gm_srcgc0h5so8ul3j, 464, 34);
                                                            int64_t t1608 = (int64_t)(t1604 >> (int)n1607);
                                                            uint64_t t1609;
                                                            memset(&t1609, 0, sizeof t1609); memcpy(&t1609, ((uint8_t *)&t1608), sizeof t1609 < 8 ? sizeof t1609 : 8);
                                                            void * t1610 = F.l12;
                                                            uint16_t t1611 = GM_LD(uint16_t, (((uint8_t *)t1610) + 2));
                                                            uint32_t t1612 = (uint32_t)t1611;
                                                            uint64_t t1613 = gm_f_mask64_vvoc1f6(t1612);
                                                            uint64_t t1614 = (uint64_t)(t1609 & t1613);
                                                            GM_ST(uint64_t, (((uint8_t *)t1594) + (uintptr_t)t1596 * 8), t1614);
                                                            goto gm_lb9;
                                                        }
gm_lb97:;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t1615 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1616 = (uint8_t)(t1615 == ((uint8_t)82ULL));
                                                            if (!t1616) {
                                                                goto gm_lb98;
                                                            }
                                                            void * t1617 = F.l6;
                                                            void * t1618 = F.l12;
                                                            uint32_t t1619 = GM_LD(uint32_t, (((uint8_t *)t1618) + 12));
                                                            uint64_t t1620 = GM_LD(uint64_t, (((uint8_t *)t1617) + (uintptr_t)t1619 * 8));
                                                            F.l31 = t1620;
                                                            uint64_t t1621 = F.l31;
                                                            void * t1622 = F.l12;
                                                            uint16_t t1623 = GM_LD(uint16_t, (((uint8_t *)t1622) + 2));
                                                            uint64_t t1624 = (uint64_t)t1623;
                                                            uint8_t t1625 = (t1621 >= t1624);
                                                            if (t1625) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1626 = F.l6;
                                                            void * t1627 = F.l12;
                                                            uint32_t t1628 = GM_LD(uint32_t, (((uint8_t *)t1627) + 4));
                                                            void * t1629 = F.l6;
                                                            void * t1630 = F.l12;
                                                            uint32_t t1631 = GM_LD(uint32_t, (((uint8_t *)t1630) + 8));
                                                            uint64_t t1632 = GM_LD(uint64_t, (((uint8_t *)t1629) + (uintptr_t)t1631 * 8));
                                                            uint64_t t1633 = F.l31;
                                                            unsigned __int128 n1634 = (unsigned __int128)t1633;
                                                            if (n1634 >= 64) gm_trap_shift((uint64_t)n1634, "u64", gm_srcgc0h5so8ul3j, 469, 34);
                                                            uint64_t t1635 = (uint64_t)((uint64_t)t1632 << (int)n1634);
                                                            void * t1636 = F.l12;
                                                            uint16_t t1637 = GM_LD(uint16_t, (((uint8_t *)t1636) + 2));
                                                            uint32_t t1638 = (uint32_t)t1637;
                                                            uint64_t t1639 = gm_f_mask64_vvoc1f6(t1638);
                                                            uint64_t t1640 = (uint64_t)(t1635 & t1639);
                                                            GM_ST(uint64_t, (((uint8_t *)t1626) + (uintptr_t)t1628 * 8), t1640);
                                                            goto gm_lb9;
                                                        }
gm_lb98:;
                                                        {
                                                            uint8_t t1641 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1642 = (uint8_t)(t1641 == ((uint8_t)83ULL));
                                                            if (!t1642) {
                                                                goto gm_lb99;
                                                            }
                                                            void * t1643 = F.l6;
                                                            void * t1644 = F.l12;
                                                            uint32_t t1645 = GM_LD(uint32_t, (((uint8_t *)t1644) + 12));
                                                            uint64_t t1646 = GM_LD(uint64_t, (((uint8_t *)t1643) + (uintptr_t)t1645 * 8));
                                                            F.l32 = t1646;
                                                            uint64_t t1647 = F.l32;
                                                            void * t1648 = F.l12;
                                                            uint16_t t1649 = GM_LD(uint16_t, (((uint8_t *)t1648) + 2));
                                                            uint64_t t1650 = (uint64_t)t1649;
                                                            uint8_t t1651 = (t1647 >= t1650);
                                                            if (t1651) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1652 = F.l6;
                                                            void * t1653 = F.l12;
                                                            uint32_t t1654 = GM_LD(uint32_t, (((uint8_t *)t1653) + 8));
                                                            uint64_t t1655 = GM_LD(uint64_t, (((uint8_t *)t1652) + (uintptr_t)t1654 * 8));
                                                            F.l33 = t1655;
                                                            uint64_t t1656 = F.l33;
                                                            uint64_t t1657 = F.l32;
                                                            unsigned __int128 n1658 = (unsigned __int128)t1657;
                                                            if (n1658 >= 64) gm_trap_shift((uint64_t)n1658, "u64", gm_srcgc0h5so8ul3j, 475, 29);
                                                            uint64_t t1659 = (uint64_t)((uint64_t)t1656 << (int)n1658);
                                                            void * t1660 = F.l12;
                                                            uint16_t t1661 = GM_LD(uint16_t, (((uint8_t *)t1660) + 2));
                                                            uint32_t t1662 = (uint32_t)t1661;
                                                            uint64_t t1663 = gm_f_mask64_vvoc1f6(t1662);
                                                            uint64_t t1664 = (uint64_t)(t1659 & t1663);
                                                            F.l34 = t1664;
                                                            uint64_t t1665 = F.l34;
                                                            uint64_t t1666 = F.l32;
                                                            unsigned __int128 n1667 = (unsigned __int128)t1666;
                                                            if (n1667 >= 64) gm_trap_shift((uint64_t)n1667, "u64", gm_srcgc0h5so8ul3j, 476, 25);
                                                            uint64_t t1668 = (uint64_t)(t1665 >> (int)n1667);
                                                            uint64_t t1669 = F.l33;
                                                            uint8_t t1670 = (!(t1668 == t1669));
                                                            if (t1670) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1671 = F.l6;
                                                            void * t1672 = F.l12;
                                                            uint32_t t1673 = GM_LD(uint32_t, (((uint8_t *)t1672) + 4));
                                                            uint64_t t1674 = F.l34;
                                                            GM_ST(uint64_t, (((uint8_t *)t1671) + (uintptr_t)t1673 * 8), t1674);
                                                            goto gm_lb9;
                                                        }
gm_lb99:;
                                                        {
                                                            uint8_t t1675 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1676 = (uint8_t)(t1675 == ((uint8_t)84ULL));
                                                            if (!t1676) {
                                                                goto gm_lb100;
                                                            }
                                                            void * t1677 = F.l6;
                                                            void * t1678 = F.l12;
                                                            uint32_t t1679 = GM_LD(uint32_t, (((uint8_t *)t1678) + 12));
                                                            uint64_t t1680 = GM_LD(uint64_t, (((uint8_t *)t1677) + (uintptr_t)t1679 * 8));
                                                            F.l35 = t1680;
                                                            uint64_t t1681 = F.l35;
                                                            uint8_t t1682 = ((t1681 == ((uint64_t)0ULL)));
                                                            if (t1682) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1683 = F.l6;
                                                            void * t1684 = F.l12;
                                                            uint32_t t1685 = GM_LD(uint32_t, (((uint8_t *)t1684) + 4));
                                                            void * t1686 = F.l6;
                                                            void * t1687 = F.l12;
                                                            uint32_t t1688 = GM_LD(uint32_t, (((uint8_t *)t1687) + 8));
                                                            uint64_t t1689 = GM_LD(uint64_t, (((uint8_t *)t1686) + (uintptr_t)t1688 * 8));
                                                            uint64_t t1690 = F.l35;
                                                            if (t1690 == 0) gm_trap("division by zero", gm_srcgc0h5so8ul3j, 482, 33);
                                                            uint64_t t1691 = (uint64_t)(t1689 / t1690);
                                                            GM_ST(uint64_t, (((uint8_t *)t1683) + (uintptr_t)t1685 * 8), t1691);
                                                            goto gm_lb9;
                                                        }
gm_lb100:;
                                                        {
                                                            uint8_t t1692 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1693 = (uint8_t)(t1692 == ((uint8_t)85ULL));
                                                            if (!t1693) {
                                                                goto gm_lb101;
                                                            }
                                                            void * t1694 = F.l6;
                                                            void * t1695 = F.l12;
                                                            uint32_t t1696 = GM_LD(uint32_t, (((uint8_t *)t1695) + 12));
                                                            uint64_t t1697 = GM_LD(uint64_t, (((uint8_t *)t1694) + (uintptr_t)t1696 * 8));
                                                            F.l36 = t1697;
                                                            uint64_t t1698 = F.l36;
                                                            uint8_t t1699 = ((t1698 == ((uint64_t)0ULL)));
                                                            if (t1699) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1700 = F.l6;
                                                            void * t1701 = F.l12;
                                                            uint32_t t1702 = GM_LD(uint32_t, (((uint8_t *)t1701) + 4));
                                                            void * t1703 = F.l6;
                                                            void * t1704 = F.l12;
                                                            uint32_t t1705 = GM_LD(uint32_t, (((uint8_t *)t1704) + 8));
                                                            uint64_t t1706 = GM_LD(uint64_t, (((uint8_t *)t1703) + (uintptr_t)t1705 * 8));
                                                            uint64_t t1707 = F.l36;
                                                            if (t1707 == 0) gm_trap("division by zero", gm_srcgc0h5so8ul3j, 487, 33);
                                                            uint64_t t1708 = (uint64_t)(t1706 % t1707);
                                                            GM_ST(uint64_t, (((uint8_t *)t1700) + (uintptr_t)t1702 * 8), t1708);
                                                            goto gm_lb9;
                                                        }
gm_lb101:;
                                                        {
                                                            uint8_t t1709 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1710 = (uint8_t)(t1709 == ((uint8_t)86ULL));
                                                            if (!t1710) {
                                                                goto gm_lb102;
                                                            }
                                                            void * t1711 = F.l6;
                                                            void * t1712 = F.l12;
                                                            uint32_t t1713 = GM_LD(uint32_t, (((uint8_t *)t1712) + 8));
                                                            uint64_t t1714 = GM_LD(uint64_t, (((uint8_t *)t1711) + (uintptr_t)t1713 * 8));
                                                            void * t1715 = F.l12;
                                                            uint16_t t1716 = GM_LD(uint16_t, (((uint8_t *)t1715) + 2));
                                                            uint32_t t1717 = (uint32_t)t1716;
                                                            int64_t t1718 = gm_f_sext_g6f00aa(t1714, t1717);
                                                            F.l37 = t1718;
                                                            void * t1719 = F.l6;
                                                            void * t1720 = F.l12;
                                                            uint32_t t1721 = GM_LD(uint32_t, (((uint8_t *)t1720) + 12));
                                                            uint64_t t1722 = GM_LD(uint64_t, (((uint8_t *)t1719) + (uintptr_t)t1721 * 8));
                                                            void * t1723 = F.l12;
                                                            uint16_t t1724 = GM_LD(uint16_t, (((uint8_t *)t1723) + 2));
                                                            uint32_t t1725 = (uint32_t)t1724;
                                                            int64_t t1726 = gm_f_sext_g6f00aa(t1722, t1725);
                                                            F.l38 = t1726;
                                                            int64_t t1727 = F.l38;
                                                            uint8_t t1728 = ((t1727 == ((int64_t)0LL)));
                                                            if (t1728) {
                                                                F.l104 = ((uint8_t)1);
                                                            } else {
                                                                int64_t t1729 = F.l38;
                                                                uint8_t t1730 = ((t1729 == ((int64_t)-1LL)));
                                                                if (t1730) {
                                                                    int64_t t1731 = F.l37;
                                                                    void * t1732 = F.l12;
                                                                    uint16_t t1733 = GM_LD(uint16_t, (((uint8_t *)t1732) + 2));
                                                                    uint32_t t1734 = (uint32_t)t1733;
                                                                    int64_t t1735 = gm_f_lo64_91giin8(t1734);
                                                                    uint8_t t1736 = ((t1731 == t1735));
                                                                    F.l105 = t1736;
                                                                } else {
                                                                    F.l105 = ((uint8_t)0);
                                                                }
                                                                uint8_t t1737 = F.l105;
                                                                F.l104 = t1737;
                                                            }
                                                            uint8_t t1738 = F.l104;
                                                            if (t1738) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1739 = F.l6;
                                                            void * t1740 = F.l12;
                                                            uint32_t t1741 = GM_LD(uint32_t, (((uint8_t *)t1740) + 4));
                                                            int64_t t1742 = F.l37;
                                                            int64_t t1743 = F.l38;
                                                            if (t1743 == 0) gm_trap("division by zero", gm_srcgc0h5so8ul3j, 493, 34);
                                                            if (t1742 == ((int64_t)(-9223372036854775807LL - 1)) && t1743 == (int64_t)-1) gm_trap("integer overflow in `/`", gm_srcgc0h5so8ul3j, 493, 34);
                                                            int64_t t1744 = (int64_t)(t1742 / t1743);
                                                            uint64_t t1745;
                                                            memset(&t1745, 0, sizeof t1745); memcpy(&t1745, ((uint8_t *)&t1744), sizeof t1745 < 8 ? sizeof t1745 : 8);
                                                            void * t1746 = F.l12;
                                                            uint16_t t1747 = GM_LD(uint16_t, (((uint8_t *)t1746) + 2));
                                                            uint32_t t1748 = (uint32_t)t1747;
                                                            uint64_t t1749 = gm_f_mask64_vvoc1f6(t1748);
                                                            uint64_t t1750 = (uint64_t)(t1745 & t1749);
                                                            GM_ST(uint64_t, (((uint8_t *)t1739) + (uintptr_t)t1741 * 8), t1750);
                                                            goto gm_lb9;
                                                        }
gm_lb102:;
                                                        {
                                                            uint8_t t1751 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1752 = (uint8_t)(t1751 == ((uint8_t)87ULL));
                                                            if (!t1752) {
                                                                goto gm_lb103;
                                                            }
                                                            void * t1753 = F.l6;
                                                            void * t1754 = F.l12;
                                                            uint32_t t1755 = GM_LD(uint32_t, (((uint8_t *)t1754) + 8));
                                                            uint64_t t1756 = GM_LD(uint64_t, (((uint8_t *)t1753) + (uintptr_t)t1755 * 8));
                                                            void * t1757 = F.l12;
                                                            uint16_t t1758 = GM_LD(uint16_t, (((uint8_t *)t1757) + 2));
                                                            uint32_t t1759 = (uint32_t)t1758;
                                                            int64_t t1760 = gm_f_sext_g6f00aa(t1756, t1759);
                                                            F.l39 = t1760;
                                                            void * t1761 = F.l6;
                                                            void * t1762 = F.l12;
                                                            uint32_t t1763 = GM_LD(uint32_t, (((uint8_t *)t1762) + 12));
                                                            uint64_t t1764 = GM_LD(uint64_t, (((uint8_t *)t1761) + (uintptr_t)t1763 * 8));
                                                            void * t1765 = F.l12;
                                                            uint16_t t1766 = GM_LD(uint16_t, (((uint8_t *)t1765) + 2));
                                                            uint32_t t1767 = (uint32_t)t1766;
                                                            int64_t t1768 = gm_f_sext_g6f00aa(t1764, t1767);
                                                            F.l40 = t1768;
                                                            int64_t t1769 = F.l40;
                                                            uint8_t t1770 = ((t1769 == ((int64_t)0LL)));
                                                            if (t1770) {
                                                                F.l106 = ((uint8_t)1);
                                                            } else {
                                                                int64_t t1771 = F.l40;
                                                                uint8_t t1772 = ((t1771 == ((int64_t)-1LL)));
                                                                if (t1772) {
                                                                    int64_t t1773 = F.l39;
                                                                    void * t1774 = F.l12;
                                                                    uint16_t t1775 = GM_LD(uint16_t, (((uint8_t *)t1774) + 2));
                                                                    uint32_t t1776 = (uint32_t)t1775;
                                                                    int64_t t1777 = gm_f_lo64_91giin8(t1776);
                                                                    uint8_t t1778 = ((t1773 == t1777));
                                                                    F.l107 = t1778;
                                                                } else {
                                                                    F.l107 = ((uint8_t)0);
                                                                }
                                                                uint8_t t1779 = F.l107;
                                                                F.l106 = t1779;
                                                            }
                                                            uint8_t t1780 = F.l106;
                                                            if (t1780) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1781 = F.l6;
                                                            void * t1782 = F.l12;
                                                            uint32_t t1783 = GM_LD(uint32_t, (((uint8_t *)t1782) + 4));
                                                            int64_t t1784 = F.l39;
                                                            int64_t t1785 = F.l40;
                                                            if (t1785 == 0) gm_trap("division by zero", gm_srcgc0h5so8ul3j, 499, 34);
                                                            if (t1784 == ((int64_t)(-9223372036854775807LL - 1)) && t1785 == (int64_t)-1) gm_trap("integer overflow in `%`", gm_srcgc0h5so8ul3j, 499, 34);
                                                            int64_t t1786 = (int64_t)(t1784 % t1785);
                                                            uint64_t t1787;
                                                            memset(&t1787, 0, sizeof t1787); memcpy(&t1787, ((uint8_t *)&t1786), sizeof t1787 < 8 ? sizeof t1787 : 8);
                                                            void * t1788 = F.l12;
                                                            uint16_t t1789 = GM_LD(uint16_t, (((uint8_t *)t1788) + 2));
                                                            uint32_t t1790 = (uint32_t)t1789;
                                                            uint64_t t1791 = gm_f_mask64_vvoc1f6(t1790);
                                                            uint64_t t1792 = (uint64_t)(t1787 & t1791);
                                                            GM_ST(uint64_t, (((uint8_t *)t1781) + (uintptr_t)t1783 * 8), t1792);
                                                            goto gm_lb9;
                                                        }
gm_lb103:;
                                                        {
                                                            uint8_t t1793 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1794 = (uint8_t)(t1793 == ((uint8_t)88ULL));
                                                            if (!t1794) {
                                                                goto gm_lb104;
                                                            }
                                                            void * t1795 = F.l6;
                                                            void * t1796 = F.l5;
                                                            void * t1797 = GM_LD(void *, (((uint8_t *)t1796) + 8));
                                                            uint32_t t1798 = GM_LD(uint32_t, (((uint8_t *)t1797) + 88));
                                                            uint64_t t1799 = GM_LD(uint64_t, (((uint8_t *)t1795) + (uintptr_t)t1798 * 8));
                                                            uint64_t t1800 = gm_f_us_cuv01fp(t1799);
                                                            void * t1801 = GM_INT_TO_PTR(t1800);
                                                            F.l108 = t1801;
                                                            uint8_t t1802 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l108)) != 0);
                                                            if (t1802) {
                                                                void * t1803 = GM_LD(void *, ((uint8_t *)&F.l108));
                                                                F.l41 = t1803;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1804 = F.l12;
                                                            uint32_t t1805 = GM_LD(uint32_t, (((uint8_t *)t1804) + 8));
                                                            uint64_t t1806 = (uint64_t)t1805;
                                                            F.l42 = t1806;
                                                            void * t1807 = F.l41;
                                                            void * t1808 = GM_LD(void *, (((uint8_t *)t1807) + 64));
                                                            uint64_t t1809 = F.l42;
                                                            uint64_t t1810 = GM_LD(uint64_t, (((uint8_t *)t1808) + (uintptr_t)t1809 * 8));
                                                            uint8_t t1811 = (!(t1810 == ((uint64_t)0ULL)));
                                                            if (t1811) {
                                                                F.l109 = ((uint8_t)1);
                                                            } else {
                                                                void * t1812 = F.l41;
                                                                void * t1813 = GM_LD(void *, (((uint8_t *)t1812) + 16));
                                                                void * t1814 = GM_LD(void *, (((uint8_t *)t1813) + 112));
                                                                uint64_t t1815 = F.l42;
                                                                uint8_t t1816 = GM_LD(uint8_t, (((uint8_t *)t1814) + (uintptr_t)t1815 * 1));
                                                                F.l109 = t1816;
                                                            }
                                                            uint8_t t1817 = F.l109;
                                                            if (t1817) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1818 = F.l6;
                                                            void * t1819 = F.l12;
                                                            uint32_t t1820 = GM_LD(uint32_t, (((uint8_t *)t1819) + 4));
                                                            void * t1821 = F.l41;
                                                            void * t1822 = GM_LD(void *, (((uint8_t *)t1821) + 48));
                                                            void * t1823 = F.l41;
                                                            void * t1824 = GM_LD(void *, (((uint8_t *)t1823) + 16));
                                                            void * t1825 = GM_LD(void *, (((uint8_t *)t1824) + 64));
                                                            uint64_t t1826 = F.l42;
                                                            uint64_t t1827 = GM_LD(uint64_t, (((uint8_t *)t1825) + (uintptr_t)t1826 * 8));
                                                            uint64_t t1828 = gm_f_us_cuv01fp(t1827);
                                                            void * t1829 = F.l12;
                                                            uint32_t t1830 = GM_LD(uint32_t, (((uint8_t *)t1829) + 12));
                                                            uint64_t t1831 = (uint64_t)t1830;
                                                            uint64_t r1832; bool o1833 = __builtin_add_overflow(t1828, t1831, &r1832);
                                                            if (o1833) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 505, 52);
                                                            uint64_t t1834 = r1832;
                                                            void * t1835 = (void *)(((uint8_t *)t1822) + (uintptr_t)t1834 * 1);
                                                            void * t1836 = t1835;
                                                            void * t1837 = F.l12;
                                                            uint8_t t1838 = GM_LD(uint8_t, (((uint8_t *)t1837) + 1));
                                                            uint64_t t1839 = gm_f_ldn_94iknnm(t1836, t1838);
                                                            GM_ST(uint64_t, (((uint8_t *)t1818) + (uintptr_t)t1820 * 8), t1839);
                                                            goto gm_lb9;
                                                        }
gm_lb104:;
                                                        {
                                                            uint8_t t1840 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1841 = (uint8_t)(t1840 == ((uint8_t)89ULL));
                                                            if (!t1841) {
                                                                goto gm_lb105;
                                                            }
                                                            void * t1842 = F.l6;
                                                            void * t1843 = F.l5;
                                                            void * t1844 = GM_LD(void *, (((uint8_t *)t1843) + 8));
                                                            uint32_t t1845 = GM_LD(uint32_t, (((uint8_t *)t1844) + 88));
                                                            uint64_t t1846 = GM_LD(uint64_t, (((uint8_t *)t1842) + (uintptr_t)t1845 * 8));
                                                            uint64_t t1847 = gm_f_us_cuv01fp(t1846);
                                                            void * t1848 = GM_INT_TO_PTR(t1847);
                                                            F.l110 = t1848;
                                                            uint8_t t1849 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l110)) != 0);
                                                            if (t1849) {
                                                                void * t1850 = GM_LD(void *, ((uint8_t *)&F.l110));
                                                                F.l43 = t1850;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1851 = F.l12;
                                                            uint32_t t1852 = GM_LD(uint32_t, (((uint8_t *)t1851) + 4));
                                                            uint64_t t1853 = (uint64_t)t1852;
                                                            F.l44 = t1853;
                                                            void * t1854 = F.l43;
                                                            void * t1855 = GM_LD(void *, (((uint8_t *)t1854) + 64));
                                                            uint64_t t1856 = F.l44;
                                                            uint64_t t1857 = GM_LD(uint64_t, (((uint8_t *)t1855) + (uintptr_t)t1856 * 8));
                                                            uint8_t t1858 = (!(t1857 == ((uint64_t)0ULL)));
                                                            if (t1858) {
                                                                F.l111 = ((uint8_t)1);
                                                            } else {
                                                                void * t1859 = F.l43;
                                                                void * t1860 = GM_LD(void *, (((uint8_t *)t1859) + 16));
                                                                void * t1861 = GM_LD(void *, (((uint8_t *)t1860) + 112));
                                                                uint64_t t1862 = F.l44;
                                                                uint8_t t1863 = GM_LD(uint8_t, (((uint8_t *)t1861) + (uintptr_t)t1862 * 1));
                                                                F.l111 = t1863;
                                                            }
                                                            uint8_t t1864 = F.l111;
                                                            if (t1864) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1865 = F.l43;
                                                            void * t1866 = GM_LD(void *, (((uint8_t *)t1865) + 48));
                                                            void * t1867 = F.l43;
                                                            void * t1868 = GM_LD(void *, (((uint8_t *)t1867) + 16));
                                                            void * t1869 = GM_LD(void *, (((uint8_t *)t1868) + 64));
                                                            uint64_t t1870 = F.l44;
                                                            uint64_t t1871 = GM_LD(uint64_t, (((uint8_t *)t1869) + (uintptr_t)t1870 * 8));
                                                            uint64_t t1872 = gm_f_us_cuv01fp(t1871);
                                                            void * t1873 = F.l12;
                                                            uint32_t t1874 = GM_LD(uint32_t, (((uint8_t *)t1873) + 12));
                                                            uint64_t t1875 = (uint64_t)t1874;
                                                            uint64_t r1876; bool o1877 = __builtin_add_overflow(t1872, t1875, &r1876);
                                                            if (o1877) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 511, 40);
                                                            uint64_t t1878 = r1876;
                                                            void * t1879 = (void *)(((uint8_t *)t1866) + (uintptr_t)t1878 * 1);
                                                            void * t1880 = t1879;
                                                            void * t1881 = F.l12;
                                                            uint8_t t1882 = GM_LD(uint8_t, (((uint8_t *)t1881) + 1));
                                                            void * t1883 = F.l6;
                                                            void * t1884 = F.l12;
                                                            uint32_t t1885 = GM_LD(uint32_t, (((uint8_t *)t1884) + 8));
                                                            uint64_t t1886 = GM_LD(uint64_t, (((uint8_t *)t1883) + (uintptr_t)t1885 * 8));
                                                            gm_f_stn_cbrtno6(t1880, t1882, t1886);
                                                            goto gm_lb9;
                                                        }
gm_lb105:;
                                                        {
                                                            uint8_t t1887 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1888 = (uint8_t)(t1887 == ((uint8_t)90ULL));
                                                            if (!t1888) {
                                                                goto gm_lb106;
                                                            }
                                                            void * t1889 = F.l6;
                                                            void * t1890 = F.l12;
                                                            uint32_t t1891 = GM_LD(uint32_t, (((uint8_t *)t1890) + 12));
                                                            uint64_t t1892 = GM_LD(uint64_t, (((uint8_t *)t1889) + (uintptr_t)t1891 * 8));
                                                            F.l45 = t1892;
                                                            uint64_t t1893 = F.l45;
                                                            uint8_t t1894 = ((t1893 == ((uint64_t)0ULL)));
                                                            if (t1894) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1895 = F.l6;
                                                            void * t1896 = F.l12;
                                                            uint32_t t1897 = GM_LD(uint32_t, (((uint8_t *)t1896) + 4));
                                                            uint64_t t1898 = F.l45;
                                                            GM_ST(uint64_t, (((uint8_t *)t1895) + (uintptr_t)t1897 * 8), t1898);
                                                            goto gm_lb9;
                                                        }
gm_lb106:;
                                                        {
                                                            uint8_t t1899 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1900 = (uint8_t)(t1899 == ((uint8_t)91ULL));
                                                            if (!t1900) {
                                                                goto gm_lb107;
                                                            }
                                                            void * t1901 = F.l6;
                                                            void * t1902 = F.l12;
                                                            uint32_t t1903 = GM_LD(uint32_t, (((uint8_t *)t1902) + 12));
                                                            uint32_t t1904 = (uint32_t)(t1903 & ((uint32_t)65535ULL));
                                                            uint64_t t1905 = GM_LD(uint64_t, (((uint8_t *)t1901) + (uintptr_t)t1904 * 8));
                                                            F.l46 = t1905;
                                                            void * t1906 = F.l6;
                                                            void * t1907 = F.l12;
                                                            uint32_t t1908 = GM_LD(uint32_t, (((uint8_t *)t1907) + 12));
                                                            unsigned __int128 n1909 = (unsigned __int128)((uint64_t)16ULL);
                                                            if (n1909 >= 32) gm_trap_shift((uint64_t)n1909, "u32", gm_srcgc0h5so8ul3j, 520, 32);
                                                            uint32_t t1910 = (uint32_t)(t1908 >> (int)n1909);
                                                            uint64_t t1911 = GM_LD(uint64_t, (((uint8_t *)t1906) + (uintptr_t)t1910 * 8));
                                                            F.l47 = t1911;
                                                            void * t1912 = F.l12;
                                                            uint8_t t1913 = GM_LD(uint8_t, (((uint8_t *)t1912) + 1));
                                                            uint8_t t1914 = (uint8_t)(t1913 & ((uint8_t)2ULL));
                                                            uint8_t t1915 = (!(t1914 == ((uint8_t)0ULL)));
                                                            if (t1915) {
                                                                uint64_t t1916 = F.l47;
                                                                uint64_t r1917; bool o1918 = __builtin_add_overflow(t1916, ((uint64_t)1ULL), &r1917);
                                                                uint64_t t1919 = o1918 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r1917;
                                                                F.l47 = t1919;
                                                            }
                                                            uint64_t t1920 = F.l46;
                                                            uint64_t t1921 = F.l47;
                                                            uint8_t t1922 = (t1920 > t1921);
                                                            if (t1922) {
                                                                F.l112 = ((uint8_t)1);
                                                            } else {
                                                                void * t1923 = F.l12;
                                                                uint8_t t1924 = GM_LD(uint8_t, (((uint8_t *)t1923) + 1));
                                                                uint8_t t1925 = (uint8_t)(t1924 & ((uint8_t)1ULL));
                                                                uint8_t t1926 = (!(t1925 == ((uint8_t)0ULL)));
                                                                if (t1926) {
                                                                    uint64_t t1927 = F.l47;
                                                                    void * t1928 = F.l6;
                                                                    void * t1929 = F.l12;
                                                                    uint32_t t1930 = GM_LD(uint32_t, (((uint8_t *)t1929) + 8));
                                                                    uint64_t t1931 = (uint64_t)t1930;
                                                                    uint64_t r1932; bool o1933 = __builtin_add_overflow(t1931, ((uint64_t)1ULL), &r1932);
                                                                    if (o1933) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 522, 67);
                                                                    uint64_t t1934 = r1932;
                                                                    uint64_t t1935 = GM_LD(uint64_t, (((uint8_t *)t1928) + (uintptr_t)t1934 * 8));
                                                                    uint8_t t1936 = (t1927 > t1935);
                                                                    F.l113 = t1936;
                                                                } else {
                                                                    F.l113 = ((uint8_t)0);
                                                                }
                                                                uint8_t t1937 = F.l113;
                                                                F.l112 = t1937;
                                                            }
                                                            uint8_t t1938 = F.l112;
                                                            if (t1938) {
                                                                goto gm_lb6;
                                                            }
                                                            void * t1939 = F.l0;
                                                            uint64_t t1940 = GM_LD(uint64_t, (((uint8_t *)t1939) + 104));
                                                            if (!((uint64_t)(t1940) <= 255ULL)) gm_trap("integer conversion out of range", gm_srcgc0h5so8ul3j, 523, 27);
                                                            uint8_t t1941 = (uint8_t)t1940;
                                                            F.l48 = t1941;
                                                            void * t1942 = F.l6;
                                                            void * t1943 = F.l12;
                                                            uint32_t t1944 = GM_LD(uint32_t, (((uint8_t *)t1943) + 4));
                                                            uint64_t t1945 = (uint64_t)t1944;
                                                            void * t1946 = gm_f_fat_pnqciib(t1942, t1945);
                                                            uint8_t t1947 = F.l48;
                                                            void * t1948 = F.l6;
                                                            void * t1949 = F.l12;
                                                            uint32_t t1950 = GM_LD(uint32_t, (((uint8_t *)t1949) + 8));
                                                            uint64_t t1951 = GM_LD(uint64_t, (((uint8_t *)t1948) + (uintptr_t)t1950 * 8));
                                                            uint64_t t1952 = F.l46;
                                                            void * t1953 = F.l12;
                                                            uint16_t t1954 = GM_LD(uint16_t, (((uint8_t *)t1953) + 2));
                                                            uint64_t t1955 = (uint64_t)t1954;
                                                            uint64_t t1956 = (uint64_t)((uint64_t)t1952 * (uint64_t)t1955);
                                                            uint64_t t1957 = (uint64_t)((uint64_t)t1951 + (uint64_t)t1956);
                                                            gm_f_stn_cbrtno6(t1946, t1947, t1957);
                                                            void * t1958 = F.l6;
                                                            void * t1959 = F.l12;
                                                            uint32_t t1960 = GM_LD(uint32_t, (((uint8_t *)t1959) + 4));
                                                            uint64_t t1961 = (uint64_t)t1960;
                                                            uint8_t t1962 = F.l48;
                                                            uint64_t t1963 = (uint64_t)t1962;
                                                            uint64_t r1964; bool o1965 = __builtin_add_overflow(t1961, t1963, &r1964);
                                                            if (o1965) gm_trap("integer overflow in `+`", gm_srcgc0h5so8ul3j, 525, 35);
                                                            uint64_t t1966 = r1964;
                                                            void * t1967 = gm_f_fat_pnqciib(t1958, t1966);
                                                            uint8_t t1968 = F.l48;
                                                            uint64_t t1969 = F.l47;
                                                            uint64_t t1970 = F.l46;
                                                            uint64_t x1973 = t1969;
                                                            uint64_t r1971 = (uint64_t)(x1973 - t1970); bool o1972 = r1971 > x1973;
                                                            if (o1972) gm_trap("integer overflow in `-`", gm_srcgc0h5so8ul3j, 525, 64);
                                                            uint64_t t1974 = r1971;
                                                            gm_f_stn_cbrtno6(t1967, t1968, t1974);
                                                            goto gm_lb9;
                                                        }
gm_lb107:;
                                                        {
                                                            uint8_t t1975 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1976 = (uint8_t)(t1975 == ((uint8_t)92ULL));
                                                            if (!t1976) {
                                                                goto gm_lb108;
                                                            }
                                                            void * t1977 = F.l6;
                                                            void * t1978 = F.l12;
                                                            uint32_t t1979 = GM_LD(uint32_t, (((uint8_t *)t1978) + 4));
                                                            uint64_t t1980 = GM_LD(uint64_t, (((uint8_t *)t1977) + (uintptr_t)t1979 * 8));
                                                            void * t1981 = F.l12;
                                                            uint32_t t1982 = GM_LD(uint32_t, (((uint8_t *)t1981) + 8));
                                                            uint64_t t1983 = (uint64_t)t1982;
                                                            uint64_t t1984 = (uint64_t)(t1980 & t1983);
                                                            uint8_t t1985 = (!(t1984 == ((uint64_t)0ULL)));
                                                            if (t1985) {
                                                                goto gm_lb6;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb108:;
                                                        {
                                                            uint8_t t1986 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1987 = (uint8_t)(t1986 == ((uint8_t)93ULL));
                                                            if (!t1987) {
                                                                goto gm_lb109;
                                                            }
                                                            void * t1988 = F.l6;
                                                            void * t1989 = F.l12;
                                                            uint32_t t1990 = GM_LD(uint32_t, (((uint8_t *)t1989) + 4));
                                                            uint64_t t1991 = GM_LD(uint64_t, (((uint8_t *)t1988) + (uintptr_t)t1990 * 8));
                                                            void * t1992 = F.l6;
                                                            void * t1993 = F.l12;
                                                            uint32_t t1994 = GM_LD(uint32_t, (((uint8_t *)t1993) + 8));
                                                            uint64_t t1995 = GM_LD(uint64_t, (((uint8_t *)t1992) + (uintptr_t)t1994 * 8));
                                                            uint8_t t1996 = (t1991 >= t1995);
                                                            if (t1996) {
                                                                goto gm_lb6;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb109:;
                                                        {
                                                            uint8_t t1997 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t1998 = (uint8_t)(t1997 == ((uint8_t)94ULL));
                                                            if (!t1998) {
                                                                goto gm_lb110;
                                                            }
                                                            void * t1999 = F.l6;
                                                            void * t2000 = F.l12;
                                                            uint32_t t2001 = GM_LD(uint32_t, (((uint8_t *)t2000) + 8));
                                                            uint64_t t2002 = GM_LD(uint64_t, (((uint8_t *)t1999) + (uintptr_t)t2001 * 8));
                                                            F.l49 = t2002;
                                                            void * t2003 = F.l12;
                                                            uint8_t t2004 = GM_LD(uint8_t, (((uint8_t *)t2003) + 1));
                                                            uint8_t t2005 = (uint8_t)(t2004 & ((uint8_t)2ULL));
                                                            uint8_t t2006 = (!(t2005 == ((uint8_t)0ULL)));
                                                            if (t2006) {
                                                                uint64_t t2007 = F.l49;
                                                                uint64_t r2008; bool o2009 = __builtin_add_overflow(t2007, ((uint64_t)1ULL), &r2008);
                                                                uint64_t t2010 = o2009 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r2008;
                                                                F.l49 = t2010;
                                                            }
                                                            void * t2011 = F.l6;
                                                            void * t2012 = F.l12;
                                                            uint32_t t2013 = GM_LD(uint32_t, (((uint8_t *)t2012) + 4));
                                                            uint64_t t2014 = GM_LD(uint64_t, (((uint8_t *)t2011) + (uintptr_t)t2013 * 8));
                                                            uint64_t t2015 = F.l49;
                                                            uint8_t t2016 = (t2014 > t2015);
                                                            if (t2016) {
                                                                F.l114 = ((uint8_t)1);
                                                            } else {
                                                                void * t2017 = F.l12;
                                                                uint8_t t2018 = GM_LD(uint8_t, (((uint8_t *)t2017) + 1));
                                                                uint8_t t2019 = (uint8_t)(t2018 & ((uint8_t)1ULL));
                                                                uint8_t t2020 = (!(t2019 == ((uint8_t)0ULL)));
                                                                if (t2020) {
                                                                    uint64_t t2021 = F.l49;
                                                                    void * t2022 = F.l6;
                                                                    void * t2023 = F.l12;
                                                                    uint32_t t2024 = GM_LD(uint32_t, (((uint8_t *)t2023) + 12));
                                                                    uint64_t t2025 = GM_LD(uint64_t, (((uint8_t *)t2022) + (uintptr_t)t2024 * 8));
                                                                    uint8_t t2026 = (t2021 > t2025);
                                                                    F.l115 = t2026;
                                                                } else {
                                                                    F.l115 = ((uint8_t)0);
                                                                }
                                                                uint8_t t2027 = F.l115;
                                                                F.l114 = t2027;
                                                            }
                                                            uint8_t t2028 = F.l114;
                                                            if (t2028) {
                                                                goto gm_lb6;
                                                            }
                                                            goto gm_lb9;
                                                        }
gm_lb110:;
                                                        {
                                                            uint8_t t2029 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2030 = (uint8_t)(t2029 == ((uint8_t)95ULL));
                                                            if (!t2030) {
                                                                goto gm_lb111;
                                                            }
                                                            void * t2031 = F.l0;
                                                            void * t2032 = F.l6;
                                                            void * t2033 = F.l12;
                                                            uint32_t t2034 = GM_LD(uint32_t, (((uint8_t *)t2033) + 8));
                                                            uint64_t t2035 = GM_LD(uint64_t, (((uint8_t *)t2032) + (uintptr_t)t2034 * 8));
                                                            void * t2036 = F.l12;
                                                            uint32_t t2037 = GM_LD(uint32_t, (((uint8_t *)t2036) + 12));
                                                            uint64_t t2038 = (uint64_t)t2037;
                                                            uint64_t t2039 = (uint64_t)((uint64_t)t2035 + (uint64_t)t2038);
                                                            void * t2040 = F.l12;
                                                            uint16_t t2041 = GM_LD(uint16_t, (((uint8_t *)t2040) + 2));
                                                            uint64_t t2042 = (uint64_t)t2041;
                                                            void * t2043 = F.l12;
                                                            uint8_t t2044 = GM_LD(uint8_t, (((uint8_t *)t2043) + 1));
                                                            uint64_t t2045 = (uint64_t)t2044;
                                                            unsigned __int128 n2046 = (unsigned __int128)t2045;
                                                            if (n2046 >= 64) gm_trap_shift((uint64_t)n2046, "u64", gm_srcgc0h5so8ul3j, 535, 69);
                                                            uint64_t r2047 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n2046);
                                                            bool o2048 = (uint64_t)(r2047 >> (int)n2046) != ((uint64_t)1ULL);
                                                            if (o2048) gm_trap("integer overflow in `<<`", gm_srcgc0h5so8ul3j, 535, 69);
                                                            uint64_t t2049 = r2047;
                                                            void * t2050 = gm_f_vm_view_fo2var1(t2031, t2039, t2042, t2049, ((uint8_t)0));
                                                            F.l116 = t2050;
                                                            uint8_t t2051 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l116)) != 0);
                                                            if (t2051) {
                                                                void * t2052 = GM_LD(void *, ((uint8_t *)&F.l116));
                                                                F.l50 = t2052;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t2053 = F.l6;
                                                            void * t2054 = F.l12;
                                                            uint32_t t2055 = GM_LD(uint32_t, (((uint8_t *)t2054) + 4));
                                                            uint64_t t2056 = (uint64_t)t2055;
                                                            void * t2057 = gm_f_fat_pnqciib(t2053, t2056);
                                                            void * t2058 = F.l12;
                                                            uint16_t t2059 = GM_LD(uint16_t, (((uint8_t *)t2058) + 2));
                                                            uint64_t t2060 = ((uintptr_t)t2059) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2061;
                                                            GM_ST(void *, (uint8_t *)&t2061, (void *)(((uint8_t *)t2057 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2061 + 8, (uintptr_t)(t2060));
                                                            void * t2062 = F.l50;
                                                            void * t2063 = F.l12;
                                                            uint16_t t2064 = GM_LD(uint16_t, (((uint8_t *)t2063) + 2));
                                                            uint64_t t2065 = ((uintptr_t)t2064) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2066;
                                                            GM_ST(void *, (uint8_t *)&t2066, (void *)(((uint8_t *)t2062 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2066 + 8, (uintptr_t)(t2065));
                                                            gm_b16_8 t2067 = GM_LD(gm_b16_8, ((uint8_t *)&t2066));
                                                            gm_f_copy_from_f7j6p05(t2061, t2067);
                                                            goto gm_lb9;
                                                        }
gm_lb111:;
                                                        {
                                                            uint8_t t2068 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2069 = (uint8_t)(t2068 == ((uint8_t)96ULL));
                                                            if (!t2069) {
                                                                goto gm_lb112;
                                                            }
                                                            void * t2070 = F.l0;
                                                            void * t2071 = F.l6;
                                                            void * t2072 = F.l12;
                                                            uint32_t t2073 = GM_LD(uint32_t, (((uint8_t *)t2072) + 4));
                                                            uint64_t t2074 = GM_LD(uint64_t, (((uint8_t *)t2071) + (uintptr_t)t2073 * 8));
                                                            void * t2075 = F.l12;
                                                            uint32_t t2076 = GM_LD(uint32_t, (((uint8_t *)t2075) + 12));
                                                            uint64_t t2077 = (uint64_t)t2076;
                                                            uint64_t t2078 = (uint64_t)((uint64_t)t2074 + (uint64_t)t2077);
                                                            void * t2079 = F.l12;
                                                            uint16_t t2080 = GM_LD(uint16_t, (((uint8_t *)t2079) + 2));
                                                            uint64_t t2081 = (uint64_t)t2080;
                                                            void * t2082 = F.l12;
                                                            uint8_t t2083 = GM_LD(uint8_t, (((uint8_t *)t2082) + 1));
                                                            uint64_t t2084 = (uint64_t)t2083;
                                                            unsigned __int128 n2085 = (unsigned __int128)t2084;
                                                            if (n2085 >= 64) gm_trap_shift((uint64_t)n2085, "u64", gm_srcgc0h5so8ul3j, 539, 69);
                                                            uint64_t r2086 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n2085);
                                                            bool o2087 = (uint64_t)(r2086 >> (int)n2085) != ((uint64_t)1ULL);
                                                            if (o2087) gm_trap("integer overflow in `<<`", gm_srcgc0h5so8ul3j, 539, 69);
                                                            uint64_t t2088 = r2086;
                                                            void * t2089 = gm_f_vm_view_fo2var1(t2070, t2078, t2081, t2088, ((uint8_t)1));
                                                            F.l117 = t2089;
                                                            uint8_t t2090 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l117)) != 0);
                                                            if (t2090) {
                                                                void * t2091 = GM_LD(void *, ((uint8_t *)&F.l117));
                                                                F.l51 = t2091;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t2092 = F.l51;
                                                            void * t2093 = F.l12;
                                                            uint16_t t2094 = GM_LD(uint16_t, (((uint8_t *)t2093) + 2));
                                                            uint64_t t2095 = ((uintptr_t)t2094) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2096;
                                                            GM_ST(void *, (uint8_t *)&t2096, (void *)(((uint8_t *)t2092 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2096 + 8, (uintptr_t)(t2095));
                                                            void * t2097 = F.l6;
                                                            void * t2098 = F.l12;
                                                            uint32_t t2099 = GM_LD(uint32_t, (((uint8_t *)t2098) + 8));
                                                            uint64_t t2100 = (uint64_t)t2099;
                                                            void * t2101 = gm_f_fat_pnqciib(t2097, t2100);
                                                            void * t2102 = F.l12;
                                                            uint16_t t2103 = GM_LD(uint16_t, (((uint8_t *)t2102) + 2));
                                                            uint64_t t2104 = ((uintptr_t)t2103) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2105;
                                                            GM_ST(void *, (uint8_t *)&t2105, (void *)(((uint8_t *)t2101 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2105 + 8, (uintptr_t)(t2104));
                                                            gm_b16_8 t2106 = GM_LD(gm_b16_8, ((uint8_t *)&t2105));
                                                            gm_f_copy_from_f7j6p05(t2096, t2106);
                                                            goto gm_lb9;
                                                        }
gm_lb112:;
                                                    }
                                                    {
                                                        {
                                                            uint8_t t2107 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2108 = (uint8_t)(t2107 == ((uint8_t)97ULL));
                                                            if (!t2108) {
                                                                goto gm_lb113;
                                                            }
                                                            void * t2109 = F.l12;
                                                            uint32_t t2110 = GM_LD(uint32_t, (((uint8_t *)t2109) + 12));
                                                            uint64_t t2111 = (uint64_t)t2110;
                                                            F.l52 = t2111;
                                                            void * t2112 = F.l6;
                                                            void * t2113 = F.l12;
                                                            uint32_t t2114 = GM_LD(uint32_t, (((uint8_t *)t2113) + 4));
                                                            uint64_t t2115 = (uint64_t)t2114;
                                                            void * t2116 = gm_f_fat_pnqciib(t2112, t2115);
                                                            uint64_t t2117 = F.l52;
                                                            uint64_t t2118 = ((uintptr_t)t2117) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2119;
                                                            GM_ST(void *, (uint8_t *)&t2119, (void *)(((uint8_t *)t2116 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2119 + 8, (uintptr_t)(t2118));
                                                            void * t2120 = F.l6;
                                                            void * t2121 = F.l12;
                                                            uint32_t t2122 = GM_LD(uint32_t, (((uint8_t *)t2121) + 8));
                                                            uint64_t t2123 = (uint64_t)t2122;
                                                            void * t2124 = gm_f_fat_pnqciib(t2120, t2123);
                                                            uint64_t t2125 = F.l52;
                                                            uint64_t t2126 = ((uintptr_t)t2125) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2127;
                                                            GM_ST(void *, (uint8_t *)&t2127, (void *)(((uint8_t *)t2124 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2127 + 8, (uintptr_t)(t2126));
                                                            gm_b16_8 t2128 = GM_LD(gm_b16_8, ((uint8_t *)&t2127));
                                                            gm_f_copy_from_f7j6p05(t2119, t2128);
                                                            goto gm_lb9;
                                                        }
gm_lb113:;
                                                        {
                                                            uint8_t t2129 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2130 = (uint8_t)(t2129 == ((uint8_t)98ULL));
                                                            if (!t2130) {
                                                                goto gm_lb114;
                                                            }
                                                            void * t2131 = F.l6;
                                                            void * t2132 = F.l12;
                                                            uint32_t t2133 = GM_LD(uint32_t, (((uint8_t *)t2132) + 4));
                                                            uint64_t t2134 = (uint64_t)t2133;
                                                            void * t2135 = gm_f_fat_pnqciib(t2131, t2134);
                                                            void * t2136 = F.l12;
                                                            uint32_t t2137 = GM_LD(uint32_t, (((uint8_t *)t2136) + 8));
                                                            uint64_t t2138 = ((uintptr_t)t2137) - (uintptr_t)((uint64_t)0ULL);
                                                            gm_b16_8 t2139;
                                                            GM_ST(void *, (uint8_t *)&t2139, (void *)(((uint8_t *)t2135 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                            GM_ST(uintptr_t, (uint8_t *)&t2139 + 8, (uintptr_t)(t2138));
                                                            gm_f_fill_abmf5g5(t2139, ((uint8_t)0ULL));
                                                            goto gm_lb9;
                                                        }
gm_lb114:;
                                                        {
                                                            uint8_t t2140 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2141 = (uint8_t)(t2140 == ((uint8_t)99ULL));
                                                            if (!t2141) {
                                                                goto gm_lb115;
                                                            }
                                                            void * t2142 = F.l0;
                                                            void * t2143 = F.l5;
                                                            void * t2144 = F.l7;
                                                            void * t2145 = F.l9;
                                                            uint64_t t2146 = gm_f_bc_pc_vubo137(t2144, t2145);
                                                            void * t2147 = F.l12;
                                                            uint32_t t2148 = GM_LD(uint32_t, (((uint8_t *)t2147) + 4));
                                                            void * t2149 = gm_f_vm_push_2g99aig((void *)NULL, cx, NULL, t2142, t2143, t2146, t2148);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            F.l119 = t2149;
                                                            uint8_t t2150 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l119)) != 0);
                                                            if (t2150) {
                                                                void * t2151 = GM_LD(void *, ((uint8_t *)&F.l119));
                                                                F.l118 = t2151;
                                                            } else {
                                                                goto gm_lb6;
                                                            }
                                                            void * t2152 = F.l118;
                                                            F.l5 = t2152;
                                                            void * t2153 = F.l5;
                                                            void * t2154 = GM_LD(void *, (((uint8_t *)t2153) + 16));
                                                            F.l6 = t2154;
                                                            void * t2155 = F.l5;
                                                            void * t2156 = GM_LD(void *, (((uint8_t *)t2155) + 8));
                                                            void * t2157 = GM_LD(void *, (((uint8_t *)t2156) + 16));
                                                            F.l7 = t2157;
                                                            void * t2158 = F.l7;
                                                            F.l9 = t2158;
                                                            goto gm_lb8;
                                                        }
gm_lb115:;
                                                        {
                                                            uint8_t t2159 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                            uint8_t t2160 = (uint8_t)(t2159 == ((uint8_t)100ULL));
                                                            if (!t2160) {
                                                                goto gm_lb116;
                                                            }
                                                            void * t2161 = F.l6;
                                                            void * t2162 = F.l12;
                                                            uint32_t t2163 = GM_LD(uint32_t, (((uint8_t *)t2162) + 4));
                                                            uint64_t t2164 = GM_LD(uint64_t, (((uint8_t *)t2161) + (uintptr_t)t2163 * 8));
                                                            F.l53 = t2164;
                                                            void * t2165 = F.l5;
                                                            uint8_t t2166 = (uint8_t)(GM_LD(void *, ((uint8_t *)t2165)) != 0);
                                                            if (t2166) {
                                                                void * t2167 = GM_LD(void *, ((uint8_t *)t2165));
                                                                F.l54 = t2167;
                                                            } else {
                                                                void * t2168 = F.l5;
                                                                void * t2169 = GM_LD(void *, (((uint8_t *)t2168) + 8));
                                                                uint64_t t2170 = GM_LD(uint64_t, ((((uint8_t *)t2169) + 48) + 8));
                                                                uint8_t t2171 = (!(t2170 == ((uint64_t)0ULL)));
                                                                if (t2171) {
                                                                    void * t2172 = F.l0;
                                                                    void * t2173 = F.l5;
                                                                    void * t2174 = GM_LD(void *, (((uint8_t *)t2173) + 8));
                                                                    void * t2175 = F.l6;
                                                                    gm_b0_1 t2176 = gm_f_vm_drop_locals_63aeq2c((void *)NULL, cx, NULL, t2172, t2174, t2175);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                void * t2177 = F.l0;
                                                                void * t2178 = F.l5;
                                                                gm_b16_8 t2179 = GM_LD(gm_b16_8, (((uint8_t *)t2178) + 24));
                                                                uint64_t t2180 = F.l53;
                                                                gm_f_wr_word_npte9fs(t2177, t2179, t2180);
                                                                F.l11 = ((uint8_t)1);
                                                                goto gm_lb6;
                                                            }
                                                            {
                                                                {
                                                                    void * t2181 = F.l5;
                                                                    {
                                                                        {
                                                                            uint8_t t2182 = (uint8_t)(GM_LD(void *, (((uint8_t *)t2181) + 40)) != 0);
                                                                            if (t2182) {
                                                                                goto gm_lb120;
                                                                            }
                                                                            F.l120 = ((uint8_t)1);
                                                                            goto gm_lb119;
                                                                        }
gm_lb120:;
                                                                        {
                                                                            F.l120 = ((uint8_t)0);
                                                                            goto gm_lb119;
                                                                        }
gm_lb121:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcgc0h5so8ul3j, 562, 24);
                                                                    }
gm_lb119:;
                                                                    uint8_t t2183 = F.l120;
                                                                    if (!t2183) {
                                                                        goto gm_lb118;
                                                                    }
                                                                    void * t2184 = F.l5;
                                                                    uint32_t t2185 = GM_LD(uint32_t, (((uint8_t *)t2184) + 68));
                                                                    uint8_t t2186 = (!(t2185 == ((uint32_t)4294967295ULL)));
                                                                    if (!t2186) {
                                                                        goto gm_lb118;
                                                                    }
                                                                    void * t2187 = F.l5;
                                                                    void * t2188 = GM_LD(void *, (((uint8_t *)t2187) + 8));
                                                                    uint64_t t2189 = GM_LD(uint64_t, ((((uint8_t *)t2188) + 48) + 8));
                                                                    uint8_t t2190 = ((t2189 == ((uint64_t)0ULL)));
                                                                    if (!t2190) {
                                                                        goto gm_lb118;
                                                                    }
                                                                    void * t2191 = F.l54;
                                                                    void * t2192 = GM_LD(void *, (((uint8_t *)t2191) + 16));
                                                                    void * t2193 = F.l5;
                                                                    uint32_t t2194 = GM_LD(uint32_t, (((uint8_t *)t2193) + 68));
                                                                    uint64_t t2195 = F.l53;
                                                                    GM_ST(uint64_t, (((uint8_t *)t2192) + (uintptr_t)t2194 * 8), t2195);
                                                                    void * t2196 = F.l0;
                                                                    void * t2197 = F.l5;
                                                                    gm_f_vm_pop_3snfhib(t2196, t2197);
                                                                    void * t2198 = F.l54;
                                                                    void * t2199 = F.l54;
                                                                    uint64_t t2200 = GM_LD(uint64_t, (((uint8_t *)t2199) + 56));
                                                                    uint64_t t2201 = (uint64_t)((uint64_t)t2200 + (uint64_t)((uint64_t)1ULL));
                                                                    GM_ST(uint64_t, (((uint8_t *)t2198) + 56), t2201);
                                                                    void * t2202 = F.l54;
                                                                    F.l5 = t2202;
                                                                    goto gm_lb117;
                                                                }
gm_lb118:;
                                                                void * t2203 = F.l0;
                                                                void * t2204 = F.l5;
                                                                uint64_t t2205 = F.l53;
                                                                gm_f_vm_ret_ng182f0((void *)&F.l121, (void *)NULL, cx, NULL, t2203, t2204, ((uint8_t)1), t2205);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                uint8_t t2206 = (uint8_t)!((((uint8_t *)&F.l121))[0] != 0);
                                                                if (t2206) {
                                                                } else {
                                                                    gm_t76123gfet73g t2207 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l121) + 8));
                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2207);
                                                                    goto gm_fdone;
                                                                }
                                                                void * t2208 = GM_LD(void *, (((uint8_t *)&F.l121) + 8));
                                                                F.l5 = t2208;
                                                            }
gm_lb117:;
                                                            void * t2209 = F.l5;
                                                            void * t2210 = GM_LD(void *, (((uint8_t *)t2209) + 16));
                                                            F.l6 = t2210;
                                                            void * t2211 = F.l5;
                                                            void * t2212 = GM_LD(void *, (((uint8_t *)t2211) + 8));
                                                            void * t2213 = GM_LD(void *, (((uint8_t *)t2212) + 16));
                                                            F.l7 = t2213;
                                                            void * t2214 = F.l7;
                                                            void * t2215 = F.l5;
                                                            uint64_t t2216 = GM_LD(uint64_t, (((uint8_t *)t2215) + 56));
                                                            void * t2217 = gm_f_bc_at_91tc4br(t2214, t2216);
                                                            F.l9 = t2217;
                                                            goto gm_lb8;
                                                        }
gm_lb116:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t2218 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t2219 = (uint8_t)(t2218 == ((uint8_t)101ULL));
                                                                    if (!t2219) {
                                                                        goto gm_lb124;
                                                                    }
                                                                    goto gm_lb123;
                                                                }
gm_lb124:;
                                                                {
                                                                    uint8_t t2220 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t2221 = (uint8_t)(t2220 == ((uint8_t)102ULL));
                                                                    if (!t2221) {
                                                                        goto gm_lb125;
                                                                    }
                                                                    goto gm_lb123;
                                                                }
gm_lb125:;
                                                                goto gm_lb122;
                                                            }
gm_lb123:;
                                                            void * t2222 = F.l12;
                                                            gm_t9qkh0rsooc8d t2223 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t2222));
                                                            uint8_t t2224 = GM_LD(uint8_t, (((uint8_t *)&t2223) + 0));
                                                            uint8_t t2225 = (uint8_t)((t2224 == ((uint8_t)102ULL)));
                                                            gm_t9qkh0rsooc8d t2226;
                                                            GM_ST(uint8_t, ((uint8_t *)&t2226 + 0), ((uint8_t)102ULL));
                                                            if (t2225) {
                                                                void * t2227 = F.l5;
                                                                gm_b16_8 t2228 = GM_LD(gm_b16_8, (((uint8_t *)t2227) + 24));
                                                                void * t2229 = F.l6;
                                                                void * t2230 = F.l12;
                                                                uint32_t t2231 = GM_LD(uint32_t, (((uint8_t *)t2230) + 4));
                                                                uint64_t t2232 = (uint64_t)t2231;
                                                                void * t2233 = gm_f_fat_pnqciib(t2229, t2232);
                                                                void * t2234 = F.l12;
                                                                uint32_t t2235 = GM_LD(uint32_t, (((uint8_t *)t2234) + 8));
                                                                uint64_t t2236 = ((uintptr_t)t2235) - (uintptr_t)((uint64_t)0ULL);
                                                                gm_b16_8 t2237;
                                                                GM_ST(void *, (uint8_t *)&t2237, (void *)(((uint8_t *)t2233 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                                GM_ST(uintptr_t, (uint8_t *)&t2237 + 8, (uintptr_t)(t2236));
                                                                gm_b16_8 t2238 = GM_LD(gm_b16_8, ((uint8_t *)&t2237));
                                                                gm_f_copy_from_f7j6p05(t2228, t2238);
                                                            }
                                                            void * t2239 = F.l5;
                                                            {
                                                                {
                                                                    uint8_t t2240 = (uint8_t)(GM_LD(void *, ((uint8_t *)t2239)) != 0);
                                                                    if (t2240) {
                                                                        goto gm_lb127;
                                                                    }
                                                                    F.l122 = ((uint8_t)1);
                                                                    goto gm_lb126;
                                                                }
gm_lb127:;
                                                                {
                                                                    F.l122 = ((uint8_t)0);
                                                                    goto gm_lb126;
                                                                }
gm_lb128:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srcgc0h5so8ul3j, 578, 24);
                                                            }
gm_lb126:;
                                                            uint8_t t2241 = F.l122;
                                                            if (t2241) {
                                                                void * t2242 = F.l5;
                                                                void * t2243 = GM_LD(void *, (((uint8_t *)t2242) + 8));
                                                                uint64_t t2244 = GM_LD(uint64_t, ((((uint8_t *)t2243) + 48) + 8));
                                                                uint8_t t2245 = (!(t2244 == ((uint64_t)0ULL)));
                                                                if (t2245) {
                                                                    void * t2246 = F.l0;
                                                                    void * t2247 = F.l5;
                                                                    void * t2248 = GM_LD(void *, (((uint8_t *)t2247) + 8));
                                                                    void * t2249 = F.l6;
                                                                    gm_b0_1 t2250 = gm_f_vm_drop_locals_63aeq2c((void *)NULL, cx, NULL, t2246, t2248, t2249);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                F.l11 = ((uint8_t)1);
                                                                goto gm_lb6;
                                                            }
                                                            void * t2251 = F.l0;
                                                            void * t2252 = F.l5;
                                                            gm_f_vm_ret_ng182f0((void *)&F.l123, (void *)NULL, cx, NULL, t2251, t2252, ((uint8_t)0), ((uint64_t)0ULL));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            uint8_t t2253 = (uint8_t)!((((uint8_t *)&F.l123))[0] != 0);
                                                            if (t2253) {
                                                            } else {
                                                                gm_t76123gfet73g t2254 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&F.l123) + 8));
                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t2254);
                                                                goto gm_fdone;
                                                            }
                                                            void * t2255 = GM_LD(void *, (((uint8_t *)&F.l123) + 8));
                                                            F.l5 = t2255;
                                                            void * t2256 = F.l5;
                                                            void * t2257 = GM_LD(void *, (((uint8_t *)t2256) + 16));
                                                            F.l6 = t2257;
                                                            void * t2258 = F.l5;
                                                            void * t2259 = GM_LD(void *, (((uint8_t *)t2258) + 8));
                                                            void * t2260 = GM_LD(void *, (((uint8_t *)t2259) + 16));
                                                            F.l7 = t2260;
                                                            void * t2261 = F.l7;
                                                            void * t2262 = F.l5;
                                                            uint64_t t2263 = GM_LD(uint64_t, (((uint8_t *)t2262) + 56));
                                                            void * t2264 = gm_f_bc_at_91tc4br(t2261, t2263);
                                                            F.l9 = t2264;
                                                            goto gm_lb8;
                                                        }
gm_lb122:;
                                                        {
                                                            {
                                                                {
                                                                    uint8_t t2265 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t2266 = (uint8_t)(t2265 == ((uint8_t)0ULL));
                                                                    if (!t2266) {
                                                                        goto gm_lb131;
                                                                    }
                                                                    goto gm_lb130;
                                                                }
gm_lb131:;
                                                                {
                                                                    uint8_t t2267 = GM_LD(uint8_t, (((uint8_t *)gm_h176) + 0));
                                                                    uint8_t t2268 = (uint8_t)(t2267 == ((uint8_t)1ULL));
                                                                    if (!t2268) {
                                                                        goto gm_lb132;
                                                                    }
                                                                    goto gm_lb130;
                                                                }
gm_lb132:;
                                                                goto gm_lb129;
                                                            }
gm_lb130:;
                                                            goto gm_lb6;
                                                        }
gm_lb129:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcgc0h5so8ul3j, 292, 13);
                                                    }
                                                }
gm_lb9:;
                                            }
                                            {
                                                void * t2269 = F.l9;
                                                void * t2270 = gm_f_bc_at_91tc4br(t2269, ((uint64_t)1ULL));
                                                F.l9 = t2270;
                                            }
                                        }
gm_lb8:;
                                    }
                                }
                            }
gm_lb6:;
                        }
                        switch (gm_c_vm_run_j1mlbuk_2271(&F, env, cx, inst, gm_out)) {
                        case 1:
                            goto gm_lb3;
                        case 2:
                            goto gm_lad;
                        case 3:
                            goto gm_fdone;
                        }
                    }
gm_lb5:;
                }
            }
        }
gm_lb3:;
    }
    {
        void * t2352 = F.l2;
        uint8_t t2353 = GM_LD(uint8_t, (((uint8_t *)t2352) + 160));
        if (t2353) {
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
        {
            {
                void * t2354 = GM_LD(void *, ((uint8_t *)&F.l1));
                uint64_t t2355 = GM_LD(uint64_t, ((((uint8_t *)t2354) + 136) + 8));
                uint8_t t2356 = ((t2355 == ((uint64_t)0ULL)));
                if (!t2356) {
                    goto gm_lb137;
                }
                uint32_t t2357 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 48));
                uint32_t t2358 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 8));
                uint8_t t2359 = ((t2357 == t2358));
                if (!t2359) {
                    goto gm_lb137;
                }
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
gm_lb137:;
        }
gm_lb136:;
        void * t2360 = F.l0;
        void * t2361 = GM_LD(void *, ((uint8_t *)&F.l1));
        uint32_t t2362 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 48));
        gm_tbl8il92l97ut t2363;
        GM_ST(uint32_t, (uint8_t *)&t2363 + 12, 0);
        GM_ST(void *, ((uint8_t *)&t2363 + 0), t2361);
        GM_ST(uint32_t, ((uint8_t *)&t2363 + 8), t2362);
        uint32_t t2364 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 8));
        gm_b16_8 t2365 = F.l3;
        gm_f_vm_return_qeo1dqj((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t2360, t2363, t2364, t2365);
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
