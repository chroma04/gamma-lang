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
typedef struct { const void *f0; uint8_t f1[8]; } gm_clp0sh2cgr2_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
typedef struct { gm_t3mf58gv9kf3n f0; } gm_t2cmv53p8kr8d;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_b16_8 v1; } f1; } gm_t3ujhu6qph7de;
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; int64_t f2; uint32_t f3; uint8_t pe[4]; } gm_t5j14m8ru132p;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; } f1; } gm_ttln0d0hd70en;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `([]u8, string, string, string)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t6j6smj7qoctu v1; } f1; } gm_t22b1ebhvur5a;
_Static_assert(sizeof(gm_t2cmv53p8kr8d) == 16 && _Alignof(gm_t2cmv53p8kr8d) == 8 && offsetof(gm_t2cmv53p8kr8d, f0) == 0, "layout of `Trapping`");
_Static_assert(sizeof(gm_t3ujhu6qph7de) == 24 && _Alignof(gm_t3ujhu6qph7de) == 8 && offsetof(gm_t3ujhu6qph7de, f0) == 0 && offsetof(gm_t3ujhu6qph7de, f1) == 8, "layout of `string!string`");
_Static_assert(sizeof(gm_t5j14m8ru132p) == 32 && _Alignof(gm_t5j14m8ru132p) == 8 && offsetof(gm_t5j14m8ru132p, f0) == 0 && offsetof(gm_t5j14m8ru132p, f1) == 8 && offsetof(gm_t5j14m8ru132p, f2) == 16 && offsetof(gm_t5j14m8ru132p, f3) == 24, "layout of `FileInfo`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { gm_b16_8 f0; gm_th2lqbo77pvsc f1; } gm_t6ok5tvcjc200;
typedef struct { gm_b16_8 f0; gm_th2lqbo77pvsc f1; gm_b16_8 f2; } gm_t8qqrlhb610a2;
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_t0uuhaljsf410 f0; uint8_t f1; uint8_t pe[7]; } gm_ti6pdj2sunpe4;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_t5j14m8ru132p v1; } f1; } gm_tih6h4avv5nrb;
typedef struct { gm_trqfvmjtt4sij f0; } gm_tin97tt4ud0s1;
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; gm_th2lqbo77pvsc f2; } gm_tmf08dt0mom0q;
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t0uuhaljsf410 v1; } f1; } gm_tq6bq450l0idg;
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; gm_th2lqbo77pvsc f3; gm_b16_8 f4; gm_b16_8 f5; gm_th2lqbo77pvsc f6; gm_b16_8 f7; gm_b16_8 f8; } gm_ts1nru0t7g7aj;
typedef struct { gm_b16_8 f0; gm_th2lqbo77pvsc f1; gm_th2lqbo77pvsc f2; } gm_tt008mgut8glb;
_Static_assert(sizeof(gm_ttln0d0hd70en) == 12 && _Alignof(gm_ttln0d0hd70en) == 4 && offsetof(gm_ttln0d0hd70en, f0) == 0 && offsetof(gm_ttln0d0hd70en, f1) == 4, "layout of `IoError!()`");
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
_Static_assert(sizeof(gm_t22b1ebhvur5a) == 40 && _Alignof(gm_t22b1ebhvur5a) == 8 && offsetof(gm_t22b1ebhvur5a, f0) == 0 && offsetof(gm_t22b1ebhvur5a, f1) == 8, "layout of `string!(ident: string, rest: string)`");
typedef struct { gm_b16_8 f0; gm_tmf08dt0mom0q f1; } gm_t3rj5o15e922s;
_Static_assert(sizeof(gm_t6ok5tvcjc200) == 40 && _Alignof(gm_t6ok5tvcjc200) == 8 && offsetof(gm_t6ok5tvcjc200, f0) == 0 && offsetof(gm_t6ok5tvcjc200, f1) == 16, "layout of `Key`");
_Static_assert(sizeof(gm_t8qqrlhb610a2) == 56 && _Alignof(gm_t8qqrlhb610a2) == 8 && offsetof(gm_t8qqrlhb610a2, f0) == 0 && offsetof(gm_t8qqrlhb610a2, f1) == 16 && offsetof(gm_t8qqrlhb610a2, f2) == 40, "layout of `Choice`");
typedef struct { gm_tmf08dt0mom0q f0; uint8_t f1; uint8_t pe[7]; } gm_tcmp1j2cnqi8i;
typedef struct { gm_t8qqrlhb610a2 f0; uint8_t f1; uint8_t pe[7]; } gm_tgi1k2malmpgi;
_Static_assert(sizeof(gm_ti6pdj2sunpe4) == 72 && _Alignof(gm_ti6pdj2sunpe4) == 8 && offsetof(gm_ti6pdj2sunpe4, f0) == 0 && offsetof(gm_ti6pdj2sunpe4, f1) == 64, "layout of `?TemplateArgs`");
typedef struct { gm_ts1nru0t7g7aj f0; uint8_t f1; uint8_t pe[7]; } gm_tie69pa8pplgc;
_Static_assert(sizeof(gm_tih6h4avv5nrb) == 40 && _Alignof(gm_tih6h4avv5nrb) == 8 && offsetof(gm_tih6h4avv5nrb, f0) == 0 && offsetof(gm_tih6h4avv5nrb, f1) == 8, "layout of `IoError!FileInfo`");
_Static_assert(sizeof(gm_tin97tt4ud0s1) == 40 && _Alignof(gm_tin97tt4ud0s1) == 8 && offsetof(gm_tin97tt4ud0s1, f0) == 0, "layout of `SourceMap`");
_Static_assert(sizeof(gm_tmf08dt0mom0q) == 104 && _Alignof(gm_tmf08dt0mom0q) == 8 && offsetof(gm_tmf08dt0mom0q, f0) == 0 && offsetof(gm_tmf08dt0mom0q, f1) == 40 && offsetof(gm_tmf08dt0mom0q, f2) == 80, "layout of `Refs`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t8qqrlhb610a2 v1; } f1; } gm_tmfqp43enl3pa;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tin97tt4ud0s1 v0; gm_b16_8 v1; gm_b16_8 v2; gm_b16_8 v3; } f1; } gm_toq2f2q4opoa3;
_Static_assert(sizeof(gm_tq6bq450l0idg) == 72 && _Alignof(gm_tq6bq450l0idg) == 8 && offsetof(gm_tq6bq450l0idg, f0) == 0 && offsetof(gm_tq6bq450l0idg, f1) == 8, "layout of `string!ArchiveInfo`");
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_ts1nru0t7g7aj) == 168 && _Alignof(gm_ts1nru0t7g7aj) == 8 && offsetof(gm_ts1nru0t7g7aj, f0) == 0 && offsetof(gm_ts1nru0t7g7aj, f1) == 16 && offsetof(gm_ts1nru0t7g7aj, f2) == 32 && offsetof(gm_ts1nru0t7g7aj, f3) == 56 && offsetof(gm_ts1nru0t7g7aj, f4) == 80 && offsetof(gm_ts1nru0t7g7aj, f5) == 96 && offsetof(gm_ts1nru0t7g7aj, f6) == 112 && offsetof(gm_ts1nru0t7g7aj, f7) == 136 && offsetof(gm_ts1nru0t7g7aj, f8) == 152, "layout of `LockedPackage`");
_Static_assert(sizeof(gm_tt008mgut8glb) == 64 && _Alignof(gm_tt008mgut8glb) == 8 && offsetof(gm_tt008mgut8glb, f0) == 0 && offsetof(gm_tt008mgut8glb, f1) == 16 && offsetof(gm_tt008mgut8glb, f2) == 40, "layout of `UrlSource`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tmf08dt0mom0q v1; } f1; } gm_tv61mo81rn7eb;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_toq2f2q4opoa3 f3; } gm_t2f6hp2vik01f;
_Static_assert(sizeof(gm_t3rj5o15e922s) == 120 && _Alignof(gm_t3rj5o15e922s) == 8 && offsetof(gm_t3rj5o15e922s, f0) == 0 && offsetof(gm_t3rj5o15e922s, f1) == 16, "layout of `UrlRefs`");
_Static_assert(sizeof(gm_tcmp1j2cnqi8i) == 112 && _Alignof(gm_tcmp1j2cnqi8i) == 8 && offsetof(gm_tcmp1j2cnqi8i, f0) == 0 && offsetof(gm_tcmp1j2cnqi8i, f1) == 104, "layout of `?Refs`");
_Static_assert(sizeof(gm_tgi1k2malmpgi) == 64 && _Alignof(gm_tgi1k2malmpgi) == 8 && offsetof(gm_tgi1k2malmpgi, f0) == 0 && offsetof(gm_tgi1k2malmpgi, f1) == 56, "layout of `?Choice`");
_Static_assert(sizeof(gm_tie69pa8pplgc) == 176 && _Alignof(gm_tie69pa8pplgc) == 8 && offsetof(gm_tie69pa8pplgc, f0) == 0 && offsetof(gm_tie69pa8pplgc, f1) == 168, "layout of `?LockedPackage`");
_Static_assert(sizeof(gm_tmfqp43enl3pa) == 64 && _Alignof(gm_tmfqp43enl3pa) == 8 && offsetof(gm_tmfqp43enl3pa, f0) == 0 && offsetof(gm_tmfqp43enl3pa, f1) == 8, "layout of `string!Choice`");
_Static_assert(sizeof(gm_toq2f2q4opoa3) == 48 && _Alignof(gm_toq2f2q4opoa3) == 8 && offsetof(gm_toq2f2q4opoa3, f0) == 0 && offsetof(gm_toq2f2q4opoa3, f1) == 8, "layout of `GitSpec`");
_Static_assert(sizeof(gm_tv61mo81rn7eb) == 112 && _Alignof(gm_tv61mo81rn7eb) == 8 && offsetof(gm_tv61mo81rn7eb, f0) == 0 && offsetof(gm_tv61mo81rn7eb, f1) == 8, "layout of `string!Refs`");
_Static_assert(sizeof(gm_t2f6hp2vik01f) == 96 && _Alignof(gm_t2f6hp2vik01f) == 8 && offsetof(gm_t2f6hp2vik01f, f0) == 0 && offsetof(gm_t2f6hp2vik01f, f1) == 16 && offsetof(gm_t2f6hp2vik01f, f2) == 32 && offsetof(gm_t2f6hp2vik01f, f3) == 48, "layout of `Req`");
struct gm_fr_archive_info_gq6dkee {
    gm_frame h;
    gm_t0uuhaljsf410 l4; /* a */
    gm_ti6pdj2sunpe4 ret;
};
struct gm_fr_canonicalize_epo7cln {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_choose_9ee155u {
    gm_frame h;
    gm_t6ok5tvcjc200 l1; /* key */
    gm_t8qqrlhb610a2 l2; /* c */
    gm_tie69pa8pplgc l4; /* locked */
    gm_ts1nru0t7g7aj l6; /* l */
    gm_t2f6hp2vik01f l9; /* q */
    gm_t8qqrlhb610a2 l10; /* choice */
    gm_ts1nru0t7g7aj l11; /* l */
    gm_tmf08dt0mom0q l14; /* refs */
    gm_tmfqp43enl3pa ret;
};
struct gm_fr_cleanup_alloc_6ctj98l {
    gm_frame h;
    gm_t2cmv53p8kr8d ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_db_tssgvk0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_discard_bdpju80 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_downloads_vdenqu5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lcqki20 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_mnej5m4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_ensure_archive_70kh53q {
    gm_frame h;
    gm_tt008mgut8glb l2; /* u */
    gm_t0uuhaljsf410 l3; /* info */
    gm_tie69pa8pplgc l6; /* locked */
    gm_tin97tt4ud0s1 l7; /* old */
    gm_ts1nru0t7g7aj l10; /* p */
    gm_ts1nru0t7g7aj l12; /* l */
    gm_ts1nru0t7g7aj l19; /* l */
    gm_t0uuhaljsf410 l23; /* info */
    gm_t0uuhaljsf410 l32; /* info */
    gm_t0uuhaljsf410 l33; /* info */
    gm_tq6bq450l0idg ret;
    gm_b0_1 w1;
};
struct gm_fr_ensure_checkout_hvmsso1 {
    gm_frame h;
    gm_t6ok5tvcjc200 l1; /* key */
    gm_t8qqrlhb610a2 l2; /* choice */
    gm_t2f6hp2vik01f l5; /* first */
    gm_ts1nru0t7g7aj l13; /* l */
    gm_ts1nru0t7g7aj l14; /* l */
    gm_t3ujhu6qph7de ret;
};
struct gm_fr_format_2orhd15 {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_9di2rrs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ajecpf6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_bpl33sh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_cvqjb45 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_dvcii4b {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_g1540jg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ia6bs6h {
    gm_frame h;
    gm_tud7oovfvnf43 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_jth3mgf {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_mv68p71 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_nsoplg3 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_s20j3pl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vakr6l2 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_is_dir_2kkkskr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_dir_6sd3mnh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_file_0k0up67 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_file_tcuv9rv {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_refreshed_ifi7dst {
    gm_frame h;
    gm_t6ok5tvcjc200 l1; /* key */
    gm_trqfvmjtt4sij l3; /* reqs */
    gm_t2f6hp2vik01f l9; /* q */
    gm_ts1nru0t7g7aj l10; /* l */
    uint8_t ret;
};
struct gm_fr_join_sb1m5es {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_locked_entry_4693mpc {
    gm_frame h;
    gm_t6ok5tvcjc200 l1; /* key */
    gm_tin97tt4ud0s1 l2; /* old */
    gm_tie69pa8pplgc ret;
};
struct gm_fr_make_read_only_a29eok8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_make_writable_6uascrq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_mirror_8u3u6oe {
    gm_frame h;
    gm_t6ok5tvcjc200 l1; /* key */
    gm_t2f6hp2vik01f l5; /* first */
    gm_tmf08dt0mom0q l7; /* refs */
    gm_tl572d7579hns ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_mt615h0 {
    gm_frame h;
    gm_t0uuhaljsf410 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_r6o112l {
    gm_frame h;
    gm_t3rj5o15e922s l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_refs_of_jfglrbh {
    gm_frame h;
    gm_t3rj5o15e922s l4; /* it */
    gm_tcmp1j2cnqi8i ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ibbj0r1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_vdf56ao {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_remove_tree_rp98g1s {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_sha_mismatch_lq7bp8e {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_short_rev_uin3i2s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_summarize_archive_cicsplu {
    gm_frame h;
    gm_tq6bq450l0idg ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq0ogca82g1f(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b16_8 gm_f_archive_dir_srvvp3g(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_archive_dir_srvvp3g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_archive_info_gq6dkee(void *gm_out, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_ti6pdj2sunpe4 gm_f_archive_info_gq6dkee_c(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_canonicalize_epo7cln(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_canonicalize_epo7cln_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_canonicalize_n3e3qri(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_canonicalize_n3e3qri_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_checkout_dir_mvijcuu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_checkout_dir_mvijcuu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_checkout_j42th18(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_checkout_j42th18_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_chmod_tree_sj4qk6r(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_chmod_tree_sj4qk6r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_choose_9ee155u(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_choose_9ee155u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l_sso7d0d(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_db_tssgvk0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_db_tssgvk0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_discard_bdpju80_sb9n84p(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_download_eek737p(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_download_eek737p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_downloads_vdenqu5(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_downloads_vdenqu5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_effective_vikkdqh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_effective_vikkdqh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lcqki20(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_mnej5m4(void);
__attribute__((aligned(4))) void gm_f_ensure_archive_70kh53q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_ensure_archive_70kh53q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_ensure_checkout_hvmsso1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_ensure_checkout_hvmsso1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_fetch_mirror_q06gvv0(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_fetch_mirror_q06gvv0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_find_locked_83oh60j(void *gm_out, void * a0, gm_b16_8 a1, const void * a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2orhd15(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2orhd15_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_65ee4ra(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_65ee4ra_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ajecpf6(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ajecpf6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bpl33sh(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bpl33sh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cvqjb45(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cvqjb45_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dvcii4b(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dvcii4b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g1540jg(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g1540jg_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ia6bs6h(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ia6bs6h_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jth3mgf(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jth3mgf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mv68p71(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mv68p71_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nsoplg3(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nsoplg3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s20j3pl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s20j3pl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vakr6l2(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vakr6l2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_get_9fn35sd(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_get_a0eoncd(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_get_vc34oj2(void *gm_out, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_dir_2kkkskr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_dir_6sd3mnh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_0k0up67(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_tcuv9rv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_is_refreshed_ifi7dst(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_refreshed_ifi7dst_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_qveh5b2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_qveh5b2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_sb1m5es(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_sb1m5es_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_list_refs_j3is1o5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_list_refs_j3is1o5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_locked_entry_4693mpc(void *gm_out, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_read_only_a29eok8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_read_only_a29eok8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_writable_6uascrq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_writable_6uascrq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_mark_used_5dtkpil(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_mark_used_5dtkpil_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_mirror_8u3u6oe(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_mirror_8u3u6oe_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_pick_ronijl9(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_pick_ronijl9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mt615h0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mt615h0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_r6o112l(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_r6o112l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_1jc6f83(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_1jc6f83_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_4eaoh8f(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_4eaoh8f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_recorded_version_lb5b4vt(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_recorded_version_lb5b4vt_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_refs_of_jfglrbh(void *gm_out, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tcmp1j2cnqi8i gm_f_refs_of_jfglrbh_c(void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ibbj0r1(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ibbj0r1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vdf56ao(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vdf56ao_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_all_h0k1qkh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_all_h0k1qkh_sb9n84p(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_all_h0k1qkh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_tree_rp98g1s(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_tree_rp98g1s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_repo_dir_name_6927pg7(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_repo_dir_name_6927pg7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_rev_parse_3l092b4(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_rev_parse_3l092b4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_satisfies_mlodg56(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) uint8_t gm_f_satisfies_mlodg56_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, const void * a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_sha_mismatch_lq7bp8e(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_sha_mismatch_lq7bp8e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_short_rev_uin3i2s(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_strip_prefix_b4949s8(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_summarize_archive_cicsplu(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, const void * a4);
__attribute__((aligned(4))) void gm_f_summarize_archive_cicsplu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, const void * a4);
__attribute__((aligned(4))) void gm_f_tree_checksum_k6o2imm(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_tree_checksum_k6o2imm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_unpack_eb2aboi(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_unpack_eb2aboi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
GM_NOINLINE bool gm_pf454qfrpt6r(gm_node *cx, const void *d, uintptr_t n, const char *file, uint32_t line, uint32_t col);
extern const gm_clp0sh2cgr2_t gm_clp0sh2cgr2[1] __attribute__((aligned(8)));
extern void *const gm_hdc8vom6of5j[];
extern const uint8_t gm_s3m12mc3q4gpj[71];
extern const uint8_t gm_s4ccl84nrk27k[55];
extern const uint8_t gm_s5j185b1e4leb[89];
extern const uint8_t gm_s5ujsjbtr77bt[14];
extern const uint8_t gm_s79r5ktousup8[157];
extern const uint8_t gm_s8ph5bt10ogvd[10];
extern const uint8_t gm_sa2h9vonan0ma[4];
extern const uint8_t gm_sbjshone12eeu[158];
extern const uint8_t gm_sbpcdsg6ifd91[5];
extern const uint8_t gm_se24c7hpp401n[11];
extern const uint8_t gm_sgib96mf5meqv[11];
extern const uint8_t gm_sh3r0ji6563do[127];
extern const uint8_t gm_shs0aou723lfc[25];
extern const uint8_t gm_sn0ocj5vv0ci3[114];
extern const uint8_t gm_snak43jlv01k6[89];
extern const uint8_t gm_snk3kkdsb32a9[129];
extern const uint8_t gm_soajcqnnsnidh[57];
extern const uint8_t gm_son0j0k0t10ro[8];
extern const uint8_t gm_soqpbc95nno1l[7];
extern const uint8_t gm_sp02qqgucmpt7[3];
extern const uint8_t gm_spc0i9srvnmq5[6];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_srcc2qutubarto1[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcve55csuni8r2[];
extern const uint8_t gm_ssv5povjldd7c[3];
extern const uint8_t gm_su2m3cb0nts7p[3];
extern const uint8_t gm_svulttobk4q7t[4];
extern const gm_tmpl gm_tpl00b67aeoiuop;
extern const gm_tmpl gm_tpl0emlhhlpmv0s;
extern const gm_tmpl gm_tpl14n6ndgi62j1;
extern const gm_tmpl gm_tpl1lmdkbkeigtd;
extern const gm_tmpl gm_tpl80jqm34ojjrn;
extern const gm_tmpl gm_tplbk03g4ml40ad;
extern const gm_tmpl gm_tpldvhfe50cnb69;
extern const gm_tmpl gm_tplhgdgs8lv4h7d;
extern const gm_tmpl gm_tpljc7kqi31f4d2;
extern const gm_tmpl gm_tplm1fuloaqnfv4;
extern const gm_tmpl gm_tplqn8qbim70q76;
extern const gm_tmpl gm_tplqstpsk3jkk1c;
extern const gm_tmpl gm_tplsfkokuc5r1td;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq0ogca82g1f(const uint8_t *a, const uint8_t *b) {
    if (a[16] != b[16]) return false;
    return !a[16] || gm_eq0iqiubfm7e(a, b);
}
inline __attribute__((aligned(4))) void gm_f_canonicalize_epo7cln(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_canonicalize_epo7cln F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_f_canonicalize_n3e3qri((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) void gm_f_canonicalize_epo7cln_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_canonicalize_epo7cln F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_f_canonicalize_n3e3qri_sso7d0d((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_cleanup_alloc_6ctj98l F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_node *pn2 = gm_find(cx, 587034433);
    if (!pn2) gm_trap("no handler installed for effect `Alloc`", gm_srcf5u59b6eh8ac, 60, 70);
    gm_t3mf58gv9kf3n t3;
    t3 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn2->clauses[0])(pn2->env, pn2->hctx, pn2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t2cmv53p8kr8d t4;
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t4 + 0), t3);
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
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l_sso7d0d(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_cleanup_alloc_6ctj98l F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t3mf58gv9kf3n t2 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    gm_t2cmv53p8kr8d t3;
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t3 + 0), t2);
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_db_tssgvk0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_db_tssgvk0 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* url */
    GM_STACK_CHECK(&F, 160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_su2m3cb0nts7p));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(2));
    gm_b16_8 t5 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = gm_l1;
    gm_b16_8 t7 = gm_f_repo_dir_name_6927pg7((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t5, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_db_tssgvk0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_db_tssgvk0 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* url */
    GM_STACK_CHECK(&F, 160u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_su2m3cb0nts7p));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(2));
    gm_b16_8 t5 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = gm_l1;
    gm_b16_8 t7 = gm_f_repo_dir_name_6927pg7_sso7d0d((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t5, t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_discard_bdpju80_sb9n84p(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_discard_bdpju80 F;
    gm_t6j6smj7qoctu gm_l0; /* d */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = GM_LD(gm_b16_8, ((uint8_t *)a0));
    gm_ttln0d0hd70en t3 = gm_f_remove_all_h0k1qkh_sb9n84p((void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_downloads_vdenqu5(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_downloads_vdenqu5 F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sa2h9vonan0ma));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b16_8 t5 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_downloads_vdenqu5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_downloads_vdenqu5 F;
    void * gm_l0; /* s */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sa2h9vonan0ma));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b16_8 t5 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lcqki20(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lcqki20 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 120)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_mnej5m4(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_mnej5m4 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 64)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2orhd15(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2orhd15 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_snk3kkdsb32a9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(128));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpldvhfe50cnb69), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2orhd15_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_2orhd15 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_snk3kkdsb32a9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(128));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpldvhfe50cnb69), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9di2rrs F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8ph5bt10ogvd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsfkokuc5r1td), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9di2rrs F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8ph5bt10ogvd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsfkokuc5r1td), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ajecpf6(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ajecpf6 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sh3r0ji6563do));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(126));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqn8qbim70q76), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ajecpf6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ajecpf6 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sh3r0ji6563do));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(126));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqn8qbim70q76), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bpl33sh(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_bpl33sh F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4ccl84nrk27k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqstpsk3jkk1c), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bpl33sh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_bpl33sh F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4ccl84nrk27k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqstpsk3jkk1c), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cvqjb45(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_cvqjb45 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sn0ocj5vv0ci3));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(113));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl0emlhhlpmv0s), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cvqjb45_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_cvqjb45 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sn0ocj5vv0ci3));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(113));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl0emlhhlpmv0s), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dvcii4b(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_dvcii4b F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s79r5ktousup8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(156));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplbk03g4ml40ad), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dvcii4b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_dvcii4b F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s79r5ktousup8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(156));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplbk03g4ml40ad), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g1540jg(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_g1540jg F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_snak43jlv01k6));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(88));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl14n6ndgi62j1), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g1540jg_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_g1540jg F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_snak43jlv01k6));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(88));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl14n6ndgi62j1), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ia6bs6h(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ia6bs6h F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3m12mc3q4gpj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(70));
    gm_b16_8 t3 = gm_f_format_65ee4ra((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tplhgdgs8lv4h7d), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ia6bs6h_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ia6bs6h F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3m12mc3q4gpj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(70));
    gm_b16_8 t3 = gm_f_format_65ee4ra_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tplhgdgs8lv4h7d), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jth3mgf(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jth3mgf F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbjshone12eeu));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(157));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpl1lmdkbkeigtd), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jth3mgf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jth3mgf F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbjshone12eeu));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(157));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpl1lmdkbkeigtd), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mv68p71(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mv68p71 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_shs0aou723lfc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl00b67aeoiuop), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mv68p71_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mv68p71 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_shs0aou723lfc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl00b67aeoiuop), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nsoplg3(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_nsoplg3 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5j185b1e4leb));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(88));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl80jqm34ojjrn), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_nsoplg3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_nsoplg3 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5j185b1e4leb));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(88));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl80jqm34ojjrn), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s20j3pl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_s20j3pl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soqpbc95nno1l));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpljc7kqi31f4d2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s20j3pl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_s20j3pl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soqpbc95nno1l));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpljc7kqi31f4d2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vakr6l2(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vakr6l2 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_soajcqnnsnidh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(56));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplm1fuloaqnfv4), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vakr6l2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vakr6l2 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_soajcqnnsnidh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(56));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplm1fuloaqnfv4), t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_dir_2kkkskr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_dir_2kkkskr F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK(&F, 35u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    uint8_t t3 = gm_f_is_dir_6sd3mnh((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_dir_6sd3mnh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_dir_6sd3mnh F;
    gm_b16_8 gm_l0; /* p */
    gm_t5j14m8ru132p gm_l1; /* info */
    GM_STACK_CHECK(&F, 151u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tih6h4avv5nrb gm_l2;
    gm_b16_8 t2 = gm_l0;
    gm_node *pn3 = gm_find(cx, 2126215853);
    if (!pn3) gm_trap("no handler installed for effect `Fs`", gm_srcc2qutubarto1, 229, 13);
    gm_tih6h4avv5nrb t4;
    ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn3->clauses[5])((void *)&t4, pn3->env, pn3->hctx, pn3, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t5) {
        memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l2) + 8), 32);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 8));
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
    uint8_t t8 = (uint8_t)((t7 == ((uint8_t)1ULL)));
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)1ULL));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_0k0up67(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_file_0k0up67 F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK(&F, 35u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    uint8_t t3 = gm_f_is_file_tcuv9rv((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t3;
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_tcuv9rv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_file_tcuv9rv F;
    gm_b16_8 gm_l0; /* p */
    gm_t5j14m8ru132p gm_l1; /* info */
    GM_STACK_CHECK(&F, 151u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tih6h4avv5nrb gm_l2;
    gm_b16_8 t2 = gm_l0;
    gm_node *pn3 = gm_find(cx, 2126215853);
    if (!pn3) gm_trap("no handler installed for effect `Fs`", gm_srcc2qutubarto1, 234, 13);
    gm_tih6h4avv5nrb t4;
    ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn3->clauses[5])((void *)&t4, pn3->env, pn3->hctx, pn3, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t5) {
        memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l2) + 8), 32);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 8));
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
    uint8_t t8 = (uint8_t)((t7 == ((uint8_t)0ULL)));
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)0ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_sb1m5es(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_join_sb1m5es F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_sb1m5es_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_join_sb1m5es F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) void gm_f_locked_entry_4693mpc(void *gm_out, void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_locked_entry_4693mpc F;
    void * gm_l0; /* r */
    GM_STACK_CHECK_SHALLOW(&F, 65u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = (uint8_t)(((((uint8_t *)t2) + 64))[40] != 0);
    if (t3) {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t2) + 64), 40);
    } else {
        memset(&(*(gm_tie69pa8pplgc *)gm_out), 0, sizeof (*(gm_tie69pa8pplgc *)gm_out));
        goto gm_fdone;
    }
    {
        void * t4 = (void *)((uint8_t *)&F.l2);
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_th2lqbo77pvsc t6 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)a1) + 16));
        gm_f_find_locked_83oh60j((void *)&(*(gm_tie69pa8pplgc *)gm_out), t4, t5, &t6);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_read_only_a29eok8(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_make_read_only_a29eok8 F;
    gm_b16_8 gm_l0; /* root */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svulttobk4q7t));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(3));
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_chmod_tree_sj4qk6r((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_read_only_a29eok8_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_make_read_only_a29eok8 F;
    gm_b16_8 gm_l0; /* root */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_svulttobk4q7t));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(3));
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_chmod_tree_sj4qk6r_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_writable_6uascrq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_make_writable_6uascrq F;
    gm_b16_8 gm_l0; /* root */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spc0i9srvnmq5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_chmod_tree_sj4qk6r((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_writable_6uascrq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_make_writable_6uascrq F;
    gm_b16_8 gm_l0; /* root */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spc0i9srvnmq5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_chmod_tree_sj4qk6r_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_3ef746b F;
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
        gm_b16_8 t9 = gm_f_empty_slice_5nn7ph0();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_0jmnnpk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 16)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_3ef746b F;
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
        gm_b16_8 t9 = gm_f_empty_slice_5nn7ph0();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_0jmnnpk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 16)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mt615h0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_mt615h0 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_mnej5m4();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vdf56ao((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 64), ((uint8_t *)a1), 64);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 64)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_mt615h0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_mt615h0 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_mnej5m4();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vdf56ao_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 64), ((uint8_t *)a1), 64);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 64)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_r6o112l(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_r6o112l F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lcqki20();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ibbj0r1((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 120), ((uint8_t *)a1), 120);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 120)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_r6o112l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_r6o112l F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lcqki20();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ibbj0r1_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 120), ((uint8_t *)a1), 120);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 120)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_0jmnnpk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_0jmnnpk F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ibbj0r1(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ibbj0r1 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)120ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ibbj0r1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ibbj0r1 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)120ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vdf56ao(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vdf56ao F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)64ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vdf56ao_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vdf56ao F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)64ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_tree_rp98g1s(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_remove_tree_rp98g1s F;
    gm_b16_8 gm_l0; /* path */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b0_1 t3 = gm_f_make_writable_6uascrq((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t4 = gm_l0;
    gm_ttln0d0hd70en t5 = gm_f_remove_all_h0k1qkh((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_tree_rp98g1s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_remove_tree_rp98g1s F;
    gm_b16_8 gm_l0; /* path */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b0_1 t3 = gm_f_make_writable_6uascrq_sso7d0d((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t4 = gm_l0;
    gm_ttln0d0hd70en t5 = gm_f_remove_all_h0k1qkh_sso7d0d((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_sha_mismatch_lq7bp8e(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_sha_mismatch_lq7bp8e F;
    gm_b16_8 gm_l0; /* dep */
    gm_b16_8 gm_l1; /* url */
    gm_b16_8 gm_l2; /* found */
    gm_b16_8 gm_l3; /* expected */
    gm_b16_8 gm_l4; /* origin */
    GM_STACK_CHECK(&F, 304u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_b16_8 t5 = gm_l4;
    gm_b16_8 t6 = gm_l3;
    gm_tud7oovfvnf43 t7;
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 16), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 32), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 48), t5);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 64), t6);
    gm_b16_8 t8 = gm_f_format_ia6bs6h((void *)NULL, cx, NULL, &t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_sha_mismatch_lq7bp8e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4) {
    struct gm_fr_sha_mismatch_lq7bp8e F;
    gm_b16_8 gm_l0; /* dep */
    gm_b16_8 gm_l1; /* url */
    gm_b16_8 gm_l2; /* found */
    gm_b16_8 gm_l3; /* expected */
    gm_b16_8 gm_l4; /* origin */
    GM_STACK_CHECK(&F, 304u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_b16_8 t5 = gm_l4;
    gm_b16_8 t6 = gm_l3;
    gm_tud7oovfvnf43 t7;
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 16), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 32), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 48), t5);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 64), t6);
    gm_b16_8 t8 = gm_f_format_ia6bs6h_sso7d0d((void *)NULL, cx, NULL, &t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_short_rev_uin3i2s(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_short_rev_uin3i2s F;
    gm_b16_8 gm_l0; /* rev */
    GM_STACK_CHECK_SHALLOW(&F, 137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l1;
    void * t2 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t5 = (t4 < ((uint64_t)12ULL));
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        gm_l1 = t6;
    } else {
        gm_l1 = ((uint64_t)12ULL);
    }
    uint64_t t7 = gm_l1;
    uint64_t t8 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t9 = (uintptr_t)t7;
    if (t8 > t9 || t9 > (uintptr_t)t3) gm_trap_slice(t8, t9, t3, gm_srcve55csuni8r2, 91, 43);
    uint64_t t10 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(((uint8_t *)t2 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(t10));
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_archive_info_gq6dkee(void *gm_out, void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_archive_info_gq6dkee F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l1; /* url */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 226u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t7) + 232));
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t14 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t12) + (uintptr_t)t14 * 64), 64);
                        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                        gm_b16_8 t16 = gm_l1;
                        uint8_t t17 = (gm_eq0iqiubfm7e(((uint8_t *)&t15), ((uint8_t *)&t16)));
                        if (t17) {
                            gm_t0uuhaljsf410 t18 = GM_LD(gm_t0uuhaljsf410, ((uint8_t *)&F.l4));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ti6pdj2sunpe4 *)gm_out) + 65, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ti6pdj2sunpe4 *)gm_out) + 66, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ti6pdj2sunpe4 *)gm_out) + 68, 0);
                            GM_ST(gm_t0uuhaljsf410, ((uint8_t *)&(*(gm_ti6pdj2sunpe4 *)gm_out)), t18);
                            ((uint8_t *)&(*(gm_ti6pdj2sunpe4 *)gm_out))[64] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 185, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l3;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t20;
        }
    }
gm_lb1:;
    memset(&(*(gm_ti6pdj2sunpe4 *)gm_out), 0, sizeof (*(gm_ti6pdj2sunpe4 *)gm_out));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_ti6pdj2sunpe4 gm_f_archive_info_gq6dkee_c(void * a0, gm_b16_8 a1) { gm_ti6pdj2sunpe4 gm_r; gm_f_archive_info_gq6dkee(&gm_r, a0, a1); return gm_r; }
__attribute__((aligned(4))) void gm_f_choose_9ee155u(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_choose_9ee155u F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l3; /* reqs */
    uint8_t gm_l5; /* reuse */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l12; /* dep */
    gm_b16_8 gm_l13; /* url */
    GM_STACK_CHECK(&F, 1572u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tgi1k2malmpgi gm_l15;
    gm_tqetrgo0q24b5 gm_l16;
    gm_trqfvmjtt4sij gm_l17;
    uint8_t gm_l18;
    gm_tl572d7579hns gm_l19;
    gm_tcmp1j2cnqi8i gm_l20;
    gm_tmfqp43enl3pa gm_l21;
    {
        {
            {
                void * t16 = gm_l0;
                void * t17 = (void *)(((uint8_t *)t16) + 312);
                gm_t6ok5tvcjc200 t18 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                gm_f_get_a0eoncd((void *)&gm_l15, t17, &t18);
            }
            uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l15))[56] != 0);
            if (!t19) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l15), 56);
            }
            {
                gm_t8qqrlhb610a2 t20 = GM_LD(gm_t8qqrlhb610a2, ((uint8_t *)&F.l2));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out))[0] = 0;
                GM_ST(gm_t8qqrlhb610a2, ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 8), t20);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t21 = gm_l0;
        void * t22 = (void *)(((uint8_t *)t21) + 112);
        gm_t6ok5tvcjc200 t23 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
        gm_f_get_9fn35sd((void *)&gm_l16, t22, &t23);
    }
    uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l16))[40] != 0);
    if (!t24) gm_trap("unwrap of null", gm_srcve55csuni8r2, 48, 13);
    {
        memmove(((uint8_t *)&gm_l17), ((uint8_t *)&gm_l16), 40);
    }
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
    gm_l3 = t25;
    {
        void * t26 = gm_l0;
        gm_t6ok5tvcjc200 t27 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
        gm_f_locked_entry_4693mpc((void *)&F.l4, t26, &t27);
    }
    gm_l5 = ((uint8_t)0);
    {
        {
            uint8_t t28 = (uint8_t)((((uint8_t *)&F.l4))[168] != 0);
            if (!t28) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&F.l6), ((uint8_t *)&F.l4), 168);
            }
            {
                void * t29 = gm_l0;
                uint8_t t30 = gm_f_is_refreshed_ifi7dst((void *)NULL, cx, NULL, t29, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t31 = (uint8_t)!t30;
                if (t31) {
                    gm_l5 = ((uint8_t)1);
                    gm_b16_8 t32 = gm_l3;
                    gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                    gm_b16_8 t34 = gm_f_effective_vikkdqh((void *)NULL, cx, NULL, t33);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l7 = t34;
                    gm_l8 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t35 = gm_l8;
                            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint8_t t37 = (t35 < t36);
                            if (!t37) {
                                goto gm_lb5;
                            }
                            {
                                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint64_t t40 = gm_l8;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l9), (((uint8_t *)t38) + (uintptr_t)t40 * 96), 96);
                                        }
                                        {
                                            gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 80));
                                            gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 96));
                                            uint8_t t43 = gm_f_satisfies_mlodg56((void *)NULL, cx, NULL, t41, t42, &(*(gm_toq2f2q4opoa3 *)(((uint8_t *)&F.l9) + 48)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t44 = (uint8_t)!t43;
                                            if (t44) {
                                                gm_l5 = ((uint8_t)0);
                                            }
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 54, 13);
                                }
gm_lb8:;
                            }
gm_lb7:;
                            uint64_t t45 = gm_l8;
                            uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
                            gm_l8 = t46;
                        }
                    }
gm_lb5:;
                }
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        gm_b16_8 t47;
        GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(0));
        gm_th2lqbo77pvsc t48;
        memset(&t48, 0, sizeof t48);
        gm_b16_8 t49;
        GM_ST(void *, (uint8_t *)&t49, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(0));
        GM_ST(gm_b16_8, ((uint8_t *)&F.l10 + 0), t47);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l10 + 16), t48);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l10 + 40), t49);
    }
    uint8_t t50 = gm_l5;
    if (t50) {
        uint8_t t51 = (uint8_t)((((uint8_t *)&F.l4))[168] != 0);
        if (!t51) gm_trap("unwrap of null", gm_srcve55csuni8r2, 61, 14);
        {
            memmove(((uint8_t *)&F.l11), ((uint8_t *)&F.l4), 168);
        }
        {
            gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 96));
            gm_b16_8 t53 = gm_l3;
            gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&t53));
            gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 80));
            gm_th2lqbo77pvsc t56;
            gm_f_recorded_version_lb5b4vt((void *)&t56, (void *)NULL, cx, NULL, t54, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 80));
            GM_ST(gm_b16_8, ((uint8_t *)&F.l10 + 0), t52);
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l10 + 16), t56);
            GM_ST(gm_b16_8, ((uint8_t *)&F.l10 + 40), t57);
        }
    } else {
        void * t58 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t59, gm_srcve55csuni8r2, 66, 16);
        gm_b16_8 t60 = GM_LD(gm_b16_8, ((((uint8_t *)t58) + (uintptr_t)((uint64_t)0ULL) * 96) + 16));
        gm_l12 = t60;
        void * t61 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t62, gm_srcve55csuni8r2, 67, 16);
        gm_b16_8 t63 = GM_LD(gm_b16_8, ((((uint8_t *)t61) + (uintptr_t)((uint64_t)0ULL) * 96) + 32));
        gm_l13 = t63;
        {
            {
                void * t64 = gm_l0;
                uint8_t t65 = GM_LD(uint8_t, ((((uint8_t *)t64) + 16) + 1));
                if (!t65) {
                    goto gm_lb11;
                }
                void * t66 = gm_l0;
                {
                    {
                        uint8_t t67 = (uint8_t)(((((uint8_t *)t66) + 64))[40] != 0);
                        if (t67) {
                            goto gm_lb13;
                        }
                        gm_l18 = ((uint8_t)1);
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        gm_l18 = ((uint8_t)0);
                        goto gm_lb12;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 68, 30);
                }
gm_lb12:;
                uint8_t t68 = gm_l18;
                if (!t68) {
                    goto gm_lb11;
                }
                gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)gm_clp0sh2cgr2));
                memset(&(*(gm_tmfqp43enl3pa *)gm_out), 0, sizeof (*(gm_tmfqp43enl3pa *)gm_out));
                ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 8), t69);
                goto gm_fdone;
            }
gm_lb11:;
        }
gm_lb10:;
        void * t70 = gm_l0;
        uint8_t t71 = GM_LD(uint8_t, ((((uint8_t *)t70) + 16) + 1));
        if (t71) {
            gm_b16_8 t72 = gm_l12;
            gm_b16_8 t73 = gm_l13;
            gm_t6j6smj7qoctu t74;
            GM_ST(gm_b16_8, ((uint8_t *)&t74 + 0), t72);
            GM_ST(gm_b16_8, ((uint8_t *)&t74 + 16), t73);
            gm_b16_8 t75 = gm_f_format_cvqjb45((void *)NULL, cx, NULL, &t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
            memset(&(*(gm_tmfqp43enl3pa *)gm_out), 0, sizeof (*(gm_tmfqp43enl3pa *)gm_out));
            ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 8), t76);
            goto gm_fdone;
        }
        void * t77 = gm_l0;
        uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)t77) + 16));
        if (t78) {
            gm_b16_8 t79 = gm_l12;
            gm_b16_8 t80 = gm_l13;
            gm_t6j6smj7qoctu t81;
            GM_ST(gm_b16_8, ((uint8_t *)&t81 + 0), t79);
            GM_ST(gm_b16_8, ((uint8_t *)&t81 + 16), t80);
            gm_b16_8 t82 = gm_f_format_ajecpf6((void *)NULL, cx, NULL, &t81);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&t82));
            memset(&(*(gm_tmfqp43enl3pa *)gm_out), 0, sizeof (*(gm_tmfqp43enl3pa *)gm_out));
            ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 8), t83);
            goto gm_fdone;
        }
        {
            void * t84 = gm_l0;
            gm_t6ok5tvcjc200 t85 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
            gm_f_mirror_8u3u6oe((void *)&gm_l19, (void *)NULL, cx, NULL, t84, &t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t86 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
        if (t86) {
        } else {
            gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l19) + 8));
            memset(&(*(gm_tmfqp43enl3pa *)gm_out), 0, sizeof (*(gm_tmfqp43enl3pa *)gm_out));
            ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 8), t87);
            goto gm_fdone;
        }
        {
            void * t88 = gm_l0;
            gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)a1));
            gm_f_refs_of_jfglrbh((void *)&gm_l20, t88, t89);
        }
        uint8_t t90 = (uint8_t)((((uint8_t *)&gm_l20))[104] != 0);
        if (!t90) gm_trap("unwrap of null", gm_srcve55csuni8r2, 84, 17);
        {
            memmove(((uint8_t *)&F.l14), ((uint8_t *)&gm_l20), 104);
        }
        {
            gm_b16_8 t91 = gm_l13;
            gm_b16_8 t92 = gm_l3;
            gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&t92));
            void * t94 = (void *)((uint8_t *)&F.l14);
            void * t95 = gm_l0;
            void * t96 = (void *)(((uint8_t *)t95) + 48);
            gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)a1));
            gm_b16_8 t98 = gm_f_db_tssgvk0((void *)NULL, cx, NULL, t96, t97);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_f_pick_ronijl9((void *)&gm_l21, (void *)NULL, cx, NULL, t91, t93, t94, t98);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t99 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
        if (t99) {
        } else {
            gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l21) + 8));
            memset(&(*(gm_tmfqp43enl3pa *)gm_out), 0, sizeof (*(gm_tmfqp43enl3pa *)gm_out));
            ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 8), t100);
            goto gm_fdone;
        }
        {
            memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l21) + 8), 56);
        }
    }
    {
        void * t101 = gm_l0;
        void * t102 = (void *)(((uint8_t *)t101) + 312);
        gm_b0_1 t103 = gm_f_put_4eaoh8f((void *)NULL, cx, NULL, t102, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), &(*(gm_t8qqrlhb610a2 *)((uint8_t *)&F.l10)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_t8qqrlhb610a2 t104 = GM_LD(gm_t8qqrlhb610a2, ((uint8_t *)&F.l10));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out))[0] = 0;
        GM_ST(gm_t8qqrlhb610a2, ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 8), t104);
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
__attribute__((aligned(4))) void gm_f_choose_9ee155u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_choose_9ee155u F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l3; /* reqs */
    uint8_t gm_l5; /* reuse */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l12; /* dep */
    gm_b16_8 gm_l13; /* url */
    GM_STACK_CHECK(&F, 1572u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tgi1k2malmpgi gm_l15;
    gm_tqetrgo0q24b5 gm_l16;
    gm_trqfvmjtt4sij gm_l17;
    uint8_t gm_l18;
    gm_tl572d7579hns gm_l19;
    gm_tcmp1j2cnqi8i gm_l20;
    gm_tmfqp43enl3pa gm_l21;
    {
        {
            {
                void * t16 = gm_l0;
                void * t17 = (void *)(((uint8_t *)t16) + 312);
                gm_t6ok5tvcjc200 t18 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                gm_f_get_a0eoncd((void *)&gm_l15, t17, &t18);
            }
            uint8_t t19 = (uint8_t)((((uint8_t *)&gm_l15))[56] != 0);
            if (!t19) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l15), 56);
            }
            {
                gm_t8qqrlhb610a2 t20 = GM_LD(gm_t8qqrlhb610a2, ((uint8_t *)&F.l2));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out))[0] = 0;
                GM_ST(gm_t8qqrlhb610a2, ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 8), t20);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t21 = gm_l0;
        void * t22 = (void *)(((uint8_t *)t21) + 112);
        gm_t6ok5tvcjc200 t23 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
        gm_f_get_9fn35sd((void *)&gm_l16, t22, &t23);
    }
    uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l16))[40] != 0);
    if (!t24) gm_trap("unwrap of null", gm_srcve55csuni8r2, 48, 13);
    {
        memmove(((uint8_t *)&gm_l17), ((uint8_t *)&gm_l16), 40);
    }
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
    gm_l3 = t25;
    {
        void * t26 = gm_l0;
        gm_t6ok5tvcjc200 t27 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
        gm_f_locked_entry_4693mpc((void *)&F.l4, t26, &t27);
    }
    gm_l5 = ((uint8_t)0);
    {
        {
            uint8_t t28 = (uint8_t)((((uint8_t *)&F.l4))[168] != 0);
            if (!t28) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&F.l6), ((uint8_t *)&F.l4), 168);
            }
            {
                void * t29 = gm_l0;
                uint8_t t30 = gm_f_is_refreshed_ifi7dst_sso7d0d((void *)NULL, cx, NULL, t29, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t31 = (uint8_t)!t30;
                if (t31) {
                    gm_l5 = ((uint8_t)1);
                    gm_b16_8 t32 = gm_l3;
                    gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                    gm_b16_8 t34 = gm_f_effective_vikkdqh_sso7d0d((void *)NULL, cx, NULL, t33);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l7 = t34;
                    gm_l8 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t35 = gm_l8;
                            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint8_t t37 = (t35 < t36);
                            if (!t37) {
                                goto gm_lb5;
                            }
                            {
                                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint64_t t40 = gm_l8;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l9), (((uint8_t *)t38) + (uintptr_t)t40 * 96), 96);
                                        }
                                        {
                                            gm_b16_8 t41 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 80));
                                            gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 96));
                                            uint8_t t43 = gm_f_satisfies_mlodg56_sso7d0d((void *)NULL, cx, NULL, t41, t42, &(*(gm_toq2f2q4opoa3 *)(((uint8_t *)&F.l9) + 48)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t44 = (uint8_t)!t43;
                                            if (t44) {
                                                gm_l5 = ((uint8_t)0);
                                            }
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 54, 13);
                                }
gm_lb8:;
                            }
gm_lb7:;
                            uint64_t t45 = gm_l8;
                            uint64_t t46 = (uint64_t)((uint64_t)t45 + (uint64_t)((uint64_t)1ULL));
                            gm_l8 = t46;
                        }
                    }
gm_lb5:;
                }
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        gm_b16_8 t47;
        GM_ST(void *, (uint8_t *)&t47, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(0));
        gm_th2lqbo77pvsc t48;
        memset(&t48, 0, sizeof t48);
        gm_b16_8 t49;
        GM_ST(void *, (uint8_t *)&t49, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(0));
        GM_ST(gm_b16_8, ((uint8_t *)&F.l10 + 0), t47);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l10 + 16), t48);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l10 + 40), t49);
    }
    uint8_t t50 = gm_l5;
    if (t50) {
        uint8_t t51 = (uint8_t)((((uint8_t *)&F.l4))[168] != 0);
        if (!t51) gm_trap("unwrap of null", gm_srcve55csuni8r2, 61, 14);
        {
            memmove(((uint8_t *)&F.l11), ((uint8_t *)&F.l4), 168);
        }
        {
            gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 96));
            gm_b16_8 t53 = gm_l3;
            gm_b16_8 t54 = GM_LD(gm_b16_8, ((uint8_t *)&t53));
            gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 80));
            gm_th2lqbo77pvsc t56;
            gm_f_recorded_version_lb5b4vt_sso7d0d((void *)&t56, (void *)NULL, cx, NULL, t54, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 80));
            GM_ST(gm_b16_8, ((uint8_t *)&F.l10 + 0), t52);
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l10 + 16), t56);
            GM_ST(gm_b16_8, ((uint8_t *)&F.l10 + 40), t57);
        }
    } else {
        void * t58 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t59)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t59, gm_srcve55csuni8r2, 66, 16);
        gm_b16_8 t60 = GM_LD(gm_b16_8, ((((uint8_t *)t58) + (uintptr_t)((uint64_t)0ULL) * 96) + 16));
        gm_l12 = t60;
        void * t61 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t62, gm_srcve55csuni8r2, 67, 16);
        gm_b16_8 t63 = GM_LD(gm_b16_8, ((((uint8_t *)t61) + (uintptr_t)((uint64_t)0ULL) * 96) + 32));
        gm_l13 = t63;
        {
            {
                void * t64 = gm_l0;
                uint8_t t65 = GM_LD(uint8_t, ((((uint8_t *)t64) + 16) + 1));
                if (!t65) {
                    goto gm_lb11;
                }
                void * t66 = gm_l0;
                {
                    {
                        uint8_t t67 = (uint8_t)(((((uint8_t *)t66) + 64))[40] != 0);
                        if (t67) {
                            goto gm_lb13;
                        }
                        gm_l18 = ((uint8_t)1);
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        gm_l18 = ((uint8_t)0);
                        goto gm_lb12;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 68, 30);
                }
gm_lb12:;
                uint8_t t68 = gm_l18;
                if (!t68) {
                    goto gm_lb11;
                }
                gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)gm_clp0sh2cgr2));
                memset(&(*(gm_tmfqp43enl3pa *)gm_out), 0, sizeof (*(gm_tmfqp43enl3pa *)gm_out));
                ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 8), t69);
                goto gm_fdone;
            }
gm_lb11:;
        }
gm_lb10:;
        void * t70 = gm_l0;
        uint8_t t71 = GM_LD(uint8_t, ((((uint8_t *)t70) + 16) + 1));
        if (t71) {
            gm_b16_8 t72 = gm_l12;
            gm_b16_8 t73 = gm_l13;
            gm_t6j6smj7qoctu t74;
            GM_ST(gm_b16_8, ((uint8_t *)&t74 + 0), t72);
            GM_ST(gm_b16_8, ((uint8_t *)&t74 + 16), t73);
            gm_b16_8 t75 = gm_f_format_cvqjb45_sso7d0d((void *)NULL, cx, NULL, &t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
            memset(&(*(gm_tmfqp43enl3pa *)gm_out), 0, sizeof (*(gm_tmfqp43enl3pa *)gm_out));
            ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 8), t76);
            goto gm_fdone;
        }
        void * t77 = gm_l0;
        uint8_t t78 = GM_LD(uint8_t, (((uint8_t *)t77) + 16));
        if (t78) {
            gm_b16_8 t79 = gm_l12;
            gm_b16_8 t80 = gm_l13;
            gm_t6j6smj7qoctu t81;
            GM_ST(gm_b16_8, ((uint8_t *)&t81 + 0), t79);
            GM_ST(gm_b16_8, ((uint8_t *)&t81 + 16), t80);
            gm_b16_8 t82 = gm_f_format_ajecpf6_sso7d0d((void *)NULL, cx, NULL, &t81);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&t82));
            memset(&(*(gm_tmfqp43enl3pa *)gm_out), 0, sizeof (*(gm_tmfqp43enl3pa *)gm_out));
            ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 8), t83);
            goto gm_fdone;
        }
        {
            void * t84 = gm_l0;
            gm_t6ok5tvcjc200 t85 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
            gm_f_mirror_8u3u6oe_sso7d0d((void *)&gm_l19, (void *)NULL, cx, NULL, t84, &t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t86 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
        if (t86) {
        } else {
            gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l19) + 8));
            memset(&(*(gm_tmfqp43enl3pa *)gm_out), 0, sizeof (*(gm_tmfqp43enl3pa *)gm_out));
            ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 8), t87);
            goto gm_fdone;
        }
        {
            void * t88 = gm_l0;
            gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)a1));
            gm_f_refs_of_jfglrbh((void *)&gm_l20, t88, t89);
        }
        uint8_t t90 = (uint8_t)((((uint8_t *)&gm_l20))[104] != 0);
        if (!t90) gm_trap("unwrap of null", gm_srcve55csuni8r2, 84, 17);
        {
            memmove(((uint8_t *)&F.l14), ((uint8_t *)&gm_l20), 104);
        }
        {
            gm_b16_8 t91 = gm_l13;
            gm_b16_8 t92 = gm_l3;
            gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&t92));
            void * t94 = (void *)((uint8_t *)&F.l14);
            void * t95 = gm_l0;
            void * t96 = (void *)(((uint8_t *)t95) + 48);
            gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)a1));
            gm_b16_8 t98 = gm_f_db_tssgvk0_sso7d0d((void *)NULL, cx, NULL, t96, t97);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_f_pick_ronijl9_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t91, t93, t94, t98);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t99 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
        if (t99) {
        } else {
            gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l21) + 8));
            memset(&(*(gm_tmfqp43enl3pa *)gm_out), 0, sizeof (*(gm_tmfqp43enl3pa *)gm_out));
            ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 8), t100);
            goto gm_fdone;
        }
        {
            memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l21) + 8), 56);
        }
    }
    {
        void * t101 = gm_l0;
        void * t102 = (void *)(((uint8_t *)t101) + 312);
        gm_b0_1 t103 = gm_f_put_4eaoh8f_sso7d0d((void *)NULL, cx, NULL, t102, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), &(*(gm_t8qqrlhb610a2 *)((uint8_t *)&F.l10)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_t8qqrlhb610a2 t104 = GM_LD(gm_t8qqrlhb610a2, ((uint8_t *)&F.l10));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out))[0] = 0;
        GM_ST(gm_t8qqrlhb610a2, ((uint8_t *)&(*(gm_tmfqp43enl3pa *)gm_out) + 8), t104);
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
__attribute__((aligned(4))) void gm_f_ensure_archive_70kh53q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_ensure_archive_70kh53q F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l1; /* dep */
    gm_b16_8 gm_l4; /* h */
    gm_b16_8 gm_l5; /* lock_key */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_th2lqbo77pvsc gm_l11; /* locked_hash */
    gm_b16_8 gm_l13; /* a */
    gm_th2lqbo77pvsc gm_l14; /* expected_hash */
    gm_b16_8 gm_l15; /* origin */
    gm_b16_8 gm_l16; /* h */
    gm_b16_8 gm_l17; /* h */
    gm_th2lqbo77pvsc gm_l18; /* locked_sum */
    gm_b16_8 gm_l20; /* h */
    gm_b16_8 gm_l21; /* h */
    gm_b16_8 gm_l22; /* dest */
    gm_t6j6smj7qoctu gm_l24; /* dl */
    gm_b16_8 gm_l25; /* h */
    gm_b16_8 gm_l26; /* dest */
    gm_b16_8 gm_l27; /* e */
    gm_b16_8 gm_l28; /* e */
    gm_b16_8 gm_l29; /* sum */
    gm_b16_8 gm_l30; /* l */
    gm_b16_8 gm_l31; /* dir */
    GM_STACK_CHECK(&F, 3708u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_ti6pdj2sunpe4 gm_l34;
    gm_b16_8 gm_l35;
    gm_th2lqbo77pvsc gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    gm_tq6bq450l0idg gm_l39;
    gm_t22b1ebhvur5a gm_l40;
    gm_tl572d7579hns gm_l41;
    gm_t3ujhu6qph7de gm_l42;
    gm_th2lqbo77pvsc gm_l43;
    gm_tq6bq450l0idg gm_l44;
    {
        {
            {
                {
                    {
                        void * t42 = gm_l0;
                        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                        gm_f_archive_info_gq6dkee((void *)&gm_l34, t42, t43);
                    }
                    uint8_t t44 = (uint8_t)((((uint8_t *)&gm_l34))[64] != 0);
                    if (!t44) {
                        goto gm_lb3;
                    }
                    {
                        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l34), 64);
                    }
                    {
                        {
                            uint8_t t45 = (uint8_t)(((((uint8_t *)a2) + 16))[16] != 0);
                            if (!t45) {
                                goto gm_lb5;
                            }
                            gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)a2) + 16));
                            gm_l4 = t46;
                            gm_b16_8 t47 = gm_l4;
                            gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 16));
                            uint8_t t49 = (!gm_eq0iqiubfm7e(((uint8_t *)&t47), ((uint8_t *)&t48)));
                            if (t49) {
                                gm_b16_8 t50 = gm_l1;
                                gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                                gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 16));
                                gm_b16_8 t53 = gm_l4;
                                gm_b16_8 t54;
                                GM_ST(void *, (uint8_t *)&t54, (void *)(gm_se24c7hpp401n));
                                GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(10));
                                gm_b16_8 t55 = gm_f_sha_mismatch_lq7bp8e((void *)NULL, cx, NULL, t50, t51, t52, t53, t54);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
                                ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t55);
                                goto gm_fdone;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                    }
gm_lb4:;
                    {
                        gm_t0uuhaljsf410 t56 = GM_LD(gm_t0uuhaljsf410, ((uint8_t *)&F.l3));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 0;
                        GM_ST(gm_t0uuhaljsf410, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t56);
                        goto gm_fdone;
                    }
                }
gm_lb3:;
            }
gm_lb2:;
            gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            gm_tnpifv20irnph t58;
            GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t57);
            gm_b16_8 t59 = gm_f_format_s20j3pl((void *)NULL, cx, NULL, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t59;
            memset(&F.l6, 0, sizeof F.l6);
            {
                {
                    void * t60 = gm_l0;
                    uint8_t t61 = (uint8_t)(((((uint8_t *)t60) + 64))[40] != 0);
                    if (!t61) {
                        goto gm_lb7;
                    }
                    memmove(((uint8_t *)&F.l7), (((uint8_t *)t60) + 64), 40);
                    gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                    gm_l8 = t62;
                    gm_l9 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t63 = gm_l9;
                            uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint8_t t65 = (t63 < t64);
                            if (!t65) {
                                goto gm_lb8;
                            }
                            {
                                void * t66 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t68 = gm_l9;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l10), (((uint8_t *)t66) + (uintptr_t)t68 * 168), 168);
                                        gm_b16_8 t69 = GM_LD(gm_b16_8, (((uint8_t *)&F.l10) + 16));
                                        gm_b16_8 t70 = gm_l5;
                                        gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
                                        uint8_t t72 = (gm_eq0iqiubfm7e(((uint8_t *)&t69), ((uint8_t *)&t71)));
                                        if (t72) {
                                            gm_ts1nru0t7g7aj t73 = GM_LD(gm_ts1nru0t7g7aj, ((uint8_t *)&F.l10));
                                            GM_ST(uint8_t, (uint8_t *)&F.l6 + 169, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.l6 + 170, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.l6 + 172, 0);
                                            GM_ST(gm_ts1nru0t7g7aj, ((uint8_t *)&F.l6), t73);
                                            ((uint8_t *)&F.l6)[168] = 1;
                                        }
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 203, 9);
                                }
gm_lb11:;
                            }
gm_lb10:;
                            uint64_t t74 = gm_l9;
                            uint64_t t75 = (uint64_t)((uint64_t)t74 + (uint64_t)((uint64_t)1ULL));
                            gm_l9 = t75;
                        }
                    }
gm_lb8:;
                    goto gm_lb6;
                }
gm_lb7:;
            }
gm_lb6:;
        }
        {
            memset(&gm_l11, 0, sizeof gm_l11);
            {
                {
                    uint8_t t76 = (uint8_t)((((uint8_t *)&F.l6))[168] != 0);
                    if (!t76) {
                        goto gm_lb14;
                    }
                    memmove(((uint8_t *)&F.l12), ((uint8_t *)&F.l6), 168);
                    {
                        {
                            uint8_t t77 = (uint8_t)(((((uint8_t *)&F.l12) + 112))[16] != 0);
                            if (!t77) {
                                goto gm_lb16;
                            }
                            gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)&F.l12) + 112));
                            gm_l13 = t78;
                            {
                                gm_b16_8 t79 = gm_l13;
                                gm_b16_8 t80;
                                GM_ST(void *, (uint8_t *)&t80, (void *)(gm_son0j0k0t10ro));
                                GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(7));
                                gm_f_strip_prefix_b4949s8((void *)&gm_l36, t79, t80);
                            }
                            uint8_t t81 = (uint8_t)((((uint8_t *)&gm_l36))[16] != 0);
                            if (t81) {
                                gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l36));
                                gm_l35 = t82;
                            } else {
                                gm_b16_8 t83 = gm_l13;
                                gm_l35 = t83;
                            }
                            {
                                gm_b16_8 t84 = gm_l35;
                                GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t84);
                                ((uint8_t *)&gm_l11)[16] = 1;
                            }
                            goto gm_lb15;
                        }
gm_lb16:;
                    }
gm_lb15:;
                    goto gm_lb13;
                }
gm_lb14:;
            }
gm_lb13:;
            memset(&gm_l14, 0, sizeof gm_l14);
            gm_b16_8 t85;
            GM_ST(void *, (uint8_t *)&t85, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t85 + 8, (uintptr_t)(0));
            gm_l15 = t85;
            {
                {
                    uint8_t t86 = (uint8_t)(((((uint8_t *)a2) + 16))[16] != 0);
                    if (!t86) {
                        goto gm_lb18;
                    }
                    gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)a2) + 16));
                    gm_l16 = t87;
                    gm_b16_8 t88 = gm_l16;
                    GM_ST(uint8_t, (uint8_t *)&gm_l14 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l14 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l14 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l14), t88);
                    ((uint8_t *)&gm_l14)[16] = 1;
                    gm_b16_8 t89;
                    GM_ST(void *, (uint8_t *)&t89, (void *)(gm_se24c7hpp401n));
                    GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(10));
                    gm_l15 = t89;
                    goto gm_lb17;
                }
gm_lb18:;
                {
                    {
                        uint8_t t90 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
                        if (!t90) {
                            goto gm_lb20;
                        }
                        gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
                        gm_l17 = t91;
                        gm_b16_8 t92 = gm_l17;
                        GM_ST(uint8_t, (uint8_t *)&gm_l14 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l14 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l14 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l14), t92);
                        ((uint8_t *)&gm_l14)[16] = 1;
                        gm_b16_8 t93;
                        GM_ST(void *, (uint8_t *)&t93, (void *)(gm_sgib96mf5meqv));
                        GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(10));
                        gm_l15 = t93;
                        goto gm_lb19;
                    }
gm_lb20:;
                }
gm_lb19:;
            }
gm_lb17:;
            memset(&gm_l18, 0, sizeof gm_l18);
            {
                {
                    uint8_t t94 = (uint8_t)((((uint8_t *)&F.l6))[168] != 0);
                    if (!t94) {
                        goto gm_lb22;
                    }
                    memmove(((uint8_t *)&F.l19), ((uint8_t *)&F.l6), 168);
                    {
                        {
                            uint8_t t95 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                            if (!t95) {
                                goto gm_lb24;
                            }
                            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                            gm_l20 = t96;
                            {
                                gm_b16_8 t97 = gm_l20;
                                gm_tnpifv20irnph t98;
                                GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t97);
                                gm_th2lqbo77pvsc t99 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l19) + 112));
                                gm_b16_8 t100 = gm_f_format_9di2rrs((void *)NULL, cx, NULL, t98);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&t100));
                                gm_th2lqbo77pvsc t102;
                                GM_ST(uint8_t, (uint8_t *)&t102 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t102 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t102 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t102), t101);
                                ((uint8_t *)&t102)[16] = 1;
                                uint8_t t103 = (gm_eq0ogca82g1f(((uint8_t *)&t99), ((uint8_t *)&t102)));
                                if (t103) {
                                    gm_b16_8 t104 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 136));
                                    GM_ST(uint8_t, (uint8_t *)&gm_l18 + 17, 0);
                                    GM_ST(uint16_t, (uint8_t *)&gm_l18 + 18, 0);
                                    GM_ST(uint32_t, (uint8_t *)&gm_l18 + 20, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l18), t104);
                                    ((uint8_t *)&gm_l18)[16] = 1;
                                }
                            }
                            goto gm_lb23;
                        }
gm_lb24:;
                    }
gm_lb23:;
                    goto gm_lb21;
                }
gm_lb22:;
            }
gm_lb21:;
        }
        {
            {
                {
                    void * t105 = gm_l0;
                    uint8_t t106 = GM_LD(uint8_t, ((((uint8_t *)t105) + 16) + 1));
                    if (!t106) {
                        goto gm_lb26;
                    }
                    {
                        {
                            uint8_t t107 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
                            if (t107) {
                                goto gm_lb28;
                            }
                            gm_l37 = ((uint8_t)1);
                            goto gm_lb27;
                        }
gm_lb28:;
                        {
                            gm_l37 = ((uint8_t)0);
                            goto gm_lb27;
                        }
gm_lb29:;
                        gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 228, 26);
                    }
gm_lb27:;
                    uint8_t t108 = gm_l37;
                    if (!t108) {
                        goto gm_lb26;
                    }
                    void * t109 = gm_l0;
                    {
                        {
                            uint8_t t110 = (uint8_t)(((((uint8_t *)t109) + 64))[40] != 0);
                            if (t110) {
                                goto gm_lb31;
                            }
                            gm_l38 = ((uint8_t)1);
                            goto gm_lb30;
                        }
gm_lb31:;
                        {
                            gm_l38 = ((uint8_t)0);
                            goto gm_lb30;
                        }
gm_lb32:;
                        gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 229, 12);
                    }
gm_lb30:;
                    uint8_t t111 = gm_l38;
                    if (t111) {
                        gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)gm_clp0sh2cgr2));
                        memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
                        ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t112);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t113 = gm_l1;
                        gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                        gm_t6j6smj7qoctu t115;
                        GM_ST(gm_b16_8, ((uint8_t *)&t115 + 0), t113);
                        GM_ST(gm_b16_8, ((uint8_t *)&t115 + 16), t114);
                        gm_b16_8 t116 = gm_f_format_cvqjb45((void *)NULL, cx, NULL, &t115);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t117 = GM_LD(gm_b16_8, ((uint8_t *)&t116));
                        memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
                        ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t117);
                        goto gm_fdone;
                    }
                }
gm_lb26:;
            }
gm_lb25:;
            {
                {
                    uint8_t t118 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                    if (!t118) {
                        goto gm_lb34;
                    }
                    gm_b16_8 t119 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                    gm_l21 = t119;
                    void * t120 = gm_l0;
                    void * t121 = (void *)(((uint8_t *)t120) + 48);
                    gm_b16_8 t122 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    gm_b16_8 t123 = gm_l21;
                    gm_b16_8 t124 = gm_f_archive_dir_srvvp3g((void *)NULL, cx, NULL, t121, t122, t123);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t124;
                    gm_b16_8 t125 = gm_l22;
                    uint8_t t126 = gm_f_is_dir_2kkkskr((void *)NULL, cx, NULL, t125);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t126) {
                        gm_b16_8 t127 = gm_l22;
                        gm_b0_1 t128 = gm_f_mark_used_5dtkpil((void *)NULL, cx, NULL, t127);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            gm_b16_8 t129 = gm_l1;
                            gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                            gm_b16_8 t131 = gm_l21;
                            gm_b16_8 t132 = gm_l22;
                            gm_th2lqbo77pvsc t133 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l18));
                            gm_f_summarize_archive_cicsplu((void *)&gm_l39, (void *)NULL, cx, NULL, t129, t130, t131, t132, &t133);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t134 = (uint8_t)!((((uint8_t *)&gm_l39))[0] != 0);
                        if (t134) {
                        } else {
                            gm_b16_8 t135 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l39) + 8));
                            memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
                            ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t135);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l23), (((uint8_t *)&gm_l39) + 8), 64);
                        }
                        {
                            void * t136 = gm_l0;
                            void * t137 = (void *)(((uint8_t *)t136) + 232);
                            gm_b0_1 t138 = gm_f_push_mt615h0((void *)NULL, cx, NULL, t137, &(*(gm_t0uuhaljsf410 *)((uint8_t *)&F.l23)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            gm_t0uuhaljsf410 t139 = GM_LD(gm_t0uuhaljsf410, ((uint8_t *)&F.l23));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 0;
                            GM_ST(gm_t0uuhaljsf410, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t139);
                            goto gm_fdone;
                        }
                    }
                    goto gm_lb33;
                }
gm_lb34:;
            }
gm_lb33:;
        }
        {
            void * t140 = gm_l0;
            uint8_t t141 = GM_LD(uint8_t, (((uint8_t *)t140) + 16));
            if (t141) {
                gm_b16_8 t142 = gm_l1;
                gm_b16_8 t143 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                gm_t6j6smj7qoctu t144;
                GM_ST(gm_b16_8, ((uint8_t *)&t144 + 0), t142);
                GM_ST(gm_b16_8, ((uint8_t *)&t144 + 16), t143);
                gm_b16_8 t145 = gm_f_format_g1540jg((void *)NULL, cx, NULL, &t144);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&t145));
                memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
                ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t146);
                goto gm_fdone;
            }
            gm_b16_8 t147 = gm_l1;
            gm_b16_8 t148 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            if (gm_pf454qfrpt6r(cx, gm_s5ujsjbtr77bt, 13, gm_srcve55csuni8r2, 248, 5)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t147) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t147)), GM_LD(uintptr_t, ((uint8_t *)&t147) + 8), gm_srcve55csuni8r2, 248, 5))) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_sp02qqgucmpt7, 2, gm_srcve55csuni8r2, 248, 5)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t148) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t148)), GM_LD(uintptr_t, ((uint8_t *)&t148) + 8), gm_srcve55csuni8r2, 248, 5))) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_ssv5povjldd7c, 2, gm_srcve55csuni8r2, 248, 5)) {
                goto gm_lad;
            }
            gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            void * t150 = gm_l0;
            void * t151 = (void *)(((uint8_t *)t150) + 48);
            gm_b16_8 t152 = gm_f_downloads_vdenqu5((void *)NULL, cx, NULL, t151);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_f_download_eek737p((void *)&gm_l40, (void *)NULL, cx, NULL, t149, t152);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t153 = (uint8_t)!((((uint8_t *)&gm_l40))[0] != 0);
            if (t153) {
            } else {
                gm_b16_8 t154 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l40) + 8));
                memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
                ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t154);
                goto gm_fdone;
            }
            memmove(((uint8_t *)&gm_l24), (((uint8_t *)&gm_l40) + 8), 32);
            {
                {
                    uint8_t t155 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                    if (!t155) {
                        goto gm_lb37;
                    }
                    gm_b16_8 t156 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                    gm_l25 = t156;
                    gm_b16_8 t157 = gm_l25;
                    gm_b16_8 t158 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l24) + 16));
                    uint8_t t159 = (!gm_eq0iqiubfm7e(((uint8_t *)&t157), ((uint8_t *)&t158)));
                    if (t159) {
                        gm_b16_8 t160 = gm_l1;
                        gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                        gm_b16_8 t162 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l24) + 16));
                        gm_b16_8 t163 = gm_l25;
                        gm_b16_8 t164 = gm_l15;
                        gm_b16_8 t165 = gm_f_sha_mismatch_lq7bp8e((void *)NULL, cx, NULL, t160, t161, t162, t163, t164);
                        if (gm_unw.kind) {
                            goto gm_ld41_1;
                        }
                        memset(&F.ret, 0, sizeof F.ret);
                        ((uint8_t *)&F.ret)[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&F.ret + 8), t165);
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld41_1;
                    }
                    goto gm_lb36;
                }
gm_lb37:;
            }
gm_lb36:;
            void * t166 = gm_l0;
            void * t167 = (void *)(((uint8_t *)t166) + 48);
            gm_b16_8 t168 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            gm_b16_8 t169 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l24) + 16));
            gm_b16_8 t170 = gm_f_archive_dir_srvvp3g((void *)NULL, cx, NULL, t167, t168, t169);
            if (gm_unw.kind) {
                goto gm_ld41_1;
            }
            gm_l26 = t170;
            gm_b16_8 t171 = gm_l26;
            uint8_t t172 = gm_f_is_dir_2kkkskr((void *)NULL, cx, NULL, t171);
            if (gm_unw.kind) {
                goto gm_ld41_1;
            }
            uint8_t t173 = (uint8_t)!t172;
            if (t173) {
                {
                    gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
                    gm_b16_8 t175 = gm_l26;
                    gm_f_unpack_eb2aboi((void *)&gm_l41, (void *)NULL, cx, NULL, t174, t175);
                    if (gm_unw.kind) {
                        goto gm_ld41_1;
                    }
                }
                uint8_t t176 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                if (t176) {
                } else {
                    gm_b16_8 t177 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l41) + 8));
                    gm_l27 = t177;
                    {
                        gm_b16_8 t178 = gm_l1;
                        gm_b16_8 t179 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                        gm_b16_8 t180 = gm_l27;
                        gm_tfeab279c16rr t181;
                        GM_ST(gm_b16_8, ((uint8_t *)&t181 + 0), t178);
                        GM_ST(gm_b16_8, ((uint8_t *)&t181 + 16), t179);
                        GM_ST(gm_b16_8, ((uint8_t *)&t181 + 32), t180);
                        gm_b16_8 t182 = gm_f_format_mv68p71((void *)NULL, cx, NULL, &t181);
                        if (gm_unw.kind) {
                            goto gm_ld41_1;
                        }
                        gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&t182));
                        memset(&F.ret, 0, sizeof F.ret);
                        ((uint8_t *)&F.ret)[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&F.ret + 8), t183);
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld41_1;
                    }
                }
                {
                    gm_b16_8 t184 = gm_l26;
                    gm_f_tree_checksum_k6o2imm((void *)&gm_l42, (void *)NULL, cx, NULL, t184);
                    if (gm_unw.kind) {
                        goto gm_ld41_1;
                    }
                }
                uint8_t t185 = (uint8_t)!((((uint8_t *)&gm_l42))[0] != 0);
                if (t185) {
                    gm_b16_8 t186 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l42) + 8));
                    gm_l29 = t186;
                } else {
                    gm_b16_8 t187 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l42) + 8));
                    gm_l28 = t187;
                    gm_b16_8 t188 = gm_l26;
                    gm_ttln0d0hd70en t189 = gm_f_remove_tree_rp98g1s((void *)NULL, cx, NULL, t188);
                    if (gm_unw.kind) {
                        goto gm_ld41_1;
                    }
                    {
                        gm_b16_8 t190 = gm_l1;
                        gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                        gm_b16_8 t192 = gm_l28;
                        gm_tfeab279c16rr t193;
                        GM_ST(gm_b16_8, ((uint8_t *)&t193 + 0), t190);
                        GM_ST(gm_b16_8, ((uint8_t *)&t193 + 16), t191);
                        GM_ST(gm_b16_8, ((uint8_t *)&t193 + 32), t192);
                        gm_b16_8 t194 = gm_f_format_mv68p71((void *)NULL, cx, NULL, &t193);
                        if (gm_unw.kind) {
                            goto gm_ld41_1;
                        }
                        gm_b16_8 t195 = GM_LD(gm_b16_8, ((uint8_t *)&t194));
                        memset(&F.ret, 0, sizeof F.ret);
                        ((uint8_t *)&F.ret)[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&F.ret + 8), t195);
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld41_1;
                    }
                }
                {
                    {
                        uint8_t t196 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
                        if (!t196) {
                            goto gm_lb39;
                        }
                        gm_b16_8 t197 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                        gm_l30 = t197;
                        gm_b16_8 t198 = gm_l30;
                        gm_b16_8 t199 = gm_l29;
                        uint8_t t200 = (!gm_eq0iqiubfm7e(((uint8_t *)&t198), ((uint8_t *)&t199)));
                        if (t200) {
                            gm_b16_8 t201 = gm_l26;
                            gm_ttln0d0hd70en t202 = gm_f_remove_tree_rp98g1s((void *)NULL, cx, NULL, t201);
                            if (gm_unw.kind) {
                                goto gm_ld41_1;
                            }
                            {
                                gm_b16_8 t203 = gm_l1;
                                gm_b16_8 t204 = gm_l30;
                                gm_b16_8 t205 = gm_l29;
                                gm_tfeab279c16rr t206;
                                GM_ST(gm_b16_8, ((uint8_t *)&t206 + 0), t203);
                                GM_ST(gm_b16_8, ((uint8_t *)&t206 + 16), t204);
                                GM_ST(gm_b16_8, ((uint8_t *)&t206 + 32), t205);
                                gm_b16_8 t207 = gm_f_format_vakr6l2((void *)NULL, cx, NULL, &t206);
                                if (gm_unw.kind) {
                                    goto gm_ld41_1;
                                }
                                gm_b16_8 t208 = GM_LD(gm_b16_8, ((uint8_t *)&t207));
                                memset(&F.ret, 0, sizeof F.ret);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&F.ret + 8), t208);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld41_1;
                            }
                        }
                        goto gm_lb38;
                    }
gm_lb39:;
                }
gm_lb38:;
                gm_b16_8 t209 = gm_l26;
                gm_b0_1 t210 = gm_f_make_read_only_a29eok8((void *)NULL, cx, NULL, t209);
                if (gm_unw.kind) {
                    goto gm_ld41_1;
                }
                gm_b16_8 t211 = gm_l26;
                gm_b0_1 t212 = gm_f_mark_used_5dtkpil((void *)NULL, cx, NULL, t211);
                if (gm_unw.kind) {
                    goto gm_ld41_1;
                }
                {
                    gm_b16_8 t213 = gm_l26;
                    gm_f_canonicalize_epo7cln((void *)&gm_l43, (void *)NULL, cx, NULL, t213);
                    if (gm_unw.kind) {
                        goto gm_ld41_1;
                    }
                }
                uint8_t t214 = (uint8_t)((((uint8_t *)&gm_l43))[16] != 0);
                if (t214) {
                    gm_b16_8 t215 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l43));
                    gm_l31 = t215;
                } else {
                    gm_b16_8 t216 = gm_l26;
                    gm_tnpifv20irnph t217;
                    GM_ST(gm_b16_8, ((uint8_t *)&t217 + 0), t216);
                    gm_b16_8 t218 = gm_f_format_bpl33sh((void *)NULL, cx, NULL, t217);
                    if (gm_unw.kind) {
                        goto gm_ld41_1;
                    }
                    gm_b16_8 t219 = GM_LD(gm_b16_8, ((uint8_t *)&t218));
                    memset(&F.ret, 0, sizeof F.ret);
                    ((uint8_t *)&F.ret)[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&F.ret + 8), t219);
                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                    goto gm_ld41_1;
                }
                {
                    gm_b16_8 t220 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    gm_b16_8 t221 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l24) + 16));
                    gm_b16_8 t222 = gm_l31;
                    gm_b16_8 t223 = gm_l29;
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l32 + 0), t220);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l32 + 16), t221);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l32 + 32), t222);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l32 + 48), t223);
                }
                {
                    void * t224 = gm_l0;
                    void * t225 = (void *)(((uint8_t *)t224) + 232);
                    gm_b0_1 t226 = gm_f_push_mt615h0((void *)NULL, cx, NULL, t225, &(*(gm_t0uuhaljsf410 *)((uint8_t *)&F.l32)));
                    if (gm_unw.kind) {
                        goto gm_ld41_1;
                    }
                }
                {
                    gm_t0uuhaljsf410 t227 = GM_LD(gm_t0uuhaljsf410, ((uint8_t *)&F.l32));
                    GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                    ((uint8_t *)&F.ret)[0] = 0;
                    GM_ST(gm_t0uuhaljsf410, ((uint8_t *)&F.ret + 8), t227);
                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                    goto gm_ld41_1;
                }
            }
        }
        {
            gm_b16_8 t228 = gm_l26;
            gm_b0_1 t229 = gm_f_mark_used_5dtkpil((void *)NULL, cx, NULL, t228);
            if (gm_unw.kind) {
                goto gm_ld41_1;
            }
            gm_b16_8 t230 = gm_l1;
            gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            gm_b16_8 t232 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l24) + 16));
            gm_b16_8 t233 = gm_l26;
            gm_th2lqbo77pvsc t234 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l18));
            gm_f_summarize_archive_cicsplu((void *)&gm_l44, (void *)NULL, cx, NULL, t230, t231, t232, t233, &t234);
            if (gm_unw.kind) {
                goto gm_ld41_1;
            }
            uint8_t t235 = (uint8_t)!((((uint8_t *)&gm_l44))[0] != 0);
            if (t235) {
            } else {
                gm_b16_8 t236 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l44) + 8));
                memset(&F.ret, 0, sizeof F.ret);
                ((uint8_t *)&F.ret)[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&F.ret + 8), t236);
                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                goto gm_ld41_1;
            }
            memmove(((uint8_t *)&F.l33), (((uint8_t *)&gm_l44) + 8), 64);
            void * t237 = gm_l0;
            void * t238 = (void *)(((uint8_t *)t237) + 232);
            gm_b0_1 t239 = gm_f_push_mt615h0((void *)NULL, cx, NULL, t238, &(*(gm_t0uuhaljsf410 *)((uint8_t *)&F.l33)));
            if (gm_unw.kind) {
                goto gm_ld41_1;
            }
            gm_t0uuhaljsf410 t240 = GM_LD(gm_t0uuhaljsf410, ((uint8_t *)&F.l33));
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 0;
            GM_ST(gm_t0uuhaljsf410, ((uint8_t *)&F.ret + 8), t240);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld41_1;
        }
    }
    {
        {
            gm_t2cmv53p8kr8d t242 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
            gm_t2cmv53p8kr8d t243 = t242;
            gm_node wn244 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t243, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
            gm_b0_1 t247 = gm_f_discard_bdpju80_sb9n84p((void *)NULL, (&wn244), NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)&gm_l24)));
        }
gm_lb241:;
we245:;
    }
    goto gm_ls248;
gm_ld41_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        {
            gm_t2cmv53p8kr8d t250 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
            gm_t2cmv53p8kr8d t251 = t250;
            gm_node wn252 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t251, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
            gm_b0_1 t255 = gm_f_discard_bdpju80_sb9n84p((void *)NULL, (&wn252), NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)&gm_l24)));
        }
gm_lb249:;
we253:;
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls248:;
gm_lb1:;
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
__attribute__((aligned(4))) void gm_f_ensure_archive_70kh53q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_ensure_archive_70kh53q F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l1; /* dep */
    gm_b16_8 gm_l4; /* h */
    gm_b16_8 gm_l5; /* lock_key */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_th2lqbo77pvsc gm_l11; /* locked_hash */
    gm_b16_8 gm_l13; /* a */
    gm_th2lqbo77pvsc gm_l14; /* expected_hash */
    gm_b16_8 gm_l15; /* origin */
    gm_b16_8 gm_l16; /* h */
    gm_b16_8 gm_l17; /* h */
    gm_th2lqbo77pvsc gm_l18; /* locked_sum */
    gm_b16_8 gm_l20; /* h */
    gm_b16_8 gm_l21; /* h */
    gm_b16_8 gm_l22; /* dest */
    gm_t6j6smj7qoctu gm_l24; /* dl */
    gm_b16_8 gm_l25; /* h */
    gm_b16_8 gm_l26; /* dest */
    gm_b16_8 gm_l27; /* e */
    gm_b16_8 gm_l28; /* e */
    gm_b16_8 gm_l29; /* sum */
    gm_b16_8 gm_l30; /* l */
    gm_b16_8 gm_l31; /* dir */
    GM_STACK_CHECK(&F, 3708u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_ti6pdj2sunpe4 gm_l34;
    gm_b16_8 gm_l35;
    gm_th2lqbo77pvsc gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    gm_tq6bq450l0idg gm_l39;
    gm_t22b1ebhvur5a gm_l40;
    gm_tl572d7579hns gm_l41;
    gm_t3ujhu6qph7de gm_l42;
    gm_th2lqbo77pvsc gm_l43;
    gm_tq6bq450l0idg gm_l44;
    {
        {
            {
                {
                    {
                        void * t42 = gm_l0;
                        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                        gm_f_archive_info_gq6dkee((void *)&gm_l34, t42, t43);
                    }
                    uint8_t t44 = (uint8_t)((((uint8_t *)&gm_l34))[64] != 0);
                    if (!t44) {
                        goto gm_lb3;
                    }
                    {
                        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l34), 64);
                    }
                    {
                        {
                            uint8_t t45 = (uint8_t)(((((uint8_t *)a2) + 16))[16] != 0);
                            if (!t45) {
                                goto gm_lb5;
                            }
                            gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)a2) + 16));
                            gm_l4 = t46;
                            gm_b16_8 t47 = gm_l4;
                            gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 16));
                            uint8_t t49 = (!gm_eq0iqiubfm7e(((uint8_t *)&t47), ((uint8_t *)&t48)));
                            if (t49) {
                                gm_b16_8 t50 = gm_l1;
                                gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                                gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 16));
                                gm_b16_8 t53 = gm_l4;
                                gm_b16_8 t54;
                                GM_ST(void *, (uint8_t *)&t54, (void *)(gm_se24c7hpp401n));
                                GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(10));
                                gm_b16_8 t55 = gm_f_sha_mismatch_lq7bp8e_sso7d0d((void *)NULL, cx, NULL, t50, t51, t52, t53, t54);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
                                ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t55);
                                goto gm_fdone;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                    }
gm_lb4:;
                    {
                        gm_t0uuhaljsf410 t56 = GM_LD(gm_t0uuhaljsf410, ((uint8_t *)&F.l3));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 0;
                        GM_ST(gm_t0uuhaljsf410, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t56);
                        goto gm_fdone;
                    }
                }
gm_lb3:;
            }
gm_lb2:;
            gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            gm_tnpifv20irnph t58;
            GM_ST(gm_b16_8, ((uint8_t *)&t58 + 0), t57);
            gm_b16_8 t59 = gm_f_format_s20j3pl_sso7d0d((void *)NULL, cx, NULL, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t59;
            memset(&F.l6, 0, sizeof F.l6);
            {
                {
                    void * t60 = gm_l0;
                    uint8_t t61 = (uint8_t)(((((uint8_t *)t60) + 64))[40] != 0);
                    if (!t61) {
                        goto gm_lb7;
                    }
                    memmove(((uint8_t *)&F.l7), (((uint8_t *)t60) + 64), 40);
                    gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                    gm_l8 = t62;
                    gm_l9 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t63 = gm_l9;
                            uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint8_t t65 = (t63 < t64);
                            if (!t65) {
                                goto gm_lb8;
                            }
                            {
                                void * t66 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t68 = gm_l9;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l10), (((uint8_t *)t66) + (uintptr_t)t68 * 168), 168);
                                        gm_b16_8 t69 = GM_LD(gm_b16_8, (((uint8_t *)&F.l10) + 16));
                                        gm_b16_8 t70 = gm_l5;
                                        gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
                                        uint8_t t72 = (gm_eq0iqiubfm7e(((uint8_t *)&t69), ((uint8_t *)&t71)));
                                        if (t72) {
                                            gm_ts1nru0t7g7aj t73 = GM_LD(gm_ts1nru0t7g7aj, ((uint8_t *)&F.l10));
                                            GM_ST(uint8_t, (uint8_t *)&F.l6 + 169, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.l6 + 170, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.l6 + 172, 0);
                                            GM_ST(gm_ts1nru0t7g7aj, ((uint8_t *)&F.l6), t73);
                                            ((uint8_t *)&F.l6)[168] = 1;
                                        }
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 203, 9);
                                }
gm_lb11:;
                            }
gm_lb10:;
                            uint64_t t74 = gm_l9;
                            uint64_t t75 = (uint64_t)((uint64_t)t74 + (uint64_t)((uint64_t)1ULL));
                            gm_l9 = t75;
                        }
                    }
gm_lb8:;
                    goto gm_lb6;
                }
gm_lb7:;
            }
gm_lb6:;
        }
        {
            memset(&gm_l11, 0, sizeof gm_l11);
            {
                {
                    uint8_t t76 = (uint8_t)((((uint8_t *)&F.l6))[168] != 0);
                    if (!t76) {
                        goto gm_lb14;
                    }
                    memmove(((uint8_t *)&F.l12), ((uint8_t *)&F.l6), 168);
                    {
                        {
                            uint8_t t77 = (uint8_t)(((((uint8_t *)&F.l12) + 112))[16] != 0);
                            if (!t77) {
                                goto gm_lb16;
                            }
                            gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)&F.l12) + 112));
                            gm_l13 = t78;
                            {
                                gm_b16_8 t79 = gm_l13;
                                gm_b16_8 t80;
                                GM_ST(void *, (uint8_t *)&t80, (void *)(gm_son0j0k0t10ro));
                                GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(7));
                                gm_f_strip_prefix_b4949s8((void *)&gm_l36, t79, t80);
                            }
                            uint8_t t81 = (uint8_t)((((uint8_t *)&gm_l36))[16] != 0);
                            if (t81) {
                                gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l36));
                                gm_l35 = t82;
                            } else {
                                gm_b16_8 t83 = gm_l13;
                                gm_l35 = t83;
                            }
                            {
                                gm_b16_8 t84 = gm_l35;
                                GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t84);
                                ((uint8_t *)&gm_l11)[16] = 1;
                            }
                            goto gm_lb15;
                        }
gm_lb16:;
                    }
gm_lb15:;
                    goto gm_lb13;
                }
gm_lb14:;
            }
gm_lb13:;
            memset(&gm_l14, 0, sizeof gm_l14);
            gm_b16_8 t85;
            GM_ST(void *, (uint8_t *)&t85, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t85 + 8, (uintptr_t)(0));
            gm_l15 = t85;
            {
                {
                    uint8_t t86 = (uint8_t)(((((uint8_t *)a2) + 16))[16] != 0);
                    if (!t86) {
                        goto gm_lb18;
                    }
                    gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)a2) + 16));
                    gm_l16 = t87;
                    gm_b16_8 t88 = gm_l16;
                    GM_ST(uint8_t, (uint8_t *)&gm_l14 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l14 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l14 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l14), t88);
                    ((uint8_t *)&gm_l14)[16] = 1;
                    gm_b16_8 t89;
                    GM_ST(void *, (uint8_t *)&t89, (void *)(gm_se24c7hpp401n));
                    GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(10));
                    gm_l15 = t89;
                    goto gm_lb17;
                }
gm_lb18:;
                {
                    {
                        uint8_t t90 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
                        if (!t90) {
                            goto gm_lb20;
                        }
                        gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
                        gm_l17 = t91;
                        gm_b16_8 t92 = gm_l17;
                        GM_ST(uint8_t, (uint8_t *)&gm_l14 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l14 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l14 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l14), t92);
                        ((uint8_t *)&gm_l14)[16] = 1;
                        gm_b16_8 t93;
                        GM_ST(void *, (uint8_t *)&t93, (void *)(gm_sgib96mf5meqv));
                        GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(10));
                        gm_l15 = t93;
                        goto gm_lb19;
                    }
gm_lb20:;
                }
gm_lb19:;
            }
gm_lb17:;
            memset(&gm_l18, 0, sizeof gm_l18);
            {
                {
                    uint8_t t94 = (uint8_t)((((uint8_t *)&F.l6))[168] != 0);
                    if (!t94) {
                        goto gm_lb22;
                    }
                    memmove(((uint8_t *)&F.l19), ((uint8_t *)&F.l6), 168);
                    {
                        {
                            uint8_t t95 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                            if (!t95) {
                                goto gm_lb24;
                            }
                            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                            gm_l20 = t96;
                            {
                                gm_b16_8 t97 = gm_l20;
                                gm_tnpifv20irnph t98;
                                GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t97);
                                gm_th2lqbo77pvsc t99 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l19) + 112));
                                gm_b16_8 t100 = gm_f_format_9di2rrs_sso7d0d((void *)NULL, cx, NULL, t98);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&t100));
                                gm_th2lqbo77pvsc t102;
                                GM_ST(uint8_t, (uint8_t *)&t102 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t102 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t102 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t102), t101);
                                ((uint8_t *)&t102)[16] = 1;
                                uint8_t t103 = (gm_eq0ogca82g1f(((uint8_t *)&t99), ((uint8_t *)&t102)));
                                if (t103) {
                                    gm_b16_8 t104 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 136));
                                    GM_ST(uint8_t, (uint8_t *)&gm_l18 + 17, 0);
                                    GM_ST(uint16_t, (uint8_t *)&gm_l18 + 18, 0);
                                    GM_ST(uint32_t, (uint8_t *)&gm_l18 + 20, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l18), t104);
                                    ((uint8_t *)&gm_l18)[16] = 1;
                                }
                            }
                            goto gm_lb23;
                        }
gm_lb24:;
                    }
gm_lb23:;
                    goto gm_lb21;
                }
gm_lb22:;
            }
gm_lb21:;
        }
        {
            {
                {
                    void * t105 = gm_l0;
                    uint8_t t106 = GM_LD(uint8_t, ((((uint8_t *)t105) + 16) + 1));
                    if (!t106) {
                        goto gm_lb26;
                    }
                    {
                        {
                            uint8_t t107 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
                            if (t107) {
                                goto gm_lb28;
                            }
                            gm_l37 = ((uint8_t)1);
                            goto gm_lb27;
                        }
gm_lb28:;
                        {
                            gm_l37 = ((uint8_t)0);
                            goto gm_lb27;
                        }
gm_lb29:;
                        gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 228, 26);
                    }
gm_lb27:;
                    uint8_t t108 = gm_l37;
                    if (!t108) {
                        goto gm_lb26;
                    }
                    void * t109 = gm_l0;
                    {
                        {
                            uint8_t t110 = (uint8_t)(((((uint8_t *)t109) + 64))[40] != 0);
                            if (t110) {
                                goto gm_lb31;
                            }
                            gm_l38 = ((uint8_t)1);
                            goto gm_lb30;
                        }
gm_lb31:;
                        {
                            gm_l38 = ((uint8_t)0);
                            goto gm_lb30;
                        }
gm_lb32:;
                        gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 229, 12);
                    }
gm_lb30:;
                    uint8_t t111 = gm_l38;
                    if (t111) {
                        gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)gm_clp0sh2cgr2));
                        memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
                        ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t112);
                        goto gm_fdone;
                    }
                    {
                        gm_b16_8 t113 = gm_l1;
                        gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                        gm_t6j6smj7qoctu t115;
                        GM_ST(gm_b16_8, ((uint8_t *)&t115 + 0), t113);
                        GM_ST(gm_b16_8, ((uint8_t *)&t115 + 16), t114);
                        gm_b16_8 t116 = gm_f_format_cvqjb45_sso7d0d((void *)NULL, cx, NULL, &t115);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t117 = GM_LD(gm_b16_8, ((uint8_t *)&t116));
                        memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
                        ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t117);
                        goto gm_fdone;
                    }
                }
gm_lb26:;
            }
gm_lb25:;
            {
                {
                    uint8_t t118 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                    if (!t118) {
                        goto gm_lb34;
                    }
                    gm_b16_8 t119 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                    gm_l21 = t119;
                    void * t120 = gm_l0;
                    void * t121 = (void *)(((uint8_t *)t120) + 48);
                    gm_b16_8 t122 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    gm_b16_8 t123 = gm_l21;
                    gm_b16_8 t124 = gm_f_archive_dir_srvvp3g_sso7d0d((void *)NULL, cx, NULL, t121, t122, t123);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t124;
                    gm_b16_8 t125 = gm_l22;
                    uint8_t t126 = gm_f_is_dir_2kkkskr((void *)NULL, cx, NULL, t125);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t126) {
                        gm_b16_8 t127 = gm_l22;
                        gm_b0_1 t128 = gm_f_mark_used_5dtkpil_sso7d0d((void *)NULL, cx, NULL, t127);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            gm_b16_8 t129 = gm_l1;
                            gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                            gm_b16_8 t131 = gm_l21;
                            gm_b16_8 t132 = gm_l22;
                            gm_th2lqbo77pvsc t133 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l18));
                            gm_f_summarize_archive_cicsplu_sso7d0d((void *)&gm_l39, (void *)NULL, cx, NULL, t129, t130, t131, t132, &t133);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t134 = (uint8_t)!((((uint8_t *)&gm_l39))[0] != 0);
                        if (t134) {
                        } else {
                            gm_b16_8 t135 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l39) + 8));
                            memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
                            ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t135);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l23), (((uint8_t *)&gm_l39) + 8), 64);
                        }
                        {
                            void * t136 = gm_l0;
                            void * t137 = (void *)(((uint8_t *)t136) + 232);
                            gm_b0_1 t138 = gm_f_push_mt615h0_sso7d0d((void *)NULL, cx, NULL, t137, &(*(gm_t0uuhaljsf410 *)((uint8_t *)&F.l23)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            gm_t0uuhaljsf410 t139 = GM_LD(gm_t0uuhaljsf410, ((uint8_t *)&F.l23));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 0;
                            GM_ST(gm_t0uuhaljsf410, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t139);
                            goto gm_fdone;
                        }
                    }
                    goto gm_lb33;
                }
gm_lb34:;
            }
gm_lb33:;
        }
        {
            void * t140 = gm_l0;
            uint8_t t141 = GM_LD(uint8_t, (((uint8_t *)t140) + 16));
            if (t141) {
                gm_b16_8 t142 = gm_l1;
                gm_b16_8 t143 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                gm_t6j6smj7qoctu t144;
                GM_ST(gm_b16_8, ((uint8_t *)&t144 + 0), t142);
                GM_ST(gm_b16_8, ((uint8_t *)&t144 + 16), t143);
                gm_b16_8 t145 = gm_f_format_g1540jg_sso7d0d((void *)NULL, cx, NULL, &t144);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&t145));
                memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
                ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t146);
                goto gm_fdone;
            }
            gm_b16_8 t147 = gm_l1;
            gm_b16_8 t148 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            if (gm_pf454qfrpt6r(cx, gm_s5ujsjbtr77bt, 13, gm_srcve55csuni8r2, 248, 5)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t147) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t147)), GM_LD(uintptr_t, ((uint8_t *)&t147) + 8), gm_srcve55csuni8r2, 248, 5))) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_sp02qqgucmpt7, 2, gm_srcve55csuni8r2, 248, 5)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t148) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t148)), GM_LD(uintptr_t, ((uint8_t *)&t148) + 8), gm_srcve55csuni8r2, 248, 5))) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_ssv5povjldd7c, 2, gm_srcve55csuni8r2, 248, 5)) {
                goto gm_lad;
            }
            gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            void * t150 = gm_l0;
            void * t151 = (void *)(((uint8_t *)t150) + 48);
            gm_b16_8 t152 = gm_f_downloads_vdenqu5_sso7d0d((void *)NULL, cx, NULL, t151);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_f_download_eek737p_sso7d0d((void *)&gm_l40, (void *)NULL, cx, NULL, t149, t152);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t153 = (uint8_t)!((((uint8_t *)&gm_l40))[0] != 0);
            if (t153) {
            } else {
                gm_b16_8 t154 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l40) + 8));
                memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
                ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t154);
                goto gm_fdone;
            }
            memmove(((uint8_t *)&gm_l24), (((uint8_t *)&gm_l40) + 8), 32);
            {
                {
                    uint8_t t155 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                    if (!t155) {
                        goto gm_lb37;
                    }
                    gm_b16_8 t156 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                    gm_l25 = t156;
                    gm_b16_8 t157 = gm_l25;
                    gm_b16_8 t158 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l24) + 16));
                    uint8_t t159 = (!gm_eq0iqiubfm7e(((uint8_t *)&t157), ((uint8_t *)&t158)));
                    if (t159) {
                        gm_b16_8 t160 = gm_l1;
                        gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                        gm_b16_8 t162 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l24) + 16));
                        gm_b16_8 t163 = gm_l25;
                        gm_b16_8 t164 = gm_l15;
                        gm_b16_8 t165 = gm_f_sha_mismatch_lq7bp8e_sso7d0d((void *)NULL, cx, NULL, t160, t161, t162, t163, t164);
                        if (gm_unw.kind) {
                            goto gm_ld41_1;
                        }
                        memset(&F.ret, 0, sizeof F.ret);
                        ((uint8_t *)&F.ret)[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&F.ret + 8), t165);
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld41_1;
                    }
                    goto gm_lb36;
                }
gm_lb37:;
            }
gm_lb36:;
            void * t166 = gm_l0;
            void * t167 = (void *)(((uint8_t *)t166) + 48);
            gm_b16_8 t168 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            gm_b16_8 t169 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l24) + 16));
            gm_b16_8 t170 = gm_f_archive_dir_srvvp3g_sso7d0d((void *)NULL, cx, NULL, t167, t168, t169);
            if (gm_unw.kind) {
                goto gm_ld41_1;
            }
            gm_l26 = t170;
            gm_b16_8 t171 = gm_l26;
            uint8_t t172 = gm_f_is_dir_2kkkskr((void *)NULL, cx, NULL, t171);
            if (gm_unw.kind) {
                goto gm_ld41_1;
            }
            uint8_t t173 = (uint8_t)!t172;
            if (t173) {
                {
                    gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
                    gm_b16_8 t175 = gm_l26;
                    gm_f_unpack_eb2aboi_sso7d0d((void *)&gm_l41, (void *)NULL, cx, NULL, t174, t175);
                    if (gm_unw.kind) {
                        goto gm_ld41_1;
                    }
                }
                uint8_t t176 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                if (t176) {
                } else {
                    gm_b16_8 t177 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l41) + 8));
                    gm_l27 = t177;
                    {
                        gm_b16_8 t178 = gm_l1;
                        gm_b16_8 t179 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                        gm_b16_8 t180 = gm_l27;
                        gm_tfeab279c16rr t181;
                        GM_ST(gm_b16_8, ((uint8_t *)&t181 + 0), t178);
                        GM_ST(gm_b16_8, ((uint8_t *)&t181 + 16), t179);
                        GM_ST(gm_b16_8, ((uint8_t *)&t181 + 32), t180);
                        gm_b16_8 t182 = gm_f_format_mv68p71_sso7d0d((void *)NULL, cx, NULL, &t181);
                        if (gm_unw.kind) {
                            goto gm_ld41_1;
                        }
                        gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&t182));
                        memset(&F.ret, 0, sizeof F.ret);
                        ((uint8_t *)&F.ret)[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&F.ret + 8), t183);
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld41_1;
                    }
                }
                {
                    gm_b16_8 t184 = gm_l26;
                    gm_f_tree_checksum_k6o2imm_sso7d0d((void *)&gm_l42, (void *)NULL, cx, NULL, t184);
                    if (gm_unw.kind) {
                        goto gm_ld41_1;
                    }
                }
                uint8_t t185 = (uint8_t)!((((uint8_t *)&gm_l42))[0] != 0);
                if (t185) {
                    gm_b16_8 t186 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l42) + 8));
                    gm_l29 = t186;
                } else {
                    gm_b16_8 t187 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l42) + 8));
                    gm_l28 = t187;
                    gm_b16_8 t188 = gm_l26;
                    gm_ttln0d0hd70en t189 = gm_f_remove_tree_rp98g1s_sso7d0d((void *)NULL, cx, NULL, t188);
                    if (gm_unw.kind) {
                        goto gm_ld41_1;
                    }
                    {
                        gm_b16_8 t190 = gm_l1;
                        gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                        gm_b16_8 t192 = gm_l28;
                        gm_tfeab279c16rr t193;
                        GM_ST(gm_b16_8, ((uint8_t *)&t193 + 0), t190);
                        GM_ST(gm_b16_8, ((uint8_t *)&t193 + 16), t191);
                        GM_ST(gm_b16_8, ((uint8_t *)&t193 + 32), t192);
                        gm_b16_8 t194 = gm_f_format_mv68p71_sso7d0d((void *)NULL, cx, NULL, &t193);
                        if (gm_unw.kind) {
                            goto gm_ld41_1;
                        }
                        gm_b16_8 t195 = GM_LD(gm_b16_8, ((uint8_t *)&t194));
                        memset(&F.ret, 0, sizeof F.ret);
                        ((uint8_t *)&F.ret)[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&F.ret + 8), t195);
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld41_1;
                    }
                }
                {
                    {
                        uint8_t t196 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
                        if (!t196) {
                            goto gm_lb39;
                        }
                        gm_b16_8 t197 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                        gm_l30 = t197;
                        gm_b16_8 t198 = gm_l30;
                        gm_b16_8 t199 = gm_l29;
                        uint8_t t200 = (!gm_eq0iqiubfm7e(((uint8_t *)&t198), ((uint8_t *)&t199)));
                        if (t200) {
                            gm_b16_8 t201 = gm_l26;
                            gm_ttln0d0hd70en t202 = gm_f_remove_tree_rp98g1s_sso7d0d((void *)NULL, cx, NULL, t201);
                            if (gm_unw.kind) {
                                goto gm_ld41_1;
                            }
                            {
                                gm_b16_8 t203 = gm_l1;
                                gm_b16_8 t204 = gm_l30;
                                gm_b16_8 t205 = gm_l29;
                                gm_tfeab279c16rr t206;
                                GM_ST(gm_b16_8, ((uint8_t *)&t206 + 0), t203);
                                GM_ST(gm_b16_8, ((uint8_t *)&t206 + 16), t204);
                                GM_ST(gm_b16_8, ((uint8_t *)&t206 + 32), t205);
                                gm_b16_8 t207 = gm_f_format_vakr6l2_sso7d0d((void *)NULL, cx, NULL, &t206);
                                if (gm_unw.kind) {
                                    goto gm_ld41_1;
                                }
                                gm_b16_8 t208 = GM_LD(gm_b16_8, ((uint8_t *)&t207));
                                memset(&F.ret, 0, sizeof F.ret);
                                ((uint8_t *)&F.ret)[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&F.ret + 8), t208);
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                goto gm_ld41_1;
                            }
                        }
                        goto gm_lb38;
                    }
gm_lb39:;
                }
gm_lb38:;
                gm_b16_8 t209 = gm_l26;
                gm_b0_1 t210 = gm_f_make_read_only_a29eok8_sso7d0d((void *)NULL, cx, NULL, t209);
                if (gm_unw.kind) {
                    goto gm_ld41_1;
                }
                gm_b16_8 t211 = gm_l26;
                gm_b0_1 t212 = gm_f_mark_used_5dtkpil_sso7d0d((void *)NULL, cx, NULL, t211);
                if (gm_unw.kind) {
                    goto gm_ld41_1;
                }
                {
                    gm_b16_8 t213 = gm_l26;
                    gm_f_canonicalize_epo7cln_sso7d0d((void *)&gm_l43, (void *)NULL, cx, NULL, t213);
                    if (gm_unw.kind) {
                        goto gm_ld41_1;
                    }
                }
                uint8_t t214 = (uint8_t)((((uint8_t *)&gm_l43))[16] != 0);
                if (t214) {
                    gm_b16_8 t215 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l43));
                    gm_l31 = t215;
                } else {
                    gm_b16_8 t216 = gm_l26;
                    gm_tnpifv20irnph t217;
                    GM_ST(gm_b16_8, ((uint8_t *)&t217 + 0), t216);
                    gm_b16_8 t218 = gm_f_format_bpl33sh_sso7d0d((void *)NULL, cx, NULL, t217);
                    if (gm_unw.kind) {
                        goto gm_ld41_1;
                    }
                    gm_b16_8 t219 = GM_LD(gm_b16_8, ((uint8_t *)&t218));
                    memset(&F.ret, 0, sizeof F.ret);
                    ((uint8_t *)&F.ret)[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&F.ret + 8), t219);
                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                    goto gm_ld41_1;
                }
                {
                    gm_b16_8 t220 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    gm_b16_8 t221 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l24) + 16));
                    gm_b16_8 t222 = gm_l31;
                    gm_b16_8 t223 = gm_l29;
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l32 + 0), t220);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l32 + 16), t221);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l32 + 32), t222);
                    GM_ST(gm_b16_8, ((uint8_t *)&F.l32 + 48), t223);
                }
                {
                    void * t224 = gm_l0;
                    void * t225 = (void *)(((uint8_t *)t224) + 232);
                    gm_b0_1 t226 = gm_f_push_mt615h0_sso7d0d((void *)NULL, cx, NULL, t225, &(*(gm_t0uuhaljsf410 *)((uint8_t *)&F.l32)));
                    if (gm_unw.kind) {
                        goto gm_ld41_1;
                    }
                }
                {
                    gm_t0uuhaljsf410 t227 = GM_LD(gm_t0uuhaljsf410, ((uint8_t *)&F.l32));
                    GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                    ((uint8_t *)&F.ret)[0] = 0;
                    GM_ST(gm_t0uuhaljsf410, ((uint8_t *)&F.ret + 8), t227);
                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                    goto gm_ld41_1;
                }
            }
        }
        {
            gm_b16_8 t228 = gm_l26;
            gm_b0_1 t229 = gm_f_mark_used_5dtkpil_sso7d0d((void *)NULL, cx, NULL, t228);
            if (gm_unw.kind) {
                goto gm_ld41_1;
            }
            gm_b16_8 t230 = gm_l1;
            gm_b16_8 t231 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            gm_b16_8 t232 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l24) + 16));
            gm_b16_8 t233 = gm_l26;
            gm_th2lqbo77pvsc t234 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l18));
            gm_f_summarize_archive_cicsplu_sso7d0d((void *)&gm_l44, (void *)NULL, cx, NULL, t230, t231, t232, t233, &t234);
            if (gm_unw.kind) {
                goto gm_ld41_1;
            }
            uint8_t t235 = (uint8_t)!((((uint8_t *)&gm_l44))[0] != 0);
            if (t235) {
            } else {
                gm_b16_8 t236 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l44) + 8));
                memset(&F.ret, 0, sizeof F.ret);
                ((uint8_t *)&F.ret)[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&F.ret + 8), t236);
                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                goto gm_ld41_1;
            }
            memmove(((uint8_t *)&F.l33), (((uint8_t *)&gm_l44) + 8), 64);
            void * t237 = gm_l0;
            void * t238 = (void *)(((uint8_t *)t237) + 232);
            gm_b0_1 t239 = gm_f_push_mt615h0_sso7d0d((void *)NULL, cx, NULL, t238, &(*(gm_t0uuhaljsf410 *)((uint8_t *)&F.l33)));
            if (gm_unw.kind) {
                goto gm_ld41_1;
            }
            gm_t0uuhaljsf410 t240 = GM_LD(gm_t0uuhaljsf410, ((uint8_t *)&F.l33));
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 0;
            GM_ST(gm_t0uuhaljsf410, ((uint8_t *)&F.ret + 8), t240);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld41_1;
        }
    }
    {
        {
            gm_t2cmv53p8kr8d t242 = gm_f_cleanup_alloc_6ctj98l_sso7d0d((void *)NULL, cx, NULL);
            gm_t2cmv53p8kr8d t243 = t242;
            gm_node wn244 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t243, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
            gm_b0_1 t247 = gm_f_discard_bdpju80_sb9n84p((void *)NULL, (&wn244), NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)&gm_l24)));
        }
gm_lb241:;
we245:;
    }
    goto gm_ls248;
gm_ld41_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        {
            gm_t2cmv53p8kr8d t250 = gm_f_cleanup_alloc_6ctj98l_sso7d0d((void *)NULL, cx, NULL);
            gm_t2cmv53p8kr8d t251 = t250;
            gm_node wn252 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t251, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
            gm_b0_1 t255 = gm_f_discard_bdpju80_sb9n84p((void *)NULL, (&wn252), NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)&gm_l24)));
        }
gm_lb249:;
we253:;
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls248:;
gm_lb1:;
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
__attribute__((aligned(4))) void gm_f_ensure_checkout_hvmsso1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2) {
    struct gm_fr_ensure_checkout_hvmsso1 F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l3; /* p */
    gm_b16_8 gm_l4; /* dest */
    gm_b16_8 gm_l6; /* dep */
    gm_b16_8 gm_l7; /* url */
    gm_b16_8 gm_l8; /* db_dir */
    uint8_t gm_l9; /* has */
    uint8_t gm_l10; /* has2 */
    gm_b16_8 gm_l11; /* e */
    gm_b16_8 gm_l12; /* sum */
    gm_b16_8 gm_l15; /* sum */
    gm_b16_8 gm_l16; /* canon */
    GM_STACK_CHECK(&F, 2931u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l17;
    gm_tqetrgo0q24b5 gm_l18;
    gm_trqfvmjtt4sij gm_l19;
    gm_b16_8 gm_l20;
    uint8_t gm_l21;
    gm_b16_8 gm_l22;
    gm_th2lqbo77pvsc gm_l23;
    gm_tl572d7579hns gm_l24;
    uint8_t gm_l25;
    gm_b16_8 gm_l26;
    gm_th2lqbo77pvsc gm_l27;
    gm_tl572d7579hns gm_l28;
    gm_t3ujhu6qph7de gm_l29;
    gm_tie69pa8pplgc gm_l30;
    uint8_t gm_l31;
    gm_th2lqbo77pvsc gm_l32;
    gm_tie69pa8pplgc gm_l33;
    gm_t3ujhu6qph7de gm_l34;
    gm_th2lqbo77pvsc gm_l35;
    {
        {
            {
                {
                    void * t13 = gm_l0;
                    void * t14 = (void *)(((uint8_t *)t13) + 392);
                    gm_t6ok5tvcjc200 t15 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                    gm_f_get_vc34oj2((void *)&gm_l17, t14, &t15);
                }
                uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
                if (!t16) {
                    goto gm_lb2;
                }
                gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
                gm_l3 = t17;
                {
                    gm_b16_8 t18 = gm_l3;
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t18);
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
        void * t19 = gm_l0;
        void * t20 = (void *)(((uint8_t *)t19) + 48);
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        gm_b16_8 t23 = gm_f_checkout_dir_mvijcuu((void *)NULL, cx, NULL, t20, t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t23;
        void * t24 = gm_l0;
        void * t25 = (void *)(((uint8_t *)t24) + 112);
        gm_t6ok5tvcjc200 t26 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
        gm_f_get_9fn35sd((void *)&gm_l18, t25, &t26);
        uint8_t t27 = (uint8_t)((((uint8_t *)&gm_l18))[40] != 0);
        if (!t27) gm_trap("unwrap of null", gm_srcve55csuni8r2, 98, 14);
        memmove(((uint8_t *)&gm_l19), ((uint8_t *)&gm_l18), 40);
        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l19));
        gm_l20 = t28;
        void * t29 = GM_LD(void *, ((uint8_t *)&gm_l20));
        uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t30, gm_srcve55csuni8r2, 98, 14);
        memmove(((uint8_t *)&F.l5), (((uint8_t *)t29) + (uintptr_t)((uint64_t)0ULL) * 96), 96);
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 16));
        gm_l6 = t31;
        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 32));
        gm_l7 = t32;
        gm_b16_8 t33 = gm_l4;
        uint8_t t34 = gm_f_is_dir_2kkkskr((void *)NULL, cx, NULL, t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t35 = (uint8_t)!t34;
        if (t35) {
            void * t36 = gm_l0;
            void * t37 = (void *)(((uint8_t *)t36) + 48);
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)a1));
            gm_b16_8 t39 = gm_f_db_tssgvk0((void *)NULL, cx, NULL, t37, t38);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t39;
            gm_b16_8 t40 = gm_l8;
            gm_b16_8 t41;
            GM_ST(void *, (uint8_t *)&t41, (void *)(gm_sbpcdsg6ifd91));
            GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(4));
            gm_b16_8 t42 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t40, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t43 = gm_f_is_file_0k0up67((void *)NULL, cx, NULL, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (t43) {
                gm_b16_8 t44 = gm_l8;
                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                gm_f_rev_parse_3l092b4((void *)&gm_l23, (void *)NULL, cx, NULL, t44, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t46 = (uint8_t)((((uint8_t *)&gm_l23))[16] != 0);
                if (t46) {
                    gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l23));
                    gm_l22 = t47;
                } else {
                    gm_b16_8 t48;
                    GM_ST(void *, (uint8_t *)&t48, (void *)(gm_sr4qbrk6tlgaa));
                    GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(0));
                    gm_l22 = t48;
                }
                gm_b16_8 t49 = gm_l22;
                gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                uint8_t t51 = (gm_eq0iqiubfm7e(((uint8_t *)&t49), ((uint8_t *)&t50)));
                gm_l21 = t51;
            } else {
                gm_l21 = ((uint8_t)0);
            }
            uint8_t t52 = gm_l21;
            gm_l9 = t52;
            uint8_t t53 = gm_l9;
            uint8_t t54 = (uint8_t)!t53;
            if (t54) {
                void * t55 = gm_l0;
                uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t55) + 16));
                if (t56) {
                    gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    gm_b16_8 t58 = gm_f_short_rev_uin3i2s(t57);
                    gm_b16_8 t59 = gm_l6;
                    gm_b16_8 t60 = gm_l7;
                    gm_tfeab279c16rr t61;
                    GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t58);
                    GM_ST(gm_b16_8, ((uint8_t *)&t61 + 16), t59);
                    GM_ST(gm_b16_8, ((uint8_t *)&t61 + 32), t60);
                    gm_b16_8 t62 = gm_f_format_nsoplg3((void *)NULL, cx, NULL, &t61);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t63);
                    goto gm_fdone;
                }
                {
                    void * t64 = gm_l0;
                    gm_t6ok5tvcjc200 t65 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                    gm_f_mirror_8u3u6oe((void *)&gm_l24, (void *)NULL, cx, NULL, t64, &t65);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t66 = (uint8_t)!((((uint8_t *)&gm_l24))[0] != 0);
                if (t66) {
                } else {
                    gm_b16_8 t67 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l24) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t67);
                    goto gm_fdone;
                }
                gm_b16_8 t68 = gm_l8;
                gm_b16_8 t69;
                GM_ST(void *, (uint8_t *)&t69, (void *)(gm_sbpcdsg6ifd91));
                GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(4));
                gm_b16_8 t70 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t68, t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t71 = gm_f_is_file_0k0up67((void *)NULL, cx, NULL, t70);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                if (t71) {
                    gm_b16_8 t72 = gm_l8;
                    gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    gm_f_rev_parse_3l092b4((void *)&gm_l27, (void *)NULL, cx, NULL, t72, t73);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t74 = (uint8_t)((((uint8_t *)&gm_l27))[16] != 0);
                    if (t74) {
                        gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                        gm_l26 = t75;
                    } else {
                        gm_b16_8 t76;
                        GM_ST(void *, (uint8_t *)&t76, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(0));
                        gm_l26 = t76;
                    }
                    gm_b16_8 t77 = gm_l26;
                    gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    uint8_t t79 = (gm_eq0iqiubfm7e(((uint8_t *)&t77), ((uint8_t *)&t78)));
                    gm_l25 = t79;
                } else {
                    gm_l25 = ((uint8_t)0);
                }
                uint8_t t80 = gm_l25;
                gm_l10 = t80;
                uint8_t t81 = gm_l10;
                uint8_t t82 = (uint8_t)!t81;
                if (t82) {
                    gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    gm_b16_8 t84 = gm_l6;
                    gm_b16_8 t85 = gm_l7;
                    gm_b16_8 t86 = gm_l6;
                    gm_t0uuhaljsf410 t87;
                    GM_ST(gm_b16_8, ((uint8_t *)&t87 + 0), t83);
                    GM_ST(gm_b16_8, ((uint8_t *)&t87 + 16), t84);
                    GM_ST(gm_b16_8, ((uint8_t *)&t87 + 32), t85);
                    GM_ST(gm_b16_8, ((uint8_t *)&t87 + 48), t86);
                    gm_b16_8 t88 = gm_f_format_2orhd15((void *)NULL, cx, NULL, &t87);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t89);
                    goto gm_fdone;
                }
            }
            {
                gm_b16_8 t90 = gm_l8;
                gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                gm_b16_8 t92 = gm_l4;
                gm_f_checkout_j42th18((void *)&gm_l28, (void *)NULL, cx, NULL, t90, t91, t92);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t93 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
            if (t93) {
            } else {
                gm_b16_8 t94 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l28) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t94);
                goto gm_fdone;
            }
            {
                gm_b16_8 t95 = gm_l4;
                gm_f_tree_checksum_k6o2imm((void *)&gm_l29, (void *)NULL, cx, NULL, t95);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t96 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
            if (t96) {
                gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
                gm_l12 = t97;
            } else {
                gm_b16_8 t98 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
                gm_l11 = t98;
                gm_b16_8 t99 = gm_l4;
                gm_ttln0d0hd70en t100 = gm_f_remove_tree_rp98g1s((void *)NULL, cx, NULL, t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t101 = gm_l11;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t101);
                goto gm_fdone;
            }
            {
                {
                    {
                        void * t102 = gm_l0;
                        gm_t6ok5tvcjc200 t103 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                        gm_f_locked_entry_4693mpc((void *)&gm_l30, t102, &t103);
                    }
                    uint8_t t104 = (uint8_t)((((uint8_t *)&gm_l30))[168] != 0);
                    if (!t104) {
                        goto gm_lb4;
                    }
                    {
                        memmove(((uint8_t *)&F.l13), ((uint8_t *)&gm_l30), 168);
                    }
                    {
                        {
                            gm_b16_8 t105 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 96));
                            gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                            uint8_t t107 = (gm_eq0iqiubfm7e(((uint8_t *)&t105), ((uint8_t *)&t106)));
                            if (!t107) {
                                goto gm_lb6;
                            }
                            gm_b16_8 t108 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 136));
                            gm_b16_8 t109 = gm_l12;
                            uint8_t t110 = (!gm_eq0iqiubfm7e(((uint8_t *)&t108), ((uint8_t *)&t109)));
                            if (!t110) {
                                goto gm_lb6;
                            }
                            gm_b16_8 t111 = gm_l4;
                            gm_ttln0d0hd70en t112 = gm_f_remove_tree_rp98g1s((void *)NULL, cx, NULL, t111);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                gm_b16_8 t114 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 136));
                                gm_b16_8 t115 = gm_l12;
                                gm_tfeab279c16rr t116;
                                GM_ST(gm_b16_8, ((uint8_t *)&t116 + 0), t113);
                                GM_ST(gm_b16_8, ((uint8_t *)&t116 + 16), t114);
                                GM_ST(gm_b16_8, ((uint8_t *)&t116 + 32), t115);
                                gm_b16_8 t117 = gm_f_format_vakr6l2((void *)NULL, cx, NULL, &t116);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t118 = GM_LD(gm_b16_8, ((uint8_t *)&t117));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t118);
                                goto gm_fdone;
                            }
                        }
gm_lb6:;
                    }
gm_lb5:;
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            {
                void * t119 = gm_l0;
                void * t120 = (void *)(((uint8_t *)t119) + 432);
                gm_b16_8 t121 = gm_l12;
                gm_b0_1 t122 = gm_f_put_1jc6f83((void *)NULL, cx, NULL, t120, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), t121);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_b16_8 t123 = gm_l4;
            gm_b0_1 t124 = gm_f_make_read_only_a29eok8((void *)NULL, cx, NULL, t123);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            {
                void * t125 = gm_l0;
                void * t126 = (void *)(((uint8_t *)t125) + 432);
                gm_t6ok5tvcjc200 t127 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                gm_f_get_vc34oj2((void *)&gm_l32, t126, &t127);
            }
            {
                {
                    uint8_t t128 = (uint8_t)((((uint8_t *)&gm_l32))[16] != 0);
                    if (t128) {
                        goto gm_lb8;
                    }
                    gm_l31 = ((uint8_t)1);
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    gm_l31 = ((uint8_t)0);
                    goto gm_lb7;
                }
gm_lb9:;
                gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 138, 15);
            }
gm_lb7:;
            uint8_t t129 = gm_l31;
            if (t129) {
                {
                    {
                        {
                            void * t130 = gm_l0;
                            gm_t6ok5tvcjc200 t131 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                            gm_f_locked_entry_4693mpc((void *)&gm_l33, t130, &t131);
                        }
                        uint8_t t132 = (uint8_t)((((uint8_t *)&gm_l33))[168] != 0);
                        if (!t132) {
                            goto gm_lb11;
                        }
                        {
                            memmove(((uint8_t *)&F.l14), ((uint8_t *)&gm_l33), 168);
                        }
                        gm_b16_8 t133 = GM_LD(gm_b16_8, (((uint8_t *)&F.l14) + 96));
                        gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                        uint8_t t135 = (gm_eq0iqiubfm7e(((uint8_t *)&t133), ((uint8_t *)&t134)));
                        if (t135) {
                            {
                                gm_b16_8 t136 = gm_l4;
                                gm_f_tree_checksum_k6o2imm((void *)&gm_l34, (void *)NULL, cx, NULL, t136);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t137 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
                            if (t137) {
                            } else {
                                gm_b16_8 t138 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l34) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t138);
                                goto gm_fdone;
                            }
                            gm_b16_8 t139 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l34) + 8));
                            gm_l15 = t139;
                            gm_b16_8 t140 = GM_LD(gm_b16_8, (((uint8_t *)&F.l14) + 136));
                            gm_b16_8 t141 = gm_l15;
                            uint8_t t142 = (!gm_eq0iqiubfm7e(((uint8_t *)&t140), ((uint8_t *)&t141)));
                            if (t142) {
                                gm_b16_8 t143 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                gm_b16_8 t144 = GM_LD(gm_b16_8, (((uint8_t *)&F.l14) + 136));
                                gm_b16_8 t145 = gm_l15;
                                gm_b16_8 t146 = gm_l4;
                                gm_t0uuhaljsf410 t147;
                                GM_ST(gm_b16_8, ((uint8_t *)&t147 + 0), t143);
                                GM_ST(gm_b16_8, ((uint8_t *)&t147 + 16), t144);
                                GM_ST(gm_b16_8, ((uint8_t *)&t147 + 32), t145);
                                GM_ST(gm_b16_8, ((uint8_t *)&t147 + 48), t146);
                                gm_b16_8 t148 = gm_f_format_jth3mgf((void *)NULL, cx, NULL, &t147);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&t148));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t149);
                                goto gm_fdone;
                            }
                            {
                                void * t150 = gm_l0;
                                void * t151 = (void *)(((uint8_t *)t150) + 432);
                                gm_b16_8 t152 = gm_l15;
                                gm_b0_1 t153 = gm_f_put_1jc6f83((void *)NULL, cx, NULL, t151, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), t152);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        goto gm_lb10;
                    }
gm_lb11:;
                }
gm_lb10:;
            }
        }
    }
    {
        gm_b16_8 t154 = gm_l4;
        gm_b0_1 t155 = gm_f_mark_used_5dtkpil((void *)NULL, cx, NULL, t154);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t156 = gm_l4;
        gm_f_canonicalize_epo7cln((void *)&gm_l35, (void *)NULL, cx, NULL, t156);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t157 = (uint8_t)((((uint8_t *)&gm_l35))[16] != 0);
        if (t157) {
            gm_b16_8 t158 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l35));
            gm_l16 = t158;
        } else {
            gm_b16_8 t159 = gm_l4;
            gm_tnpifv20irnph t160;
            GM_ST(gm_b16_8, ((uint8_t *)&t160 + 0), t159);
            gm_b16_8 t161 = gm_f_format_bpl33sh((void *)NULL, cx, NULL, t160);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&t161));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t162);
            goto gm_fdone;
        }
        void * t163 = gm_l0;
        void * t164 = (void *)(((uint8_t *)t163) + 392);
        gm_b16_8 t165 = gm_l16;
        gm_b0_1 t166 = gm_f_put_1jc6f83((void *)NULL, cx, NULL, t164, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), t165);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t167 = gm_l16;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t167);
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
__attribute__((aligned(4))) void gm_f_ensure_checkout_hvmsso1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2) {
    struct gm_fr_ensure_checkout_hvmsso1 F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l3; /* p */
    gm_b16_8 gm_l4; /* dest */
    gm_b16_8 gm_l6; /* dep */
    gm_b16_8 gm_l7; /* url */
    gm_b16_8 gm_l8; /* db_dir */
    uint8_t gm_l9; /* has */
    uint8_t gm_l10; /* has2 */
    gm_b16_8 gm_l11; /* e */
    gm_b16_8 gm_l12; /* sum */
    gm_b16_8 gm_l15; /* sum */
    gm_b16_8 gm_l16; /* canon */
    GM_STACK_CHECK(&F, 2931u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l17;
    gm_tqetrgo0q24b5 gm_l18;
    gm_trqfvmjtt4sij gm_l19;
    gm_b16_8 gm_l20;
    uint8_t gm_l21;
    gm_b16_8 gm_l22;
    gm_th2lqbo77pvsc gm_l23;
    gm_tl572d7579hns gm_l24;
    uint8_t gm_l25;
    gm_b16_8 gm_l26;
    gm_th2lqbo77pvsc gm_l27;
    gm_tl572d7579hns gm_l28;
    gm_t3ujhu6qph7de gm_l29;
    gm_tie69pa8pplgc gm_l30;
    uint8_t gm_l31;
    gm_th2lqbo77pvsc gm_l32;
    gm_tie69pa8pplgc gm_l33;
    gm_t3ujhu6qph7de gm_l34;
    gm_th2lqbo77pvsc gm_l35;
    {
        {
            {
                {
                    void * t13 = gm_l0;
                    void * t14 = (void *)(((uint8_t *)t13) + 392);
                    gm_t6ok5tvcjc200 t15 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                    gm_f_get_vc34oj2((void *)&gm_l17, t14, &t15);
                }
                uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
                if (!t16) {
                    goto gm_lb2;
                }
                gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
                gm_l3 = t17;
                {
                    gm_b16_8 t18 = gm_l3;
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 0;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t18);
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
        void * t19 = gm_l0;
        void * t20 = (void *)(((uint8_t *)t19) + 48);
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)a2));
        gm_b16_8 t23 = gm_f_checkout_dir_mvijcuu_sso7d0d((void *)NULL, cx, NULL, t20, t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t23;
        void * t24 = gm_l0;
        void * t25 = (void *)(((uint8_t *)t24) + 112);
        gm_t6ok5tvcjc200 t26 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
        gm_f_get_9fn35sd((void *)&gm_l18, t25, &t26);
        uint8_t t27 = (uint8_t)((((uint8_t *)&gm_l18))[40] != 0);
        if (!t27) gm_trap("unwrap of null", gm_srcve55csuni8r2, 98, 14);
        memmove(((uint8_t *)&gm_l19), ((uint8_t *)&gm_l18), 40);
        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l19));
        gm_l20 = t28;
        void * t29 = GM_LD(void *, ((uint8_t *)&gm_l20));
        uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t30, gm_srcve55csuni8r2, 98, 14);
        memmove(((uint8_t *)&F.l5), (((uint8_t *)t29) + (uintptr_t)((uint64_t)0ULL) * 96), 96);
        gm_b16_8 t31 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 16));
        gm_l6 = t31;
        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 32));
        gm_l7 = t32;
        gm_b16_8 t33 = gm_l4;
        uint8_t t34 = gm_f_is_dir_2kkkskr((void *)NULL, cx, NULL, t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t35 = (uint8_t)!t34;
        if (t35) {
            void * t36 = gm_l0;
            void * t37 = (void *)(((uint8_t *)t36) + 48);
            gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)a1));
            gm_b16_8 t39 = gm_f_db_tssgvk0_sso7d0d((void *)NULL, cx, NULL, t37, t38);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t39;
            gm_b16_8 t40 = gm_l8;
            gm_b16_8 t41;
            GM_ST(void *, (uint8_t *)&t41, (void *)(gm_sbpcdsg6ifd91));
            GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(4));
            gm_b16_8 t42 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t40, t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t43 = gm_f_is_file_0k0up67((void *)NULL, cx, NULL, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (t43) {
                gm_b16_8 t44 = gm_l8;
                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                gm_f_rev_parse_3l092b4_sso7d0d((void *)&gm_l23, (void *)NULL, cx, NULL, t44, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t46 = (uint8_t)((((uint8_t *)&gm_l23))[16] != 0);
                if (t46) {
                    gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l23));
                    gm_l22 = t47;
                } else {
                    gm_b16_8 t48;
                    GM_ST(void *, (uint8_t *)&t48, (void *)(gm_sr4qbrk6tlgaa));
                    GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(0));
                    gm_l22 = t48;
                }
                gm_b16_8 t49 = gm_l22;
                gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                uint8_t t51 = (gm_eq0iqiubfm7e(((uint8_t *)&t49), ((uint8_t *)&t50)));
                gm_l21 = t51;
            } else {
                gm_l21 = ((uint8_t)0);
            }
            uint8_t t52 = gm_l21;
            gm_l9 = t52;
            uint8_t t53 = gm_l9;
            uint8_t t54 = (uint8_t)!t53;
            if (t54) {
                void * t55 = gm_l0;
                uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t55) + 16));
                if (t56) {
                    gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    gm_b16_8 t58 = gm_f_short_rev_uin3i2s(t57);
                    gm_b16_8 t59 = gm_l6;
                    gm_b16_8 t60 = gm_l7;
                    gm_tfeab279c16rr t61;
                    GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t58);
                    GM_ST(gm_b16_8, ((uint8_t *)&t61 + 16), t59);
                    GM_ST(gm_b16_8, ((uint8_t *)&t61 + 32), t60);
                    gm_b16_8 t62 = gm_f_format_nsoplg3_sso7d0d((void *)NULL, cx, NULL, &t61);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t63);
                    goto gm_fdone;
                }
                {
                    void * t64 = gm_l0;
                    gm_t6ok5tvcjc200 t65 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                    gm_f_mirror_8u3u6oe_sso7d0d((void *)&gm_l24, (void *)NULL, cx, NULL, t64, &t65);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t66 = (uint8_t)!((((uint8_t *)&gm_l24))[0] != 0);
                if (t66) {
                } else {
                    gm_b16_8 t67 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l24) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t67);
                    goto gm_fdone;
                }
                gm_b16_8 t68 = gm_l8;
                gm_b16_8 t69;
                GM_ST(void *, (uint8_t *)&t69, (void *)(gm_sbpcdsg6ifd91));
                GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(4));
                gm_b16_8 t70 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t68, t69);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t71 = gm_f_is_file_0k0up67((void *)NULL, cx, NULL, t70);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                if (t71) {
                    gm_b16_8 t72 = gm_l8;
                    gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    gm_f_rev_parse_3l092b4_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t72, t73);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t74 = (uint8_t)((((uint8_t *)&gm_l27))[16] != 0);
                    if (t74) {
                        gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                        gm_l26 = t75;
                    } else {
                        gm_b16_8 t76;
                        GM_ST(void *, (uint8_t *)&t76, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(0));
                        gm_l26 = t76;
                    }
                    gm_b16_8 t77 = gm_l26;
                    gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    uint8_t t79 = (gm_eq0iqiubfm7e(((uint8_t *)&t77), ((uint8_t *)&t78)));
                    gm_l25 = t79;
                } else {
                    gm_l25 = ((uint8_t)0);
                }
                uint8_t t80 = gm_l25;
                gm_l10 = t80;
                uint8_t t81 = gm_l10;
                uint8_t t82 = (uint8_t)!t81;
                if (t82) {
                    gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    gm_b16_8 t84 = gm_l6;
                    gm_b16_8 t85 = gm_l7;
                    gm_b16_8 t86 = gm_l6;
                    gm_t0uuhaljsf410 t87;
                    GM_ST(gm_b16_8, ((uint8_t *)&t87 + 0), t83);
                    GM_ST(gm_b16_8, ((uint8_t *)&t87 + 16), t84);
                    GM_ST(gm_b16_8, ((uint8_t *)&t87 + 32), t85);
                    GM_ST(gm_b16_8, ((uint8_t *)&t87 + 48), t86);
                    gm_b16_8 t88 = gm_f_format_2orhd15_sso7d0d((void *)NULL, cx, NULL, &t87);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t89);
                    goto gm_fdone;
                }
            }
            {
                gm_b16_8 t90 = gm_l8;
                gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                gm_b16_8 t92 = gm_l4;
                gm_f_checkout_j42th18_sso7d0d((void *)&gm_l28, (void *)NULL, cx, NULL, t90, t91, t92);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t93 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
            if (t93) {
            } else {
                gm_b16_8 t94 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l28) + 8));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t94);
                goto gm_fdone;
            }
            {
                gm_b16_8 t95 = gm_l4;
                gm_f_tree_checksum_k6o2imm_sso7d0d((void *)&gm_l29, (void *)NULL, cx, NULL, t95);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t96 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
            if (t96) {
                gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
                gm_l12 = t97;
            } else {
                gm_b16_8 t98 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l29) + 8));
                gm_l11 = t98;
                gm_b16_8 t99 = gm_l4;
                gm_ttln0d0hd70en t100 = gm_f_remove_tree_rp98g1s_sso7d0d((void *)NULL, cx, NULL, t99);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t101 = gm_l11;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t101);
                goto gm_fdone;
            }
            {
                {
                    {
                        void * t102 = gm_l0;
                        gm_t6ok5tvcjc200 t103 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                        gm_f_locked_entry_4693mpc((void *)&gm_l30, t102, &t103);
                    }
                    uint8_t t104 = (uint8_t)((((uint8_t *)&gm_l30))[168] != 0);
                    if (!t104) {
                        goto gm_lb4;
                    }
                    {
                        memmove(((uint8_t *)&F.l13), ((uint8_t *)&gm_l30), 168);
                    }
                    {
                        {
                            gm_b16_8 t105 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 96));
                            gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                            uint8_t t107 = (gm_eq0iqiubfm7e(((uint8_t *)&t105), ((uint8_t *)&t106)));
                            if (!t107) {
                                goto gm_lb6;
                            }
                            gm_b16_8 t108 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 136));
                            gm_b16_8 t109 = gm_l12;
                            uint8_t t110 = (!gm_eq0iqiubfm7e(((uint8_t *)&t108), ((uint8_t *)&t109)));
                            if (!t110) {
                                goto gm_lb6;
                            }
                            gm_b16_8 t111 = gm_l4;
                            gm_ttln0d0hd70en t112 = gm_f_remove_tree_rp98g1s_sso7d0d((void *)NULL, cx, NULL, t111);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                gm_b16_8 t114 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 136));
                                gm_b16_8 t115 = gm_l12;
                                gm_tfeab279c16rr t116;
                                GM_ST(gm_b16_8, ((uint8_t *)&t116 + 0), t113);
                                GM_ST(gm_b16_8, ((uint8_t *)&t116 + 16), t114);
                                GM_ST(gm_b16_8, ((uint8_t *)&t116 + 32), t115);
                                gm_b16_8 t117 = gm_f_format_vakr6l2_sso7d0d((void *)NULL, cx, NULL, &t116);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t118 = GM_LD(gm_b16_8, ((uint8_t *)&t117));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t118);
                                goto gm_fdone;
                            }
                        }
gm_lb6:;
                    }
gm_lb5:;
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            {
                void * t119 = gm_l0;
                void * t120 = (void *)(((uint8_t *)t119) + 432);
                gm_b16_8 t121 = gm_l12;
                gm_b0_1 t122 = gm_f_put_1jc6f83_sso7d0d((void *)NULL, cx, NULL, t120, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), t121);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_b16_8 t123 = gm_l4;
            gm_b0_1 t124 = gm_f_make_read_only_a29eok8_sso7d0d((void *)NULL, cx, NULL, t123);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            {
                void * t125 = gm_l0;
                void * t126 = (void *)(((uint8_t *)t125) + 432);
                gm_t6ok5tvcjc200 t127 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                gm_f_get_vc34oj2((void *)&gm_l32, t126, &t127);
            }
            {
                {
                    uint8_t t128 = (uint8_t)((((uint8_t *)&gm_l32))[16] != 0);
                    if (t128) {
                        goto gm_lb8;
                    }
                    gm_l31 = ((uint8_t)1);
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    gm_l31 = ((uint8_t)0);
                    goto gm_lb7;
                }
gm_lb9:;
                gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 138, 15);
            }
gm_lb7:;
            uint8_t t129 = gm_l31;
            if (t129) {
                {
                    {
                        {
                            void * t130 = gm_l0;
                            gm_t6ok5tvcjc200 t131 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                            gm_f_locked_entry_4693mpc((void *)&gm_l33, t130, &t131);
                        }
                        uint8_t t132 = (uint8_t)((((uint8_t *)&gm_l33))[168] != 0);
                        if (!t132) {
                            goto gm_lb11;
                        }
                        {
                            memmove(((uint8_t *)&F.l14), ((uint8_t *)&gm_l33), 168);
                        }
                        gm_b16_8 t133 = GM_LD(gm_b16_8, (((uint8_t *)&F.l14) + 96));
                        gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                        uint8_t t135 = (gm_eq0iqiubfm7e(((uint8_t *)&t133), ((uint8_t *)&t134)));
                        if (t135) {
                            {
                                gm_b16_8 t136 = gm_l4;
                                gm_f_tree_checksum_k6o2imm_sso7d0d((void *)&gm_l34, (void *)NULL, cx, NULL, t136);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t137 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
                            if (t137) {
                            } else {
                                gm_b16_8 t138 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l34) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t138);
                                goto gm_fdone;
                            }
                            gm_b16_8 t139 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l34) + 8));
                            gm_l15 = t139;
                            gm_b16_8 t140 = GM_LD(gm_b16_8, (((uint8_t *)&F.l14) + 136));
                            gm_b16_8 t141 = gm_l15;
                            uint8_t t142 = (!gm_eq0iqiubfm7e(((uint8_t *)&t140), ((uint8_t *)&t141)));
                            if (t142) {
                                gm_b16_8 t143 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                gm_b16_8 t144 = GM_LD(gm_b16_8, (((uint8_t *)&F.l14) + 136));
                                gm_b16_8 t145 = gm_l15;
                                gm_b16_8 t146 = gm_l4;
                                gm_t0uuhaljsf410 t147;
                                GM_ST(gm_b16_8, ((uint8_t *)&t147 + 0), t143);
                                GM_ST(gm_b16_8, ((uint8_t *)&t147 + 16), t144);
                                GM_ST(gm_b16_8, ((uint8_t *)&t147 + 32), t145);
                                GM_ST(gm_b16_8, ((uint8_t *)&t147 + 48), t146);
                                gm_b16_8 t148 = gm_f_format_jth3mgf_sso7d0d((void *)NULL, cx, NULL, &t147);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t149 = GM_LD(gm_b16_8, ((uint8_t *)&t148));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t149);
                                goto gm_fdone;
                            }
                            {
                                void * t150 = gm_l0;
                                void * t151 = (void *)(((uint8_t *)t150) + 432);
                                gm_b16_8 t152 = gm_l15;
                                gm_b0_1 t153 = gm_f_put_1jc6f83_sso7d0d((void *)NULL, cx, NULL, t151, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), t152);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        goto gm_lb10;
                    }
gm_lb11:;
                }
gm_lb10:;
            }
        }
    }
    {
        gm_b16_8 t154 = gm_l4;
        gm_b0_1 t155 = gm_f_mark_used_5dtkpil_sso7d0d((void *)NULL, cx, NULL, t154);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t156 = gm_l4;
        gm_f_canonicalize_epo7cln_sso7d0d((void *)&gm_l35, (void *)NULL, cx, NULL, t156);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t157 = (uint8_t)((((uint8_t *)&gm_l35))[16] != 0);
        if (t157) {
            gm_b16_8 t158 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l35));
            gm_l16 = t158;
        } else {
            gm_b16_8 t159 = gm_l4;
            gm_tnpifv20irnph t160;
            GM_ST(gm_b16_8, ((uint8_t *)&t160 + 0), t159);
            gm_b16_8 t161 = gm_f_format_bpl33sh_sso7d0d((void *)NULL, cx, NULL, t160);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&t161));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t162);
            goto gm_fdone;
        }
        void * t163 = gm_l0;
        void * t164 = (void *)(((uint8_t *)t163) + 392);
        gm_b16_8 t165 = gm_l16;
        gm_b0_1 t166 = gm_f_put_1jc6f83_sso7d0d((void *)NULL, cx, NULL, t164, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), t165);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t167 = gm_l16;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t3ujhu6qph7de *)gm_out) + 8), t167);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_refreshed_ifi7dst(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_is_refreshed_ifi7dst F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l2; /* names */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* n */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 680u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l11;
    gm_tqetrgo0q24b5 gm_l12;
    gm_tie69pa8pplgc gm_l13;
    void * t18 = gm_l0;
    {
        {
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t18) + 24) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
            if (!t20) {
                goto gm_lb2;
            }
            gm_l11 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t18) + 24) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)1ULL));
            if (!t22) {
                goto gm_lb3;
            }
            gm_l11 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t18) + 24) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)2ULL));
            if (!t24) {
                goto gm_lb4;
            }
            gm_b16_8 t25 = GM_LD(gm_b16_8, ((((uint8_t *)t18) + 24) + 8));
            gm_l2 = t25;
            {
                void * t26 = gm_l0;
                void * t27 = (void *)(((uint8_t *)t26) + 112);
                gm_t6ok5tvcjc200 t28 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                gm_f_get_9fn35sd((void *)&gm_l12, t27, &t28);
            }
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l12))[40] != 0);
            if (!t29) gm_trap("unwrap of null", gm_srcve55csuni8r2, 23, 21);
            {
                memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l12), 40);
            }
            gm_b16_8 t30 = gm_l2;
            gm_l4 = t30;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t31 = gm_l5;
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t33 = (t31 < t32);
                    if (!t33) {
                        goto gm_lb5;
                    }
                    {
                        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t36 = gm_l5;
                        {
                            {
                                gm_b16_8 t37 = GM_LD(gm_b16_8, (((uint8_t *)t34) + (uintptr_t)t36 * 16));
                                gm_l6 = t37;
                                gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                                gm_l7 = t38;
                                gm_l8 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t39 = gm_l8;
                                        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint8_t t41 = (t39 < t40);
                                        if (!t41) {
                                            goto gm_lb10;
                                        }
                                        {
                                            void * t42 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                            uint64_t t44 = gm_l8;
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l9), (((uint8_t *)t42) + (uintptr_t)t44 * 96), 96);
                                                    gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 16));
                                                    gm_b16_8 t46 = gm_l6;
                                                    uint8_t t47 = (gm_eq0iqiubfm7e(((uint8_t *)&t45), ((uint8_t *)&t46)));
                                                    if (t47) {
                                                        F.ret = ((uint8_t)1);
                                                        goto gm_fret;
                                                    }
                                                    goto gm_lb13;
                                                }
gm_lb14:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 25, 17);
                                            }
gm_lb13:;
                                        }
gm_lb12:;
                                        uint64_t t48 = gm_l8;
                                        uint64_t t49 = (uint64_t)((uint64_t)t48 + (uint64_t)((uint64_t)1ULL));
                                        gm_l8 = t49;
                                    }
                                }
gm_lb10:;
                                {
                                    {
                                        {
                                            void * t50 = gm_l0;
                                            gm_t6ok5tvcjc200 t51 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                                            gm_f_locked_entry_4693mpc((void *)&gm_l13, t50, &t51);
                                        }
                                        uint8_t t52 = (uint8_t)((((uint8_t *)&gm_l13))[168] != 0);
                                        if (!t52) {
                                            goto gm_lb16;
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l10), ((uint8_t *)&gm_l13), 168);
                                        }
                                        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                        gm_b16_8 t54 = gm_l6;
                                        uint8_t t55 = (gm_eq0iqiubfm7e(((uint8_t *)&t53), ((uint8_t *)&t54)));
                                        if (t55) {
                                            F.ret = ((uint8_t)1);
                                            goto gm_fret;
                                        }
                                        goto gm_lb15;
                                    }
gm_lb16:;
                                }
gm_lb15:;
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 24, 13);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t56 = gm_l5;
                    uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t57;
                }
            }
gm_lb5:;
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 19, 12);
    }
gm_lb1:;
    uint8_t t58 = gm_l11;
    F.ret = t58;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_refreshed_ifi7dst_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_is_refreshed_ifi7dst F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l2; /* names */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* n */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 680u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l11;
    gm_tqetrgo0q24b5 gm_l12;
    gm_tie69pa8pplgc gm_l13;
    void * t18 = gm_l0;
    {
        {
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t18) + 24) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
            if (!t20) {
                goto gm_lb2;
            }
            gm_l11 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t18) + 24) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)1ULL));
            if (!t22) {
                goto gm_lb3;
            }
            gm_l11 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t18) + 24) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)2ULL));
            if (!t24) {
                goto gm_lb4;
            }
            gm_b16_8 t25 = GM_LD(gm_b16_8, ((((uint8_t *)t18) + 24) + 8));
            gm_l2 = t25;
            {
                void * t26 = gm_l0;
                void * t27 = (void *)(((uint8_t *)t26) + 112);
                gm_t6ok5tvcjc200 t28 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                gm_f_get_9fn35sd((void *)&gm_l12, t27, &t28);
            }
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l12))[40] != 0);
            if (!t29) gm_trap("unwrap of null", gm_srcve55csuni8r2, 23, 21);
            {
                memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l12), 40);
            }
            gm_b16_8 t30 = gm_l2;
            gm_l4 = t30;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t31 = gm_l5;
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t33 = (t31 < t32);
                    if (!t33) {
                        goto gm_lb5;
                    }
                    {
                        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t36 = gm_l5;
                        {
                            {
                                gm_b16_8 t37 = GM_LD(gm_b16_8, (((uint8_t *)t34) + (uintptr_t)t36 * 16));
                                gm_l6 = t37;
                                gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                                gm_l7 = t38;
                                gm_l8 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t39 = gm_l8;
                                        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint8_t t41 = (t39 < t40);
                                        if (!t41) {
                                            goto gm_lb10;
                                        }
                                        {
                                            void * t42 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                            uint64_t t44 = gm_l8;
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l9), (((uint8_t *)t42) + (uintptr_t)t44 * 96), 96);
                                                    gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 16));
                                                    gm_b16_8 t46 = gm_l6;
                                                    uint8_t t47 = (gm_eq0iqiubfm7e(((uint8_t *)&t45), ((uint8_t *)&t46)));
                                                    if (t47) {
                                                        F.ret = ((uint8_t)1);
                                                        goto gm_fret;
                                                    }
                                                    goto gm_lb13;
                                                }
gm_lb14:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 25, 17);
                                            }
gm_lb13:;
                                        }
gm_lb12:;
                                        uint64_t t48 = gm_l8;
                                        uint64_t t49 = (uint64_t)((uint64_t)t48 + (uint64_t)((uint64_t)1ULL));
                                        gm_l8 = t49;
                                    }
                                }
gm_lb10:;
                                {
                                    {
                                        {
                                            void * t50 = gm_l0;
                                            gm_t6ok5tvcjc200 t51 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                                            gm_f_locked_entry_4693mpc((void *)&gm_l13, t50, &t51);
                                        }
                                        uint8_t t52 = (uint8_t)((((uint8_t *)&gm_l13))[168] != 0);
                                        if (!t52) {
                                            goto gm_lb16;
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l10), ((uint8_t *)&gm_l13), 168);
                                        }
                                        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                        gm_b16_8 t54 = gm_l6;
                                        uint8_t t55 = (gm_eq0iqiubfm7e(((uint8_t *)&t53), ((uint8_t *)&t54)));
                                        if (t55) {
                                            F.ret = ((uint8_t)1);
                                            goto gm_fret;
                                        }
                                        goto gm_lb15;
                                    }
gm_lb16:;
                                }
gm_lb15:;
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 24, 13);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t56 = gm_l5;
                    uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t57;
                }
            }
gm_lb5:;
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 19, 12);
    }
gm_lb1:;
    uint8_t t58 = gm_l11;
    F.ret = t58;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_mirror_8u3u6oe(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_mirror_8u3u6oe F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_b16_8 gm_l4; /* u */
    gm_b16_8 gm_l6; /* db_dir */
    GM_STACK_CHECK(&F, 973u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqetrgo0q24b5 gm_l8;
    gm_trqfvmjtt4sij gm_l9;
    gm_b16_8 gm_l10;
    gm_tl572d7579hns gm_l11;
    gm_tv61mo81rn7eb gm_l12;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t7) + 152));
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t14 = gm_l3;
                {
                    {
                        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t12) + (uintptr_t)t14 * 16));
                        gm_l4 = t15;
                        gm_b16_8 t16 = gm_l4;
                        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)a1));
                        uint8_t t18 = (gm_eq0iqiubfm7e(((uint8_t *)&t16), ((uint8_t *)&t17)));
                        if (t18) {
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 5, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l3;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t20;
        }
    }
gm_lb1:;
    {
        void * t21 = gm_l0;
        void * t22 = (void *)(((uint8_t *)t21) + 112);
        gm_t6ok5tvcjc200 t23 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
        gm_f_get_9fn35sd((void *)&gm_l8, t22, &t23);
    }
    uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l8))[40] != 0);
    if (!t24) gm_trap("unwrap of null", gm_srcve55csuni8r2, 8, 14);
    {
        memmove(((uint8_t *)&gm_l9), ((uint8_t *)&gm_l8), 40);
    }
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
    gm_l10 = t25;
    {
        void * t26 = GM_LD(void *, ((uint8_t *)&gm_l10));
        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t27, gm_srcve55csuni8r2, 8, 14);
        memmove(((uint8_t *)&F.l5), (((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 96), 96);
    }
    gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 16));
    gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 32));
    if (gm_pf454qfrpt6r(cx, gm_s5ujsjbtr77bt, 13, gm_srcve55csuni8r2, 9, 5)) {
        goto gm_lad;
    }
    if ((GM_LD(uintptr_t, ((uint8_t *)&t28) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t28)), GM_LD(uintptr_t, ((uint8_t *)&t28) + 8), gm_srcve55csuni8r2, 9, 5))) {
        goto gm_lad;
    }
    if (gm_pf454qfrpt6r(cx, gm_sp02qqgucmpt7, 2, gm_srcve55csuni8r2, 9, 5)) {
        goto gm_lad;
    }
    if ((GM_LD(uintptr_t, ((uint8_t *)&t29) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t29)), GM_LD(uintptr_t, ((uint8_t *)&t29) + 8), gm_srcve55csuni8r2, 9, 5))) {
        goto gm_lad;
    }
    if (gm_pf454qfrpt6r(cx, gm_ssv5povjldd7c, 2, gm_srcve55csuni8r2, 9, 5)) {
        goto gm_lad;
    }
    void * t30 = gm_l0;
    void * t31 = (void *)(((uint8_t *)t30) + 48);
    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    gm_b16_8 t33 = gm_f_db_tssgvk0((void *)NULL, cx, NULL, t31, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t33;
    {
        gm_b16_8 t34 = gm_l6;
        gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 32));
        gm_f_fetch_mirror_q06gvv0((void *)&gm_l11, (void *)NULL, cx, NULL, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t36) {
    } else {
        gm_b16_8 t37 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t37);
        goto gm_fdone;
    }
    {
        gm_b16_8 t38 = gm_l6;
        gm_f_list_refs_j3is1o5((void *)&gm_l12, (void *)NULL, cx, NULL, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t39 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t39) {
    } else {
        gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t40);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l12) + 8), 104);
    }
    void * t41 = gm_l0;
    void * t42 = (void *)(((uint8_t *)t41) + 152);
    gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    gm_b0_1 t44 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t42, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t45 = gm_l0;
        void * t46 = (void *)(((uint8_t *)t45) + 192);
        gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_tmf08dt0mom0q t48 = GM_LD(gm_tmf08dt0mom0q, ((uint8_t *)&F.l7));
        gm_t3rj5o15e922s t49;
        GM_ST(gm_b16_8, ((uint8_t *)&t49 + 0), t47);
        GM_ST(gm_tmf08dt0mom0q, ((uint8_t *)&t49 + 16), t48);
        gm_b0_1 t50 = gm_f_push_r6o112l((void *)NULL, cx, NULL, t46, &t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_mirror_8u3u6oe_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_mirror_8u3u6oe F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    gm_b16_8 gm_l4; /* u */
    gm_b16_8 gm_l6; /* db_dir */
    GM_STACK_CHECK(&F, 973u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqetrgo0q24b5 gm_l8;
    gm_trqfvmjtt4sij gm_l9;
    gm_b16_8 gm_l10;
    gm_tl572d7579hns gm_l11;
    gm_tv61mo81rn7eb gm_l12;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t7) + 152));
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t14 = gm_l3;
                {
                    {
                        gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t12) + (uintptr_t)t14 * 16));
                        gm_l4 = t15;
                        gm_b16_8 t16 = gm_l4;
                        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)a1));
                        uint8_t t18 = (gm_eq0iqiubfm7e(((uint8_t *)&t16), ((uint8_t *)&t17)));
                        if (t18) {
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 5, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l3;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t20;
        }
    }
gm_lb1:;
    {
        void * t21 = gm_l0;
        void * t22 = (void *)(((uint8_t *)t21) + 112);
        gm_t6ok5tvcjc200 t23 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
        gm_f_get_9fn35sd((void *)&gm_l8, t22, &t23);
    }
    uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l8))[40] != 0);
    if (!t24) gm_trap("unwrap of null", gm_srcve55csuni8r2, 8, 14);
    {
        memmove(((uint8_t *)&gm_l9), ((uint8_t *)&gm_l8), 40);
    }
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
    gm_l10 = t25;
    {
        void * t26 = GM_LD(void *, ((uint8_t *)&gm_l10));
        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t27, gm_srcve55csuni8r2, 8, 14);
        memmove(((uint8_t *)&F.l5), (((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 96), 96);
    }
    gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 16));
    gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 32));
    if (gm_pf454qfrpt6r(cx, gm_s5ujsjbtr77bt, 13, gm_srcve55csuni8r2, 9, 5)) {
        goto gm_lad;
    }
    if ((GM_LD(uintptr_t, ((uint8_t *)&t28) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t28)), GM_LD(uintptr_t, ((uint8_t *)&t28) + 8), gm_srcve55csuni8r2, 9, 5))) {
        goto gm_lad;
    }
    if (gm_pf454qfrpt6r(cx, gm_sp02qqgucmpt7, 2, gm_srcve55csuni8r2, 9, 5)) {
        goto gm_lad;
    }
    if ((GM_LD(uintptr_t, ((uint8_t *)&t29) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t29)), GM_LD(uintptr_t, ((uint8_t *)&t29) + 8), gm_srcve55csuni8r2, 9, 5))) {
        goto gm_lad;
    }
    if (gm_pf454qfrpt6r(cx, gm_ssv5povjldd7c, 2, gm_srcve55csuni8r2, 9, 5)) {
        goto gm_lad;
    }
    void * t30 = gm_l0;
    void * t31 = (void *)(((uint8_t *)t30) + 48);
    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    gm_b16_8 t33 = gm_f_db_tssgvk0_sso7d0d((void *)NULL, cx, NULL, t31, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t33;
    {
        gm_b16_8 t34 = gm_l6;
        gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)&F.l5) + 32));
        gm_f_fetch_mirror_q06gvv0_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t36) {
    } else {
        gm_b16_8 t37 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t37);
        goto gm_fdone;
    }
    {
        gm_b16_8 t38 = gm_l6;
        gm_f_list_refs_j3is1o5_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t39 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t39) {
    } else {
        gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t40);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l12) + 8), 104);
    }
    void * t41 = gm_l0;
    void * t42 = (void *)(((uint8_t *)t41) + 152);
    gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    gm_b0_1 t44 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t42, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t45 = gm_l0;
        void * t46 = (void *)(((uint8_t *)t45) + 192);
        gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_tmf08dt0mom0q t48 = GM_LD(gm_tmf08dt0mom0q, ((uint8_t *)&F.l7));
        gm_t3rj5o15e922s t49;
        GM_ST(gm_b16_8, ((uint8_t *)&t49 + 0), t47);
        GM_ST(gm_tmf08dt0mom0q, ((uint8_t *)&t49 + 16), t48);
        gm_b0_1 t50 = gm_f_push_r6o112l_sso7d0d((void *)NULL, cx, NULL, t46, &t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_refs_of_jfglrbh(void *gm_out, void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_refs_of_jfglrbh F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l1; /* url */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 266u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t7) + 192));
    gm_l2 = t8;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l3;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t14 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t12) + (uintptr_t)t14 * 120), 120);
                        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                        gm_b16_8 t16 = gm_l1;
                        uint8_t t17 = (gm_eq0iqiubfm7e(((uint8_t *)&t15), ((uint8_t *)&t16)));
                        if (t17) {
                            gm_tmf08dt0mom0q t18 = GM_LD(gm_tmf08dt0mom0q, (((uint8_t *)&F.l4) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcmp1j2cnqi8i *)gm_out) + 105, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcmp1j2cnqi8i *)gm_out) + 106, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcmp1j2cnqi8i *)gm_out) + 108, 0);
                            GM_ST(gm_tmf08dt0mom0q, ((uint8_t *)&(*(gm_tcmp1j2cnqi8i *)gm_out)), t18);
                            ((uint8_t *)&(*(gm_tcmp1j2cnqi8i *)gm_out))[104] = 1;
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcve55csuni8r2, 40, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l3;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t20;
        }
    }
gm_lb1:;
    memset(&(*(gm_tcmp1j2cnqi8i *)gm_out), 0, sizeof (*(gm_tcmp1j2cnqi8i *)gm_out));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tcmp1j2cnqi8i gm_f_refs_of_jfglrbh_c(void * a0, gm_b16_8 a1) { gm_tcmp1j2cnqi8i gm_r; gm_f_refs_of_jfglrbh(&gm_r, a0, a1); return gm_r; }
extern __attribute__((aligned(4))) gm_b16_8 gm_f_sha_mismatch_lq7bp8e(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_sha_mismatch_lq7bp8e_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_short_rev_uin3i2s(gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_summarize_archive_cicsplu(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, const void * a4) {
    struct gm_fr_summarize_archive_cicsplu F;
    gm_b16_8 gm_l0; /* dep */
    gm_b16_8 gm_l1; /* url */
    gm_b16_8 gm_l2; /* hash */
    gm_b16_8 gm_l3; /* dir */
    gm_th2lqbo77pvsc gm_l4; /* locked */
    gm_b16_8 gm_l5; /* checksum */
    gm_b16_8 gm_l6; /* l */
    gm_b16_8 gm_l7; /* canon */
    GM_STACK_CHECK(&F, 668u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memcpy(&gm_l4, a4, sizeof gm_l4);
    gm_t3ujhu6qph7de gm_l8;
    gm_th2lqbo77pvsc gm_l9;
    {
        gm_b16_8 t4 = gm_l3;
        gm_f_tree_checksum_k6o2imm((void *)&gm_l8, (void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t5) {
    } else {
        gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
        memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
        ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t6);
        goto gm_fdone;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
    gm_l5 = t7;
    {
        {
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
            gm_l6 = t9;
            gm_b16_8 t10 = gm_l6;
            gm_b16_8 t11 = gm_l5;
            uint8_t t12 = (!gm_eq0iqiubfm7e(((uint8_t *)&t10), ((uint8_t *)&t11)));
            if (t12) {
                gm_b16_8 t13 = gm_l0;
                gm_b16_8 t14 = gm_l6;
                gm_b16_8 t15 = gm_l5;
                gm_b16_8 t16 = gm_l3;
                gm_t0uuhaljsf410 t17;
                GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t13);
                GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t14);
                GM_ST(gm_b16_8, ((uint8_t *)&t17 + 32), t15);
                GM_ST(gm_b16_8, ((uint8_t *)&t17 + 48), t16);
                gm_b16_8 t18 = gm_f_format_dvcii4b((void *)NULL, cx, NULL, &t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
                memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
                ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t19);
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_b16_8 t20 = gm_l3;
        gm_f_canonicalize_epo7cln((void *)&gm_l9, (void *)NULL, cx, NULL, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
    if (t21) {
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
        gm_l7 = t22;
    } else {
        gm_b16_8 t23 = gm_l3;
        gm_tnpifv20irnph t24;
        GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t23);
        gm_b16_8 t25 = gm_f_format_bpl33sh((void *)NULL, cx, NULL, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
        memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
        ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t26);
        goto gm_fdone;
    }
    {
        gm_b16_8 t27 = gm_l1;
        gm_b16_8 t28 = gm_l2;
        gm_b16_8 t29 = gm_l7;
        gm_b16_8 t30 = gm_l5;
        gm_t0uuhaljsf410 t31;
        GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t27);
        GM_ST(gm_b16_8, ((uint8_t *)&t31 + 16), t28);
        GM_ST(gm_b16_8, ((uint8_t *)&t31 + 32), t29);
        GM_ST(gm_b16_8, ((uint8_t *)&t31 + 48), t30);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 0;
        GM_ST(gm_t0uuhaljsf410, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t31);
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
inline __attribute__((aligned(4))) void gm_f_summarize_archive_cicsplu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, const void * a4) {
    struct gm_fr_summarize_archive_cicsplu F;
    gm_b16_8 gm_l0; /* dep */
    gm_b16_8 gm_l1; /* url */
    gm_b16_8 gm_l2; /* hash */
    gm_b16_8 gm_l3; /* dir */
    gm_th2lqbo77pvsc gm_l4; /* locked */
    gm_b16_8 gm_l5; /* checksum */
    gm_b16_8 gm_l6; /* l */
    gm_b16_8 gm_l7; /* canon */
    GM_STACK_CHECK(&F, 668u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memcpy(&gm_l4, a4, sizeof gm_l4);
    gm_t3ujhu6qph7de gm_l8;
    gm_th2lqbo77pvsc gm_l9;
    {
        gm_b16_8 t4 = gm_l3;
        gm_f_tree_checksum_k6o2imm_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t5) {
    } else {
        gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
        memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
        ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t6);
        goto gm_fdone;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
    gm_l5 = t7;
    {
        {
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
            gm_l6 = t9;
            gm_b16_8 t10 = gm_l6;
            gm_b16_8 t11 = gm_l5;
            uint8_t t12 = (!gm_eq0iqiubfm7e(((uint8_t *)&t10), ((uint8_t *)&t11)));
            if (t12) {
                gm_b16_8 t13 = gm_l0;
                gm_b16_8 t14 = gm_l6;
                gm_b16_8 t15 = gm_l5;
                gm_b16_8 t16 = gm_l3;
                gm_t0uuhaljsf410 t17;
                GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t13);
                GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t14);
                GM_ST(gm_b16_8, ((uint8_t *)&t17 + 32), t15);
                GM_ST(gm_b16_8, ((uint8_t *)&t17 + 48), t16);
                gm_b16_8 t18 = gm_f_format_dvcii4b_sso7d0d((void *)NULL, cx, NULL, &t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
                memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
                ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t19);
                goto gm_fdone;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_b16_8 t20 = gm_l3;
        gm_f_canonicalize_epo7cln_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
    if (t21) {
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l9));
        gm_l7 = t22;
    } else {
        gm_b16_8 t23 = gm_l3;
        gm_tnpifv20irnph t24;
        GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t23);
        gm_b16_8 t25 = gm_f_format_bpl33sh_sso7d0d((void *)NULL, cx, NULL, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
        memset(&(*(gm_tq6bq450l0idg *)gm_out), 0, sizeof (*(gm_tq6bq450l0idg *)gm_out));
        ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t26);
        goto gm_fdone;
    }
    {
        gm_b16_8 t27 = gm_l1;
        gm_b16_8 t28 = gm_l2;
        gm_b16_8 t29 = gm_l7;
        gm_b16_8 t30 = gm_l5;
        gm_t0uuhaljsf410 t31;
        GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t27);
        GM_ST(gm_b16_8, ((uint8_t *)&t31 + 16), t28);
        GM_ST(gm_b16_8, ((uint8_t *)&t31 + 32), t29);
        GM_ST(gm_b16_8, ((uint8_t *)&t31 + 48), t30);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out))[0] = 0;
        GM_ST(gm_t0uuhaljsf410, ((uint8_t *)&(*(gm_tq6bq450l0idg *)gm_out) + 8), t31);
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
