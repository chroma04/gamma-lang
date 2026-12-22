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

/* The smallest fiber stack (`@min_stack`), and the bytes at its bottom kept for reporting an
   overflow: the compiler's MIN_STACK and STACK_RESERVE (compiler/sema/frame.gm), which a test
   compares with these. */
#define GM_MIN_STACK 16384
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
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { __int128 f0; uint8_t f1; uint8_t pe[15]; } gm_ta24rd13gupia;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; uint64_t f1; uint64_t f2; uint64_t f3; gm_t3mf58gv9kf3n f4; } gm_t4c7ipjj9s3fp;
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta24rd13gupia) == 32 && _Alignof(gm_ta24rd13gupia) == 16 && offsetof(gm_ta24rd13gupia, f0) == 0 && offsetof(gm_ta24rd13gupia, f1) == 16, "layout of `?i128`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; uint64_t f3; } gm_teqsi7sd08g9f;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; } gm_tftksr4op114e;
typedef struct { gm_b16_8 f0; uint64_t f1; uint64_t f2; } gm_tgbgti82mf879;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; gm_b16_8 f6; } gm_th2d9c7aju8hp;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; uint64_t f3; } gm_thddbqb6snabm;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; gm_b16_8 f3; } gm_tmr5oep1578tb;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { uint8_t f0; uint8_t p1[7]; uint64_t f1; gm_b16_8 f2; } gm_tnq0k0jb30imm;
typedef struct { void * f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_b16_8 f2; } gm_to3r6jqo24gs1;
typedef struct { uint64_t f0; gm_b16_8 f1; uint64_t f2; uint8_t f3; uint8_t pe[7]; } gm_tolo0a0gi7j55;
typedef struct { uint32_t f0; uint32_t f1; gm_t88rcucg1b7uk f2; } gm_tov4mtrfp5e7v;
typedef struct { gm_tl874t2atnlh3 f0; gm_t88rcucg1b7uk f1; } gm_trlabqsjjp0ds;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t08olq97rscn3 v0; unsigned __int128 v1; } f1; } gm_t3d480iurj7vi;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t4c7ipjj9s3fp) == 56 && _Alignof(gm_t4c7ipjj9s3fp) == 8 && offsetof(gm_t4c7ipjj9s3fp, f0) == 0 && offsetof(gm_t4c7ipjj9s3fp, f1) == 16 && offsetof(gm_t4c7ipjj9s3fp, f2) == 24 && offsetof(gm_t4c7ipjj9s3fp, f3) == 32 && offsetof(gm_t4c7ipjj9s3fp, f4) == 40, "layout of `HashMap(TyKind, u32, null, null)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; gm_b16_8 f3; } gm_t4rau9abddl2u;
typedef struct { gm_tcmkompbl09il f0; uint8_t f1; uint8_t pe[7]; } gm_t57euh612ligr;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_b16_8 v1; } f1; } gm_t5o0tpv5jka2l;
typedef struct { uint64_t f0; gm_tolo0a0gi7j55 f1; } gm_t651kbmas7o9b;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_tolo0a0gi7j55 v1; } f1; } gm_t6gmaa61uhmt2;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_tfeab279c16rr v1; } f1; } gm_tebui0ra1048a;
_Static_assert(sizeof(gm_teqsi7sd08g9f) == 48 && _Alignof(gm_teqsi7sd08g9f) == 8 && offsetof(gm_teqsi7sd08g9f, f0) == 0 && offsetof(gm_teqsi7sd08g9f, f1) == 16 && offsetof(gm_teqsi7sd08g9f, f2) == 32 && offsetof(gm_teqsi7sd08g9f, f3) == 40, "layout of `(string, string, u64, u64)`");
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tftksr4op114e) == 40 && _Alignof(gm_tftksr4op114e) == 8 && offsetof(gm_tftksr4op114e, f0) == 0 && offsetof(gm_tftksr4op114e, f1) == 16 && offsetof(gm_tftksr4op114e, f2) == 32, "layout of `(string, string, usize)`");
_Static_assert(sizeof(gm_tgbgti82mf879) == 32 && _Alignof(gm_tgbgti82mf879) == 8 && offsetof(gm_tgbgti82mf879, f0) == 0 && offsetof(gm_tgbgti82mf879, f1) == 16 && offsetof(gm_tgbgti82mf879, f2) == 24, "layout of `PayloadUnion`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2d9c7aju8hp) == 112 && _Alignof(gm_th2d9c7aju8hp) == 8 && offsetof(gm_th2d9c7aju8hp, f0) == 0 && offsetof(gm_th2d9c7aju8hp, f1) == 16 && offsetof(gm_th2d9c7aju8hp, f2) == 32 && offsetof(gm_th2d9c7aju8hp, f3) == 48 && offsetof(gm_th2d9c7aju8hp, f4) == 64 && offsetof(gm_th2d9c7aju8hp, f5) == 80 && offsetof(gm_th2d9c7aju8hp, f6) == 96, "layout of `(string, string, string, string, string, string, string)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thddbqb6snabm) == 48 && _Alignof(gm_thddbqb6snabm) == 8 && offsetof(gm_thddbqb6snabm, f0) == 0 && offsetof(gm_thddbqb6snabm, f1) == 16 && offsetof(gm_thddbqb6snabm, f2) == 24 && offsetof(gm_thddbqb6snabm, f3) == 40, "layout of `(string, u64, string, u64)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { gm_tnq0k0jb30imm f0; uint8_t f1; uint8_t pe[7]; } gm_tk185lmqcc3fc;
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_trqfvmjtt4sij f2; gm_trqfvmjtt4sij f3; } gm_tl8q535sl1cmf;
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tmr5oep1578tb) == 56 && _Alignof(gm_tmr5oep1578tb) == 8 && offsetof(gm_tmr5oep1578tb, f0) == 0 && offsetof(gm_tmr5oep1578tb, f1) == 16 && offsetof(gm_tmr5oep1578tb, f2) == 32 && offsetof(gm_tmr5oep1578tb, f3) == 40, "layout of `(string, []u8, usize, []u8)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tnq0k0jb30imm) == 32 && _Alignof(gm_tnq0k0jb30imm) == 8 && offsetof(gm_tnq0k0jb30imm, f0) == 0 && offsetof(gm_tnq0k0jb30imm, f1) == 8 && offsetof(gm_tnq0k0jb30imm, f2) == 16, "layout of `CellLayout`");
_Static_assert(sizeof(gm_to3r6jqo24gs1) == 32 && _Alignof(gm_to3r6jqo24gs1) == 8 && offsetof(gm_to3r6jqo24gs1, f0) == 0 && offsetof(gm_to3r6jqo24gs1, f1) == 8 && offsetof(gm_to3r6jqo24gs1, f2) == 16, "layout of `StaticCell`");
typedef struct { gm_tkaapcii86udk f0; uint64_t f1; } gm_to6glrduves6o;
_Static_assert(sizeof(gm_tolo0a0gi7j55) == 40 && _Alignof(gm_tolo0a0gi7j55) == 8 && offsetof(gm_tolo0a0gi7j55, f0) == 0 && offsetof(gm_tolo0a0gi7j55, f1) == 8 && offsetof(gm_tolo0a0gi7j55, f2) == 24 && offsetof(gm_tolo0a0gi7j55, f3) == 32, "layout of `Reloc`");
_Static_assert(sizeof(gm_tov4mtrfp5e7v) == 12 && _Alignof(gm_tov4mtrfp5e7v) == 4 && offsetof(gm_tov4mtrfp5e7v, f0) == 0 && offsetof(gm_tov4mtrfp5e7v, f1) == 4 && offsetof(gm_tov4mtrfp5e7v, f2) == 8, "layout of `BitField`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
typedef struct { uint64_t f0; gm_b16_8 f1; gm_t88rcucg1b7uk f2; uint8_t p3[4]; uint64_t f3; void * f4; uint8_t f5; uint8_t p6[7]; gm_th2lqbo77pvsc f6; gm_tf5srh4mp4b3i f7; void * f8; } gm_tq7qjpkmqmc5s;
typedef struct { gm_tolo0a0gi7j55 f0; uint8_t f1; uint8_t pe[7]; } gm_tqfre2519u2bg;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; } f1; } gm_tqgtd5gtgj65s;
_Static_assert(sizeof(gm_trlabqsjjp0ds) == 16 && _Alignof(gm_trlabqsjjp0ds) == 4 && offsetof(gm_trlabqsjjp0ds, f0) == 0 && offsetof(gm_trlabqsjjp0ds, f1) == 12, "layout of `(Span, Ty)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_t3d480iurj7vi) == 48 && _Alignof(gm_t3d480iurj7vi) == 16 && offsetof(gm_t3d480iurj7vi, f0) == 0 && offsetof(gm_t3d480iurj7vi, f1) == 16, "layout of `Unsup!u128`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { uint64_t f0; uint64_t f1; gm_tqfre2519u2bg f2; } gm_t44l029marmgu;
_Static_assert(sizeof(gm_t4rau9abddl2u) == 104 && _Alignof(gm_t4rau9abddl2u) == 8 && offsetof(gm_t4rau9abddl2u, f0) == 0 && offsetof(gm_t4rau9abddl2u, f1) == 8 && offsetof(gm_t4rau9abddl2u, f2) == 48 && offsetof(gm_t4rau9abddl2u, f3) == 88, "layout of `SiteConst`");
_Static_assert(sizeof(gm_t57euh612ligr) == 32 && _Alignof(gm_t57euh612ligr) == 8 && offsetof(gm_t57euh612ligr, f0) == 0 && offsetof(gm_t57euh612ligr, f1) == 24, "layout of `?BitsLayout`");
_Static_assert(sizeof(gm_t5o0tpv5jka2l) == 40 && _Alignof(gm_t5o0tpv5jka2l) == 8 && offsetof(gm_t5o0tpv5jka2l, f0) == 0 && offsetof(gm_t5o0tpv5jka2l, f1) == 8, "layout of `Unsup!string`");
_Static_assert(sizeof(gm_t651kbmas7o9b) == 48 && _Alignof(gm_t651kbmas7o9b) == 8 && offsetof(gm_t651kbmas7o9b, f0) == 0 && offsetof(gm_t651kbmas7o9b, f1) == 8, "layout of `(usize, Reloc)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { unsigned __int128 v0; double v1; uint8_t v2; void * v3; gm_tkaapcii86udk v4; gm_to6glrduves6o v5; void * v6; void * v7; void * v8; gm_ttggq7ng4kp3p v9; uint32_t v10; gm_ttggq7ng4kp3p v11; gm_ttggq7ng4kp3p v12; } f1; } gm_t6evimt84lndq;
_Static_assert(sizeof(gm_t6gmaa61uhmt2) == 48 && _Alignof(gm_t6gmaa61uhmt2) == 8 && offsetof(gm_t6gmaa61uhmt2, f0) == 0 && offsetof(gm_t6gmaa61uhmt2, f1) == 8, "layout of `Unsup!Reloc`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
typedef struct { uint64_t f0; gm_tq7qjpkmqmc5s f1; } gm_t964gsbl2irde;
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tebui0ra1048a) == 56 && _Alignof(gm_tebui0ra1048a) == 8 && offsetof(gm_tebui0ra1048a, f0) == 0 && offsetof(gm_tebui0ra1048a, f1) == 8, "layout of `Unsup!ConstsText`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_tl8q535sl1cmf v1; } f1; } gm_thurhjcd6q4tj;
_Static_assert(sizeof(gm_tk185lmqcc3fc) == 40 && _Alignof(gm_tk185lmqcc3fc) == 8 && offsetof(gm_tk185lmqcc3fc, f0) == 0 && offsetof(gm_tk185lmqcc3fc, f1) == 32, "layout of `?CellLayout`");
_Static_assert(sizeof(gm_tl8q535sl1cmf) == 104 && _Alignof(gm_tl8q535sl1cmf) == 8 && offsetof(gm_tl8q535sl1cmf, f0) == 0 && offsetof(gm_tl8q535sl1cmf, f1) == 16 && offsetof(gm_tl8q535sl1cmf, f2) == 24 && offsetof(gm_tl8q535sl1cmf, f3) == 64, "layout of `EvalCell`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_to6glrduves6o) == 32 && _Alignof(gm_to6glrduves6o) == 8 && offsetof(gm_to6glrduves6o, f0) == 0 && offsetof(gm_to6glrduves6o, f1) == 24, "layout of `(start: Place, len: u64)`");
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_tq7qjpkmqmc5s) == 104 && _Alignof(gm_tq7qjpkmqmc5s) == 8 && offsetof(gm_tq7qjpkmqmc5s, f0) == 0 && offsetof(gm_tq7qjpkmqmc5s, f1) == 8 && offsetof(gm_tq7qjpkmqmc5s, f2) == 24 && offsetof(gm_tq7qjpkmqmc5s, f3) == 32 && offsetof(gm_tq7qjpkmqmc5s, f4) == 40 && offsetof(gm_tq7qjpkmqmc5s, f5) == 48 && offsetof(gm_tq7qjpkmqmc5s, f6) == 56 && offsetof(gm_tq7qjpkmqmc5s, f7) == 80 && offsetof(gm_tq7qjpkmqmc5s, f8) == 96, "layout of `GlobalInfo`");
_Static_assert(sizeof(gm_tqfre2519u2bg) == 48 && _Alignof(gm_tqfre2519u2bg) == 8 && offsetof(gm_tqfre2519u2bg, f0) == 0 && offsetof(gm_tqfre2519u2bg, f1) == 40, "layout of `?Reloc`");
_Static_assert(sizeof(gm_tqgtd5gtgj65s) == 40 && _Alignof(gm_tqgtd5gtgj65s) == 8 && offsetof(gm_tqgtd5gtgj65s, f0) == 0 && offsetof(gm_tqgtd5gtgj65s, f1) == 8, "layout of `Unsup!()`");
_Static_assert(sizeof(gm_t44l029marmgu) == 64 && _Alignof(gm_t44l029marmgu) == 8 && offsetof(gm_t44l029marmgu, f0) == 0 && offsetof(gm_t44l029marmgu, f1) == 8 && offsetof(gm_t44l029marmgu, f2) == 16, "layout of `CField`");
typedef struct { uint64_t f0; gm_t44l029marmgu f1; } gm_t4d3fc8larde9;
_Static_assert(sizeof(gm_t6evimt84lndq) == 48 && _Alignof(gm_t6evimt84lndq) == 16 && offsetof(gm_t6evimt84lndq, f0) == 0 && offsetof(gm_t6evimt84lndq, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_t964gsbl2irde) == 112 && _Alignof(gm_t964gsbl2irde) == 8 && offsetof(gm_t964gsbl2irde, f0) == 0 && offsetof(gm_t964gsbl2irde, f1) == 8, "layout of `(usize, GlobalInfo)`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
typedef struct { uint64_t f0; uint8_t p1[8]; gm_t6evimt84lndq f1; } gm_thf8as07kj3uj;
_Static_assert(sizeof(gm_thurhjcd6q4tj) == 112 && _Alignof(gm_thurhjcd6q4tj) == 8 && offsetof(gm_thurhjcd6q4tj, f0) == 0 && offsetof(gm_thurhjcd6q4tj, f1) == 8, "layout of `Unsup!EvalCell`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbil905j7kv47 f2; } gm_tn8h8p6g79tcs;
_Static_assert(sizeof(gm_t4d3fc8larde9) == 72 && _Alignof(gm_t4d3fc8larde9) == 8 && offsetof(gm_t4d3fc8larde9, f0) == 0 && offsetof(gm_t4d3fc8larde9, f1) == 8, "layout of `(usize, CField)`");
_Static_assert(sizeof(gm_thf8as07kj3uj) == 64 && _Alignof(gm_thf8as07kj3uj) == 16 && offsetof(gm_thf8as07kj3uj, f0) == 0 && offsetof(gm_thf8as07kj3uj, f1) == 16, "layout of `(usize, Value)`");
_Static_assert(sizeof(gm_tn8h8p6g79tcs) == 72 && _Alignof(gm_tn8h8p6g79tcs) == 8 && offsetof(gm_tn8h8p6g79tcs, f0) == 0 && offsetof(gm_tn8h8p6g79tcs, f1) == 16 && offsetof(gm_tn8h8p6g79tcs, f2) == 24, "layout of `VariantDef`");
struct gm_fr_addr_name_g5lrlt3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_adt_r1a98jq {
    gm_frame h;
    void * ret;
};
struct gm_fr_align_of_k6eqqrn {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_align_uu2harl {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_bit_width_u86m8ir {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_bits_layout_23rect9 {
    gm_frame h;
    gm_t57euh612ligr ret;
};
struct gm_fr_bits_of_ilgn83m {
    gm_frame h;
    gm_t6evimt84lndq l1; /* v */
    gm_t6evimt84lndq l17; /* x */
    gm_t3d480iurj7vi ret;
};
struct gm_fr_c_fields_f08m9d6 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_tolo0a0gi7j55 l7; /* r */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_callee_name_4k9m9s6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_cell_storage_1rtp280 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_cell_type_0jgf3ue {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_const_id_2mlh0og {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_const_storage_0d7nj5d {
    gm_frame h;
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_emit_mut_const_gotpisg {
    gm_frame h;
    gm_tolo0a0gi7j55 l10; /* r */
    gm_b0_1 ret;
};
struct gm_fr_emit_static_const_9m70d5v {
    gm_frame h;
    gm_tolo0a0gi7j55 l11; /* r */
    gm_trqfvmjtt4sij l12; /* fields */
    gm_trqfvmjtt4sij l13; /* vals */
    gm_t44l029marmgu l17; /* f */
    gm_tolo0a0gi7j55 l18; /* r */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_3m66thb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_73v4ttb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_7hq6cu2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_7i0ji8v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8rccll4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_9l5qolm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_al38tsc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s1lbe5s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_eval_static_cell_vj65jm2 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* bytes */
    gm_trqfvmjtt4sij l7; /* relocs */
    gm_thurhjcd6q4tj ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_1a29m1r {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_format_0o96lei {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_17eulka {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_317bju7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8n626pi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8sjjbd9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_be3fee1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_bi036vc {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_fsfutor {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_iud76sn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ls4vqjl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_lssl9in {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_r5l0fd3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ucmo647 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vcn0135 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_gen_consts_6ibghrc {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* types */
    gm_trqfvmjtt4sij l2; /* decls */
    gm_trqfvmjtt4sij l3; /* init */
    gm_trqfvmjtt4sij l4; /* evaluated */
    gm_trqfvmjtt4sij l7; /* global_decls */
    gm_tq7qjpkmqmc5s l11; /* gl */
    gm_trqfvmjtt4sij l18; /* tls_init */
    gm_trqfvmjtt4sij l21; /* bytes */
    gm_trqfvmjtt4sij l24; /* relocs */
    gm_tolo0a0gi7j55 l28; /* r */
    gm_t4c7ipjj9s3fp l31; /* name_to_idx */
    gm_trqfvmjtt4sij l32; /* eligible */
    gm_trqfvmjtt4sij l33; /* state */
    gm_trqfvmjtt4sij l37; /* order */
    gm_t4c7ipjj9s3fp l41; /* layouts */
    gm_t4rau9abddl2u l52; /* sc */
    gm_trqfvmjtt4sij l54; /* relocs */
    gm_tebui0ra1048a ret;
};
struct gm_fr_get_5ktivom {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_get_espvf96 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_get_pk8ncss {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_hash_map_lljdp3h {
    gm_frame h;
    gm_t4c7ipjj9s3fp ret;
};
struct gm_fr_hash_map_pmtva9d {
    gm_frame h;
    gm_t4c7ipjj9s3fp ret;
};
struct gm_fr_keyed_h72lrop {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_kind_ghvav22 {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_layout_of_e6hfj1r {
    gm_frame h;
    gm_tbccvikg6b96e ret;
};
struct gm_fr_list_5dhgg4i {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kpclbhb {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_opmir2c {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s83jn2q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_u7o3jhi {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_nullable_pointer_7qfmn6o {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_offsets_eh6vfle {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_order_cell_8gskdsr {
    gm_frame h;
    gm_tolo0a0gi7j55 l8; /* r */
    gm_b0_1 ret;
};
struct gm_fr_place_reloc_blfij5d {
    gm_frame h;
    gm_tpautr4br7h3l l16; /* sd */
    gm_t6gmaa61uhmt2 ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_dffnss0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_dvmnsfc {
    gm_frame h;
    gm_t44l029marmgu l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_nvjv3ds {
    gm_frame h;
    gm_tl8q535sl1cmf l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_ucgmlo2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vd1290p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vgtfcjf {
    gm_frame h;
    gm_tolo0a0gi7j55 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jc1rn8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5kecngu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hkmvuvc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ng75pjh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_qjfp3i6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reloc_const_expr_n0npv0j {
    gm_frame h;
    gm_tolo0a0gi7j55 l0; /* r */
    gm_t44l029marmgu l8; /* f */
    gm_b16_8 ret;
};
struct gm_fr_relocs_static_ok_hk7ipev {
    gm_frame h;
    gm_tolo0a0gi7j55 l6; /* r */
    uint8_t ret;
};
struct gm_fr_reserve_d1qo8mf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_show_5qbi623 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_size_dmhtkib {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_size_of_k0fluj2 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_sort_by_hsjpciu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_store_int_mfkaqk5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_to_i128_o7ud1ue {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_ta24rd13gupia ret;
};
struct gm_fr_unsupported_531q51r {
    gm_frame h;
    gm_t08olq97rscn3 ret;
};
struct gm_fr_value_bytes_qm8egmj {
    gm_frame h;
    gm_t6evimt84lndq l1; /* v */
    gm_tn8h8p6g79tcs l27; /* vd */
    gm_t6evimt84lndq l38; /* x */
    gm_t6evimt84lndq l44; /* x */
    gm_tpautr4br7h3l l46; /* sd */
    gm_t6evimt84lndq l53; /* x */
    gm_tolo0a0gi7j55 l61; /* r */
    gm_tolo0a0gi7j55 l66; /* r */
    gm_tqgtd5gtgj65s ret;
};
struct gm_fr_write_28ae9gk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_2ccar5c {
    gm_frame h;
    gm_tmr5oep1578tb l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_80k6mh9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_byte_list_dej7q8h {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_d3cj035 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_dhp21l9 {
    gm_frame h;
    gm_tftksr4op114e l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_e5h23ca {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_h3an7cv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_kckisnd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_lket48d {
    gm_frame h;
    gm_teqsi7sd08g9f l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_mtgbab8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_qbs7gku {
    gm_frame h;
    gm_th2d9c7aju8hp l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_r09b5s4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_snsbmln {
    gm_frame h;
    gm_tftksr4op114e l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_tfcldh0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_th5g0ba {
    gm_frame h;
    gm_thddbqb6snabm l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_write_ufh35j8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_vlrefbu {
    gm_frame h;
    gm_thddbqb6snabm l1; /* args */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq0ogca82g1f(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_addr_name_g5lrlt3(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_addr_name_g5lrlt3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void * gm_f_adt_r1a98jq(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_k6eqqrn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_k6eqqrn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_uu2harl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_align_uu2harl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_array_th8sdi3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_array_th8sdi3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) uint32_t gm_f_bit_width_u86m8ir(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint32_t gm_f_bit_width_u86m8ir_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_bits_layout_23rect9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_bits_layout_23rect9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_bits_layout_u6kkccp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_bits_layout_u6kkccp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_bits_of_ilgn83m(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_bits_of_ilgn83m_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_c_fields_f08m9d6(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_c_fields_f08m9d6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_c_string_n7h27b3(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_c_string_n7h27b3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_callee_name_4k9m9s6(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_callee_name_4k9m9s6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_cell_storage_1rtp280(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_cell_storage_1rtp280_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_cell_type_0jgf3ue(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_id_2mlh0og(void * a0, gm_cseahvg8v7p0vs a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) void gm_f_const_storage_0d7nj5d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_const_storage_0d7nj5d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) void gm_f_deinit_km9l340(void * a0);
__attribute__((aligned(4))) void gm_f_deinit_nvuvq05(void * a0);
__attribute__((aligned(4))) void gm_f_drain_leoibma(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_drain_leoibma_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_mut_const_gotpisg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, uint64_t a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_mut_const_gotpisg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, uint64_t a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_static_const_9m70d5v(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, uint64_t a3, gm_b16_8 a4, gm_b16_8 a5, void * a6, uint64_t a7);
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_static_const_9m70d5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, uint64_t a3, gm_b16_8 a4, gm_b16_8 a5, void * a6, uint64_t a7);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3m66thb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7hq6cu2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7i0ji8v(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8rccll4(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_9l5qolm(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_al38tsc(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
__attribute__((aligned(4))) void gm_f_eval_static_cell_vj65jm2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_eval_static_cell_vj65jm2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint32_t gm_f_field_bits_2ktfm1k(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint32_t gm_f_field_bits_2ktfm1k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_8gjlcrm(void * a0, void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_kfnukt3(void * a0, void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ovslcai(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_1a29m1r(void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_name_6n34573(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_name_6n34573_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_fn_ptr_type_plain_bi8eu4l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_fn_ptr_type_plain_bi8eu4l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0o96lei(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0o96lei_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_17eulka(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_17eulka_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2kt92vg(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2kt92vg_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_317bju7(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_317bju7_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8sjjbd9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8sjjbd9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_be3fee1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_be3fee1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bi036vc(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bi036vc_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fjqj2pj(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fjqj2pj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fsfutor(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fsfutor_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_glvt617(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_glvt617_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iud76sn(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iud76sn_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ls4vqjl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ls4vqjl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lssl9in(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lssl9in_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r5l0fd3(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r5l0fd3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ucmo647(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ucmo647_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vcn0135(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vcn0135_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_gen_consts_6ibghrc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_gen_consts_6ibghrc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_5ktivom(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_espvf96(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_get_pj05jgr(void *gm_out, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_pk8ncss(void * a0, gm_trlabqsjjp0ds a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_global_tag_gs7s3p6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_global_tag_gs7s3p6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_hash_map_lljdp3h(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_hash_map_lljdp3h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_hash_map_pmtva9d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_hash_map_pmtva9d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_text_4aekv10(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_hash_text_4aekv10_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_introsort_m5ar80l(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) uint8_t gm_f_is_nullable_pointer_nkie06s(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_plain_qr08i40(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_plain_qr08i40_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_keyed_h72lrop(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_keyed_h72lrop_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_kind_ghvav22(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kpclbhb(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kpclbhb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_opmir2c(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_opmir2c_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_u7o3jhi(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_u7o3jhi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_module_key_m4hm4f5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_module_key_m4hm4f5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_needs_wrapper_ktlbb7i(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_needs_wrapper_ktlbb7i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_nullable_pointer_7qfmn6o(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_order_cell_8gskdsr(void *env, gm_node *cx, gm_node *inst, uint64_t a0, gm_b16_8 a1, void * a2, gm_b16_8 a3, gm_b16_8 a4, void * a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_order_cell_8gskdsr_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, gm_b16_8 a1, void * a2, gm_b16_8 a3, gm_b16_8 a4, void * a5);
__attribute__((aligned(4))) void gm_f_place_reloc_blfij5d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, uint64_t a3);
__attribute__((aligned(4))) void gm_f_place_reloc_blfij5d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, uint64_t a3);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_dffnss0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_dffnss0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_dvmnsfc(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_dvmnsfc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nvjv3ds(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nvjv3ds_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vgtfcjf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vgtfcjf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_os4166r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_os4166r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_qoojoqv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_qoojoqv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_uldb5pe(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_uldb5pe_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_queue_cd51r8c(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_queue_cd51r8c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jc1rn8(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jc1rn8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5kecngu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5kecngu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ng75pjh(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ng75pjh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qjfp3i6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qjfp3i6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_reloc_const_expr_n0npv0j(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_reloc_const_expr_n0npv0j_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) uint8_t gm_f_relocs_static_ok_hk7ipev(uint64_t a0, gm_b16_8 a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_sort_by_hsjpciu(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_static_bytes_u0uvco3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_static_bytes_u0uvco3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_store_int_mfkaqk5(void * a0, gm_b16_8 a1, uint64_t a2, unsigned __int128 a3, uint64_t a4);
__attribute__((aligned(4))) void gm_f_to_i128_4k46qfq(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) void gm_f_to_i128_o7ud1ue(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_unique_fba8sj3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_unique_fba8sj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_unsupported_531q51r(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_unsupported_531q51r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_value_bytes_qm8egmj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, uint64_t a4, void * a5);
__attribute__((aligned(4))) void gm_f_value_bytes_qm8egmj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, uint64_t a4, void * a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_28ae9gk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_28ae9gk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2ccar5c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2ccar5c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_5qef5td(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_5qef5td_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_80k6mh9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_80k6mh9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_av01663(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_av01663_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_b4h5rbv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_b4h5rbv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_bbokkis(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_bbokkis_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_byte_list_dej7q8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_byte_list_dej7q8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_d3cj035(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_d3cj035_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_dhp21l9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_dhp21l9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_e5h23ca(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_e5h23ca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_f98j2rj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_f98j2rj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_h3an7cv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_h3an7cv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_isshs6q(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_isshs6q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kckisnd(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kckisnd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_lket48d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_lket48d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_mtgbab8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_mtgbab8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oootva6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oootva6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qbs7gku(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qbs7gku_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_r09b5s4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_r09b5s4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_s3v41br(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_s3v41br_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_sbqfppm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_sbqfppm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_snsbmln(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_snsbmln_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_tfcldh0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_tfcldh0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_th5g0ba(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_th5g0ba_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ufh35j8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ufh35j8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uicjqsf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uicjqsf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uqn5uk3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uqn5uk3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_vi4sncs(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_vi4sncs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_vlrefbu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_vlrefbu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const uint8_t gm_s05crl6fa1at4[6];
extern const uint8_t gm_s0ggo8ek7kfrt[34];
extern const uint8_t gm_s17ncdq0e5tgu[62];
extern const uint8_t gm_s1rmhdquo3v18[29];
extern const uint8_t gm_s2uimijqjekbd[67];
extern const uint8_t gm_s31vj4bjbj0gj[36];
extern const uint8_t gm_s3js9g3l46oiv[40];
extern const uint8_t gm_s46hd12jj0ijn[17];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s4uh56rj82cu6[31];
extern const uint8_t gm_s52bclt1m0fbl[76];
extern const uint8_t gm_s5oqt1mft8410[53];
extern const uint8_t gm_s61h006kvv5be[72];
extern const uint8_t gm_s61jd5hctkcmt[38];
extern const uint8_t gm_s67fd8s6hf84e[24];
extern const uint8_t gm_s7ttvgqmjpk0c[43];
extern const uint8_t gm_s90j02icbftec[25];
extern const uint8_t gm_sa6mes8ijqmmk[30];
extern const uint8_t gm_sanq51h4cqdch[36];
extern const uint8_t gm_sb23d14sh050p[29];
extern const uint8_t gm_sb8jvk2vbau9p[25];
extern const uint8_t gm_sbbavs945cjhp[32];
extern const uint8_t gm_sbe61ep7tock5[5];
extern const uint8_t gm_sbe7f0bkvca75[43];
extern const uint8_t gm_scc54gv4a7k04[6];
extern const uint8_t gm_sdsb9longvn22[40];
extern const uint8_t gm_se086kcoth5un[17];
extern const uint8_t gm_sfa00o5gkcj29[5];
extern const uint8_t gm_sfali8nl85hc9[25];
extern const uint8_t gm_sg1uf2uigo01q[27];
extern const uint8_t gm_sg398rgmck67b[4];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sgiqpj781s1a9[36];
extern const uint8_t gm_sgovtffcl93pk[15];
extern const uint8_t gm_sgspc9im84cfh[25];
extern const uint8_t gm_sikpqtja8pqpv[3];
extern const uint8_t gm_sj7e2l95sfllk[48];
extern const uint8_t gm_skff6pclobvnu[40];
extern const uint8_t gm_sl5h9isb3bijl[5];
extern const uint8_t gm_slpqve1dqssq0[8];
extern const uint8_t gm_sobs7l750ifvi[21];
extern const uint8_t gm_socknrofaf9dl[22];
extern const uint8_t gm_sq9qefps1uqei[10];
extern const uint8_t gm_sqrl3kgomorsv[39];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srct41kcig385p4[];
extern const char gm_srcuro7l7pd15c2[];
extern const uint8_t gm_sri1d6adh4kkk[11];
extern const uint8_t gm_srkn4fhfje3di[66];
extern const uint8_t gm_srrspu7tkeoug[68];
extern const uint8_t gm_sse9uo3ffn4rj[167];
extern const uint8_t gm_sshlmlg0kjl8a[19];
extern const uint8_t gm_storp3otq7orh[59];
extern const uint8_t gm_svlcdvcv2bp94[24];
extern const uint8_t gm_svli4h2db9erk[7];
extern const gm_tmpl gm_tpl1nu6rmh8q2pa;
extern const gm_tmpl gm_tpl2sqtkpkf81in;
extern const gm_tmpl gm_tpl2utldc2k4g4b;
extern const gm_tmpl gm_tpl3crcnfsq9afg;
extern const gm_tmpl gm_tpl52qe1v3f7tr8;
extern const gm_tmpl gm_tpl5i8vi7ph4hfi;
extern const gm_tmpl gm_tpl5ldtdub2029b;
extern const gm_tmpl gm_tpl6uesap599qjt;
extern const gm_tmpl gm_tpl7b4l0929mgk1;
extern const gm_tmpl gm_tpl7ccc6t8gfo85;
extern const gm_tmpl gm_tpl7jm92eald8b2;
extern const gm_tmpl gm_tpl7oj2vfshts60;
extern const gm_tmpl gm_tpl86pqqgq5ch0o;
extern const gm_tmpl gm_tpl8un84v07fkn8;
extern const gm_tmpl gm_tplahe50smef36f;
extern const gm_tmpl gm_tple34dj6br49e3;
extern const gm_tmpl gm_tplei8v65ors6jc;
extern const gm_tmpl gm_tplf13m40qk0qd0;
extern const gm_tmpl gm_tplf9crpl3nv17l;
extern const gm_tmpl gm_tpli08vvf1bckj4;
extern const gm_tmpl gm_tpli9foo8ib8qrk;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplnhago9qukj35;
extern const gm_tmpl gm_tplokvovhsdbec1;
extern const gm_tmpl gm_tplq0mvos8lisnf;
extern const gm_tmpl gm_tplq75gqr5tvlmd;
extern const gm_tmpl gm_tplqc1ev2l2fda9;
extern const gm_tmpl gm_tplqh3e2aojp71u;
extern const gm_tmpl gm_tplss5b4q9est2j;
extern const gm_tmpl gm_tplt5hu85fc8epn;
extern const gm_tmpl gm_tplu7gq2cm8aanh;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_addr_name_g5lrlt3(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_addr_name_g5lrlt3 F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 161u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint8_t t4 = gm_f_needs_wrapper_ktlbb7i((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t4) {
        void * t5 = gm_l0;
        uint32_t t6 = gm_l1;
        gm_b16_8 t7 = gm_f_fn_name_6n34573((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t8;
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t7);
        gm_b16_8 t9 = gm_f_format_bi036vc((void *)NULL, cx, NULL, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        F.ret = t10;
        goto gm_fret;
    }
    void * t11 = gm_l0;
    uint32_t t12 = gm_l1;
    gm_b16_8 t13 = gm_f_callee_name_4k9m9s6((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_addr_name_g5lrlt3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_addr_name_g5lrlt3 F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 161u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint8_t t4 = gm_f_needs_wrapper_ktlbb7i_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    if (t4) {
        void * t5 = gm_l0;
        uint32_t t6 = gm_l1;
        gm_b16_8 t7 = gm_f_fn_name_6n34573_sso7d0d((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t8;
        GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t7);
        gm_b16_8 t9 = gm_f_format_bi036vc_sso7d0d((void *)NULL, cx, NULL, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        F.ret = t10;
        goto gm_fret;
    }
    void * t11 = gm_l0;
    uint32_t t12 = gm_l1;
    gm_b16_8 t13 = gm_f_callee_name_4k9m9s6_sso7d0d((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void * gm_f_adt_r1a98jq(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_adt_r1a98jq F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 1184));
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t3) + 1184) + 8));
    uint32_t t6 = gm_l1;
    if ((uintptr_t)t6 >= (uintptr_t)(t5)) gm_trap_index((uintptr_t)t6, t5, gm_srct41kcig385p4, 134, 62);
    void * t7 = (void *)(((uint8_t *)t4) + (uintptr_t)t6 * 208);
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_k6eqqrn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_of_k6eqqrn F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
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
inline __attribute__((aligned(4))) uint64_t gm_f_align_of_k6eqqrn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_of_k6eqqrn F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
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
inline __attribute__((aligned(4))) uint64_t gm_f_align_uu2harl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_uu2harl F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint64_t t5 = gm_f_align_of_k6eqqrn((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint64_t gm_f_align_uu2harl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_uu2harl F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint64_t t5 = gm_f_align_of_k6eqqrn_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint32_t gm_f_bit_width_u86m8ir(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_bit_width_u86m8ir F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint32_t t5 = gm_f_field_bits_2ktfm1k((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint32_t gm_f_bit_width_u86m8ir_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_bit_width_u86m8ir F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint32_t t5 = gm_f_field_bits_2ktfm1k_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) void gm_f_bits_layout_23rect9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_bits_layout_23rect9 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_bits_layout_u6kkccp((void *)&(*(gm_t57euh612ligr *)gm_out), (void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) void gm_f_bits_layout_23rect9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_bits_layout_23rect9 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_bits_layout_u6kkccp_sso7d0d((void *)&(*(gm_t57euh612ligr *)gm_out), (void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_callee_name_4k9m9s6(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_callee_name_4k9m9s6 F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_b16_8 t4 = gm_f_fn_name_6n34573((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_callee_name_4k9m9s6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_callee_name_4k9m9s6 F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_b16_8 t4 = gm_f_fn_name_6n34573_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
    void * t3 = (void *)(((uint8_t *)t2) + 2272);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3m66thb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3m66thb F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 56)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_73v4ttb F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7hq6cu2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_7hq6cu2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7i0ji8v(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_7i0ji8v F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8rccll4(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8rccll4 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_9l5qolm(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_9l5qolm F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 104)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_al38tsc(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_al38tsc F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s1lbe5s F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_0cs85gs F;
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 96, 8);
    uint64_t t10 = r7;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t12 = (t10 < t11);
    if (t12) {
        void * t13 = gm_l0;
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t15 = gm_l1;
        gm_b0_1 t16 = gm_f_regrow_3cp9o8d((void *)NULL, cx, NULL, t13, t14, t15);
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
        if (o23) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 100, 36);
        uint64_t t24 = r22;
        uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)t19;
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 1);
    }
    void * t28 = gm_l0;
    void * t29 = gm_l0;
    void * t30 = GM_LD(void *, ((uint8_t *)t29));
    uint64_t t31 = gm_l2;
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t r33; bool o34 = __builtin_add_overflow(t31, t32, &r33);
    if (o34) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 102, 30);
    uint64_t t35 = r33;
    uint64_t t36 = ((uintptr_t)t35) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 1)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_0cs85gs F;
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 96, 8);
    uint64_t t10 = r7;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t12 = (t10 < t11);
    if (t12) {
        void * t13 = gm_l0;
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        gm_b16_8 t15 = gm_l1;
        gm_b0_1 t16 = gm_f_regrow_3cp9o8d_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        if (o23) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 100, 36);
        uint64_t t24 = r22;
        uint64_t t25 = ((uintptr_t)t24) - (uintptr_t)t19;
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 1);
    }
    void * t28 = gm_l0;
    void * t29 = gm_l0;
    void * t30 = GM_LD(void *, ((uint8_t *)t29));
    uint64_t t31 = gm_l2;
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t r33; bool o34 = __builtin_add_overflow(t31, t32, &r33);
    if (o34) gm_trap("integer overflow in `+`", gm_srcrgc9bkquf6nr, 102, 30);
    uint64_t t35 = r33;
    uint64_t t36 = ((uintptr_t)t35) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 1)));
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
inline __attribute__((aligned(4))) uint8_t gm_f_fn_1a29m1r(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_1a29m1r F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 51u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)t2));
    void * t4 = gm_l1;
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)t4));
    uint8_t t6 = (t3 < t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0o96lei(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_0o96lei F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svli4h2db9erk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqh3e2aojp71u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0o96lei_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_0o96lei F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svli4h2db9erk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqh3e2aojp71u), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_17eulka(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_17eulka F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sq9qefps1uqei));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpli08vvf1bckj4), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_17eulka_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_17eulka F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sq9qefps1uqei));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpli08vvf1bckj4), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_317bju7(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_317bju7 F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s05crl6fa1at4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fjqj2pj((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplq75gqr5tvlmd), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_317bju7_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_317bju7 F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s05crl6fa1at4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fjqj2pj_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplq75gqr5tvlmd), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_8n626pi F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl5h9isb3bijl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(4));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplei8v65ors6jc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8n626pi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_8n626pi F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl5h9isb3bijl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(4));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplei8v65ors6jc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8sjjbd9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8sjjbd9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgovtffcl93pk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(14));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7oj2vfshts60), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8sjjbd9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_8sjjbd9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgovtffcl93pk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(14));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl7oj2vfshts60), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_be3fee1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_be3fee1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sri1d6adh4kkk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq0mvos8lisnf), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_be3fee1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_be3fee1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sri1d6adh4kkk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq0mvos8lisnf), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bi036vc(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_bi036vc F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfa00o5gkcj29));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl86pqqgq5ch0o), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bi036vc_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_bi036vc F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfa00o5gkcj29));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl86pqqgq5ch0o), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fsfutor(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_fsfutor F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdsb9longvn22));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplu7gq2cm8aanh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fsfutor_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_fsfutor F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdsb9longvn22));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplu7gq2cm8aanh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iud76sn(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_iud76sn F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_socknrofaf9dl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(21));
    gm_b16_8 t3 = gm_f_format_fjqj2pj((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl2sqtkpkf81in), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iud76sn_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_iud76sn F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_socknrofaf9dl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(21));
    gm_b16_8 t3 = gm_f_format_fjqj2pj_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl2sqtkpkf81in), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ls4vqjl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ls4vqjl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sobs7l750ifvi));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplf13m40qk0qd0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ls4vqjl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ls4vqjl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sobs7l750ifvi));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplf13m40qk0qd0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lssl9in(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lssl9in F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s90j02icbftec));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_2kt92vg((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl52qe1v3f7tr8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lssl9in_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lssl9in F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s90j02icbftec));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_2kt92vg_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl52qe1v3f7tr8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r5l0fd3(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_r5l0fd3 F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s7ttvgqmjpk0c));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(42));
    gm_b16_8 t3 = gm_f_format_fjqj2pj((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl3crcnfsq9afg), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r5l0fd3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_r5l0fd3 F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s7ttvgqmjpk0c));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(42));
    gm_b16_8 t3 = gm_f_format_fjqj2pj_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl3crcnfsq9afg), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ucmo647(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ucmo647 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sshlmlg0kjl8a));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl2utldc2k4g4b), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ucmo647_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ucmo647 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sshlmlg0kjl8a));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl2utldc2k4g4b), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vcn0135(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vcn0135 F;
    gm_tgbgti82mf879 gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb23d14sh050p));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(28));
    gm_b16_8 t3 = gm_f_format_glvt617((void *)NULL, cx, NULL, &(*(gm_tgbgti82mf879 *)((uint8_t *)a0)), ((void *)&gm_tpl6uesap599qjt), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vcn0135_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vcn0135 F;
    gm_tgbgti82mf879 gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb23d14sh050p));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(28));
    gm_b16_8 t3 = gm_f_format_glvt617_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tgbgti82mf879 *)((uint8_t *)a0)), ((void *)&gm_tpl6uesap599qjt), t2);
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_5ktivom(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_5ktivom F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 149u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_kfnukt3(t2, t3);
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
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 145, 12);
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 16) + 12));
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
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_espvf96(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_espvf96 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 193u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_ovslcai(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tf5srh4mp4b3i t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 145, 12);
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 32) + 24));
    gm_tf5srh4mp4b3i t13;
    GM_ST(uint8_t, (uint8_t *)&t13 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t13 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t13 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[8] = 1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 145, 12);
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
inline __attribute__((aligned(4))) void gm_f_hash_map_lljdp3h(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_hash_map_lljdp3h F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_7hq6cu2();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcbsc23is03ttm, 39, 96);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 32), ((uint64_t)11400714819323198485ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 40), t4);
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
inline __attribute__((aligned(4))) void gm_f_hash_map_lljdp3h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_hash_map_lljdp3h F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_7hq6cu2();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 32), ((uint64_t)11400714819323198485ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 40), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_hash_map_pmtva9d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_hash_map_pmtva9d F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3m66thb();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcbsc23is03ttm, 39, 96);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 32), ((uint64_t)11400714819323198485ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 40), t4);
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
inline __attribute__((aligned(4))) void gm_f_hash_map_pmtva9d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_hash_map_pmtva9d F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3m66thb();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 32), ((uint64_t)11400714819323198485ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 40), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_keyed_h72lrop(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_keyed_h72lrop F;
    void * gm_l0; /* n */
    gm_b16_8 gm_l1; /* prefix */
    gm_b16_8 gm_l2; /* key */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_b16_8 t5 = gm_f_hash_text_4aekv10((void *)NULL, cx, NULL, t4, ((uint64_t)10ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b16_8 t7 = gm_f_format_8n626pi((void *)NULL, cx, NULL, &t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b16_8 t9 = gm_f_unique_fba8sj3((void *)NULL, cx, NULL, t2, t8);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_keyed_h72lrop_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_keyed_h72lrop F;
    void * gm_l0; /* n */
    gm_b16_8 gm_l1; /* prefix */
    gm_b16_8 gm_l2; /* key */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_l2;
    gm_b16_8 t5 = gm_f_hash_text_4aekv10_sso7d0d((void *)NULL, cx, NULL, t4, ((uint64_t)10ULL));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t6j6smj7qoctu t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b16_8 t7 = gm_f_format_8n626pi_sso7d0d((void *)NULL, cx, NULL, &t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b16_8 t9 = gm_f_unique_fba8sj3_sso7d0d((void *)NULL, cx, NULL, t2, t8);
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
inline __attribute__((aligned(4))) void gm_f_kind_ghvav22(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_ghvav22 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&(*(gm_tlehlk3mrhb8h *)gm_out), t4, GM_CONV(gm_csguankko4lmhd, t5));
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 161, 54);
    memmove(gm_out, (((uint8_t *)t3) + (uintptr_t)t5 * 56), 56);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_layout_of_e6hfj1r F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&(*(gm_tbccvikg6b96e *)gm_out), (void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) void gm_f_layout_of_e6hfj1r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_layout_of_e6hfj1r F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_sso7d0d((void *)&(*(gm_tbccvikg6b96e *)gm_out), (void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5dhgg4i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_73v4ttb();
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
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5dhgg4i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_73v4ttb();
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
inline __attribute__((aligned(4))) void gm_f_list_kpclbhb(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kpclbhb F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_9l5qolm();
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
inline __attribute__((aligned(4))) void gm_f_list_kpclbhb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kpclbhb F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_9l5qolm();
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
inline __attribute__((aligned(4))) void gm_f_list_opmir2c(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_opmir2c F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8rccll4();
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
inline __attribute__((aligned(4))) void gm_f_list_opmir2c_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_opmir2c F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8rccll4();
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
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s83jn2q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s1lbe5s();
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
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s83jn2q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s1lbe5s();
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
inline __attribute__((aligned(4))) void gm_f_list_u7o3jhi(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_u7o3jhi F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_7i0ji8v();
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
inline __attribute__((aligned(4))) void gm_f_list_u7o3jhi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_u7o3jhi F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_7i0ji8v();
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
inline __attribute__((aligned(4))) uint8_t gm_f_nullable_pointer_7qfmn6o(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_nullable_pointer_7qfmn6o F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 27u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint8_t t4 = gm_f_is_nullable_pointer_nkie06s(t2, GM_CONV(gm_csguankko4lmhd, t3));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_offsets_eh6vfle F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_of_e6hfj1r((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 16));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_eh6vfle_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_offsets_eh6vfle F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_of_e6hfj1r_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 16));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_dffnss0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_dffnss0 F;
    void * gm_l0; /* l */
    gm_to3r6jqo24gs1 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_al38tsc();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_0jc1rn8((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_dffnss0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_dffnss0 F;
    void * gm_l0; /* l */
    gm_to3r6jqo24gs1 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_al38tsc();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_0jc1rn8_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_dvmnsfc(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_dvmnsfc F;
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
        gm_b16_8 t9 = gm_f_empty_slice_7i0ji8v();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5kecngu((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_dvmnsfc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_dvmnsfc F;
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
        gm_b16_8 t9 = gm_f_empty_slice_7i0ji8v();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5kecngu_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nvjv3ds(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_nvjv3ds F;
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
        gm_b16_8 t9 = gm_f_empty_slice_9l5qolm();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_qjfp3i6((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 104), ((uint8_t *)&F.l1), 104);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 104)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nvjv3ds_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_nvjv3ds F;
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
        gm_b16_8 t9 = gm_f_empty_slice_9l5qolm();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_qjfp3i6_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 104), ((uint8_t *)&F.l1), 104);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 104)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_ucgmlo2 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k4j2gj3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint64_t t15 = gm_l1;
    GM_ST(uint64_t, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_ucgmlo2 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k4j2gj3_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    uint64_t t15 = gm_l1;
    GM_ST(uint64_t, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = gm_l2;
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_vd1290p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s1lbe5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hkmvuvc((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_vd1290p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s1lbe5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hkmvuvc_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vgtfcjf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_vgtfcjf F;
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
        gm_b16_8 t9 = gm_f_empty_slice_8rccll4();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ng75pjh((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vgtfcjf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_vgtfcjf F;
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
        gm_b16_8 t9 = gm_f_empty_slice_8rccll4();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ng75pjh_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jc1rn8(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_0jc1rn8 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jc1rn8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_0jc1rn8 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5kecngu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5kecngu F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5kecngu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5kecngu F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hkmvuvc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hkmvuvc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k4j2gj3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k4j2gj3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ng75pjh(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ng75pjh F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ng75pjh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ng75pjh F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qjfp3i6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_qjfp3i6 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)104ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qjfp3i6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_qjfp3i6 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)104ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_d1qo8mf F;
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
    gm_b16_8 t15 = gm_f_empty_slice_ijtp9lo();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_3cp9o8d((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_d1qo8mf F;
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
    gm_b16_8 t15 = gm_f_empty_slice_ijtp9lo();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_3cp9o8d_sso7d0d((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_5qbi623 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_b16_8 t6 = gm_f_show_kmjeh8s((void *)NULL, cx, NULL, t4, t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_5qbi623_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_show_5qbi623 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_b16_8 t6 = gm_f_show_kmjeh8s_sso7d0d((void *)NULL, cx, NULL, t4, t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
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
        gm_f_list_uvfu1k1_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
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
    gm_b0_1 t8 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_dmhtkib F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint64_t t5 = gm_f_size_of_k0fluj2((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_dmhtkib_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_dmhtkib F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint64_t t5 = gm_f_size_of_k0fluj2_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_k0fluj2 F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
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
inline __attribute__((aligned(4))) uint64_t gm_f_size_of_k0fluj2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_size_of_k0fluj2 F;
    void * gm_l0; /* lay */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbccvikg6b96e gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_f_layout_a5ovnrm_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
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
inline __attribute__((aligned(4))) void gm_f_sort_by_hsjpciu(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_by_hsjpciu F;
    gm_b16_8 gm_l0; /* s */
    gm_closure gm_l1; /* less */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = gm_l1;
    gm_f_introsort_m5ar80l(t2, t3);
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
inline __attribute__((aligned(4))) void gm_f_to_i128_o7ud1ue(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_i128_o7ud1ue F;
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
    gm_f_to_i128_4k46qfq((void *)&(*(gm_ta24rd13gupia *)gm_out), &t2);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_unsupported_531q51r(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_unsupported_531q51r F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_fsfutor((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_tl874t2atnlh3 t6 = gm_l0;
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 28, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 0), t5);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 16), t6);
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
inline __attribute__((aligned(4))) void gm_f_unsupported_531q51r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1) {
    struct gm_fr_unsupported_531q51r F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_fsfutor_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_tl874t2atnlh3 t6 = gm_l0;
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 28, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 0), t5);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t08olq97rscn3 *)gm_out) + 16), t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_28ae9gk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_28ae9gk F;
    void * gm_l0; /* l */
    gm_tgbgti82mf879 gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s17ncdq0e5tgu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b0_1 t4 = gm_f_write_vi4sncs((void *)NULL, cx, NULL, t2, &(*(gm_tgbgti82mf879 *)((uint8_t *)a1)), ((void *)&gm_tpl7ccc6t8gfo85), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_28ae9gk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_28ae9gk F;
    void * gm_l0; /* l */
    gm_tgbgti82mf879 gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s17ncdq0e5tgu));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(61));
    gm_b0_1 t4 = gm_f_write_vi4sncs_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tgbgti82mf879 *)((uint8_t *)a1)), ((void *)&gm_tpl7ccc6t8gfo85), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2ccar5c(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_2ccar5c F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_srrspu7tkeoug));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(67));
    gm_b0_1 t4 = gm_f_write_oootva6((void *)NULL, cx, NULL, t2, &(*(gm_tmr5oep1578tb *)((uint8_t *)a1)), ((void *)&gm_tplnhago9qukj35), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_2ccar5c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_2ccar5c F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_srrspu7tkeoug));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(67));
    gm_b0_1 t4 = gm_f_write_oootva6_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tmr5oep1578tb *)((uint8_t *)a1)), ((void *)&gm_tplnhago9qukj35), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_80k6mh9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_80k6mh9 F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sanq51h4cqdch));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(35));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplokvovhsdbec1), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_80k6mh9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_80k6mh9 F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sanq51h4cqdch));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(35));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplokvovhsdbec1), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_d3cj035(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_d3cj035 F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_se086kcoth5un));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(16));
    gm_b0_1 t5 = gm_f_write_5qef5td((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplf9crpl3nv17l), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_d3cj035_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_d3cj035 F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_se086kcoth5un));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(16));
    gm_b0_1 t5 = gm_f_write_5qef5td_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplf9crpl3nv17l), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_dhp21l9(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_dhp21l9 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1rmhdquo3v18));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b0_1 t4 = gm_f_write_bbokkis((void *)NULL, cx, NULL, t2, &(*(gm_tftksr4op114e *)((uint8_t *)a1)), ((void *)&gm_tplahe50smef36f), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_dhp21l9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_dhp21l9 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1rmhdquo3v18));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b0_1 t4 = gm_f_write_bbokkis_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tftksr4op114e *)((uint8_t *)a1)), ((void *)&gm_tplahe50smef36f), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_e5h23ca(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_e5h23ca F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sj7e2l95sfllk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(47));
    gm_b0_1 t4 = gm_f_write_s3v41br((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpl7b4l0929mgk1), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_e5h23ca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_e5h23ca F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sj7e2l95sfllk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(47));
    gm_b0_1 t4 = gm_f_write_s3v41br_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpl7b4l0929mgk1), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_h3an7cv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_h3an7cv F;
    void * gm_l0; /* l */
    gm_tgbgti82mf879 gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5oqt1mft8410));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b0_1 t4 = gm_f_write_vi4sncs((void *)NULL, cx, NULL, t2, &(*(gm_tgbgti82mf879 *)((uint8_t *)a1)), ((void *)&gm_tpl5ldtdub2029b), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_h3an7cv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_h3an7cv F;
    void * gm_l0; /* l */
    gm_tgbgti82mf879 gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5oqt1mft8410));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b0_1 t4 = gm_f_write_vi4sncs_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tgbgti82mf879 *)((uint8_t *)a1)), ((void *)&gm_tpl5ldtdub2029b), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kckisnd(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_kckisnd F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4uh56rj82cu6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(30));
    gm_b0_1 t4 = gm_f_write_isshs6q((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl8un84v07fkn8), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_kckisnd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_kckisnd F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4uh56rj82cu6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(30));
    gm_b0_1 t4 = gm_f_write_isshs6q_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl8un84v07fkn8), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_lket48d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_lket48d F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_storp3otq7orh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b0_1 t4 = gm_f_write_b4h5rbv((void *)NULL, cx, NULL, t2, &(*(gm_teqsi7sd08g9f *)((uint8_t *)a1)), ((void *)&gm_tplt5hu85fc8epn), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_lket48d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_lket48d F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_storp3otq7orh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(58));
    gm_b0_1 t4 = gm_f_write_b4h5rbv_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_teqsi7sd08g9f *)((uint8_t *)a1)), ((void *)&gm_tplt5hu85fc8epn), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_mtgbab8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_write_mtgbab8 F;
    void * gm_l0; /* l */
    gm_t9qkh0rsooc8d gm_l1; /* args */
    GM_STACK_CHECK(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(2));
    gm_b0_1 t5 = gm_f_write_uqn5uk3((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplk34ojqiaho84), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_mtgbab8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_write_mtgbab8 F;
    void * gm_l0; /* l */
    gm_t9qkh0rsooc8d gm_l1; /* args */
    GM_STACK_CHECK(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(2));
    gm_b0_1 t5 = gm_f_write_uqn5uk3_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplk34ojqiaho84), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qbs7gku(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_qbs7gku F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sse9uo3ffn4rj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(166));
    gm_b0_1 t4 = gm_f_write_sbqfppm((void *)NULL, cx, NULL, t2, &(*(gm_th2d9c7aju8hp *)((uint8_t *)a1)), ((void *)&gm_tplss5b4q9est2j), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_qbs7gku_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_qbs7gku F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sse9uo3ffn4rj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(166));
    gm_b0_1 t4 = gm_f_write_sbqfppm_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_th2d9c7aju8hp *)((uint8_t *)a1)), ((void *)&gm_tplss5b4q9est2j), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_r09b5s4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_write_r09b5s4 F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t2lqu8jsj511d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s46hd12jj0ijn));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(16));
    gm_b0_1 t5 = gm_f_write_uicjqsf((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl7jm92eald8b2), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_r09b5s4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1) {
    struct gm_fr_write_r09b5s4 F;
    void * gm_l0; /* l */
    gm_t2lqu8jsj511d gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t2lqu8jsj511d t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s46hd12jj0ijn));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(16));
    gm_b0_1 t5 = gm_f_write_uicjqsf_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl7jm92eald8b2), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_snsbmln(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_snsbmln F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgspc9im84cfh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
    gm_b0_1 t4 = gm_f_write_bbokkis((void *)NULL, cx, NULL, t2, &(*(gm_tftksr4op114e *)((uint8_t *)a1)), ((void *)&gm_tpli9foo8ib8qrk), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_snsbmln_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_snsbmln F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgspc9im84cfh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
    gm_b0_1 t4 = gm_f_write_bbokkis_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tftksr4op114e *)((uint8_t *)a1)), ((void *)&gm_tpli9foo8ib8qrk), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_tfcldh0(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_tfcldh0 F;
    void * gm_l0; /* l */
    gm_tgbgti82mf879 gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_srkn4fhfje3di));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(65));
    gm_b0_1 t4 = gm_f_write_vi4sncs((void *)NULL, cx, NULL, t2, &(*(gm_tgbgti82mf879 *)((uint8_t *)a1)), ((void *)&gm_tpl1nu6rmh8q2pa), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_tfcldh0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_tfcldh0 F;
    void * gm_l0; /* l */
    gm_tgbgti82mf879 gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_srkn4fhfje3di));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(65));
    gm_b0_1 t4 = gm_f_write_vi4sncs_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tgbgti82mf879 *)((uint8_t *)a1)), ((void *)&gm_tpl1nu6rmh8q2pa), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_th5g0ba(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_th5g0ba F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s61h006kvv5be));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(71));
    gm_b0_1 t4 = gm_f_write_f98j2rj((void *)NULL, cx, NULL, t2, &(*(gm_thddbqb6snabm *)((uint8_t *)a1)), ((void *)&gm_tple34dj6br49e3), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_th5g0ba_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_th5g0ba F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s61h006kvv5be));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(71));
    gm_b0_1 t4 = gm_f_write_f98j2rj_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_thddbqb6snabm *)((uint8_t *)a1)), ((void *)&gm_tple34dj6br49e3), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ufh35j8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_ufh35j8 F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s61jd5hctkcmt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b0_1 t4 = gm_f_write_av01663((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl5i8vi7ph4hfi), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_ufh35j8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_ufh35j8 F;
    void * gm_l0; /* l */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s61jd5hctkcmt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b0_1 t4 = gm_f_write_av01663_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl5i8vi7ph4hfi), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_vlrefbu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_vlrefbu F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s52bclt1m0fbl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(75));
    gm_b0_1 t4 = gm_f_write_f98j2rj((void *)NULL, cx, NULL, t2, &(*(gm_thddbqb6snabm *)((uint8_t *)a1)), ((void *)&gm_tplqc1ev2l2fda9), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_vlrefbu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_write_vlrefbu F;
    void * gm_l0; /* l */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s52bclt1m0fbl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(75));
    gm_b0_1 t4 = gm_f_write_f98j2rj_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_thddbqb6snabm *)((uint8_t *)a1)), ((void *)&gm_tplqc1ev2l2fda9), t3);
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
__attribute__((aligned(4))) void gm_f_bits_of_ilgn83m(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_bits_of_ilgn83m F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint8_t gm_l3; /* b */
    unsigned __int128 gm_l4; /* bits */
    uint32_t gm_l5; /* w */
    uint32_t gm_l6; /* index */
    uint32_t gm_l7; /* id */
    gm_t88rcucg1b7uk gm_l8; /* tag_ty */
    gm_b16_8 gm_l9; /* variants */
    __int128 gm_l10; /* tag */
    void * gm_l11; /* a */
    gm_tcmkompbl09il gm_l12; /* bl */
    unsigned __int128 gm_l13; /* raw */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* k */
    gm_tov4mtrfp5e7v gm_l18; /* f */
    GM_STACK_CHECK(&F, 1712u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t3d480iurj7vi gm_l19;
    gm_t3d480iurj7vi gm_l20;
    gm_t3d480iurj7vi gm_l21;
    gm_t3d480iurj7vi gm_l22;
    gm_tlehlk3mrhb8h gm_l23;
    gm_t3d480iurj7vi gm_l24;
    gm_ta24rd13gupia gm_l25;
    gm_t57euh612ligr gm_l26;
    gm_thf8as07kj3uj gm_l27;
    gm_t3d480iurj7vi gm_l28;
    {
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)2ULL));
            if (!t18) {
                goto gm_lb2;
            }
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
            gm_l3 = t19;
            uint8_t t20 = gm_l3;
            if (t20) {
                GM_ST(uint8_t, (uint8_t *)&gm_l20 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l20 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l20 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l20 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l20 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l20 + 40, 0);
                ((uint8_t *)&gm_l20)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l20 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
            } else {
                GM_ST(uint8_t, (uint8_t *)&gm_l20 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l20 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l20 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l20 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l20 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l20 + 40, 0);
                ((uint8_t *)&gm_l20)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l20 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            }
            memmove(((uint8_t *)&gm_l19), ((uint8_t *)&gm_l20), 48);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
            if (!t22) {
                goto gm_lb3;
            }
            unsigned __int128 t23 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
            gm_l4 = t23;
            void * t24 = gm_l0;
            void * t25 = (void *)(((uint8_t *)t24) + 8);
            gm_t88rcucg1b7uk t26 = gm_l2;
            uint32_t t27 = gm_f_bit_width_u86m8ir((void *)NULL, cx, NULL, t25, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t27;
            uint32_t t28 = gm_l5;
            uint8_t t29 = (t28 >= ((uint32_t)128ULL));
            if (t29) {
                unsigned __int128 t30 = gm_l4;
                GM_ST(uint8_t, (uint8_t *)&gm_l21 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l21 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l21 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l21 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l21 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l21 + 40, 0);
                ((uint8_t *)&gm_l21)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l21 + 16), t30);
            } else {
                unsigned __int128 t31 = gm_l4;
                uint32_t t32 = gm_l5;
                unsigned __int128 t33 = (unsigned __int128)t32;
                unsigned __int128 n34 = (unsigned __int128)t33;
                if (n34 >= 128) gm_trap_shift((uint64_t)n34, "u128", gm_srcuro7l7pd15c2, 506, 47);
                unsigned __int128 r35 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n34);
                bool o36 = (unsigned __int128)(r35 >> (int)n34) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                if (o36) gm_trap("integer overflow in `<<`", gm_srcuro7l7pd15c2, 506, 47);
                unsigned __int128 t37 = r35;
                unsigned __int128 x40 = t37;
                unsigned __int128 r38 = (unsigned __int128)(x40 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o39 = r38 > x40;
                if (o39) gm_trap("integer overflow in `-`", gm_srcuro7l7pd15c2, 506, 46);
                unsigned __int128 t41 = r38;
                unsigned __int128 t42 = (unsigned __int128)(t31 & t41);
                GM_ST(uint8_t, (uint8_t *)&gm_l21 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l21 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l21 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l21 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l21 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l21 + 40, 0);
                ((uint8_t *)&gm_l21)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l21 + 16), t42);
            }
            memmove(((uint8_t *)&gm_l19), ((uint8_t *)&gm_l21), 48);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)10ULL));
            if (!t44) {
                goto gm_lb4;
            }
            uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
            gm_l6 = t45;
            {
                {
                    {
                        void * t46 = gm_l0;
                        void * t47 = (void *)(((uint8_t *)t46) + 8);
                        gm_t88rcucg1b7uk t48 = gm_l2;
                        gm_f_kind_ghvav22((void *)&gm_l23, t47, GM_CONV(gm_csguankko4lmhd, t48));
                    }
                    uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)17ULL));
                    if (!t50) {
                        goto gm_lb6;
                    }
                    uint32_t t51 = GM_LD(uint32_t, (((uint8_t *)&gm_l23) + 8));
                    gm_l7 = t51;
                    {
                        {
                            void * t52 = gm_l0;
                            void * t53 = GM_LD(void *, ((uint8_t *)t52));
                            uint32_t t54 = gm_l7;
                            void * t55 = gm_f_adt_r1a98jq(t53, t54);
                            uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)t55) + 24) + 0));
                            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)1ULL));
                            if (!t57) {
                                goto gm_lb8;
                            }
                            gm_t88rcucg1b7uk t58 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t55) + 24) + 8));
                            gm_l8 = t58;
                            gm_b16_8 t59 = GM_LD(gm_b16_8, (((((uint8_t *)t55) + 24) + 8) + 8));
                            gm_l9 = t59;
                            {
                                void * t60 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint32_t t62 = gm_l6;
                                if ((uintptr_t)t62 >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)t62, t61, gm_srcuro7l7pd15c2, 511, 35);
                                gm_tbil905j7kv47 t63 = GM_LD(gm_tbil905j7kv47, ((((uint8_t *)t60) + (uintptr_t)t62 * 72) + 24));
                                gm_f_to_i128_o7ud1ue((void *)&gm_l25, &t63);
                            }
                            uint8_t t64 = (uint8_t)((((uint8_t *)&gm_l25))[16] != 0);
                            if (t64) {
                                __int128 t65 = GM_LD(__int128, ((uint8_t *)&gm_l25));
                                gm_l10 = t65;
                            } else {
                                gm_l10 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            }
                            {
                                void * t66 = gm_l0;
                                __int128 t67 = gm_l10;
                                if (!((__int128)(t67) >= ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) && ((__int128)(t67) < 0 || (unsigned __int128)(t67) <= (((unsigned __int128)18446744073709551615ULL << 64) | 18446744073709551615ULL)))) gm_trap("integer conversion out of range", gm_srcuro7l7pd15c2, 512, 33);
                                unsigned __int128 t68 = (unsigned __int128)t67;
                                gm_t88rcucg1b7uk t69 = gm_l8;
                                gm_t6evimt84lndq t70;
                                GM_ST(uint8_t, (uint8_t *)&t70 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t70 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t70 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t70 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t70 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t70 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)0ULL));
                                GM_ST(unsigned __int128, ((uint8_t *)&t70 + 16), t68);
                                gm_f_bits_of_ilgn83m((void *)&gm_l24, (void *)NULL, cx, NULL, t66, &t70, t69);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            gm_tl874t2atnlh3 t71 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            gm_b16_8 t72;
                            GM_ST(void *, (uint8_t *)&t72, (void *)(gm_sfali8nl85hc9));
                            GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(24));
                            gm_t08olq97rscn3 t73;
                            gm_f_unsupported_531q51r((void *)&t73, (void *)NULL, cx, NULL, t71, t72);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t73);
                            goto gm_fdone;
                        }
                        gm_l24 = GM_ZERO(gm_t3d480iurj7vi);
                    }
gm_lb7:;
                    {
                        memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l24), 48);
                    }
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    gm_tl874t2atnlh3 t74 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                    gm_b16_8 t75;
                    GM_ST(void *, (uint8_t *)&t75, (void *)(gm_sfali8nl85hc9));
                    GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(24));
                    gm_t08olq97rscn3 t76;
                    gm_f_unsupported_531q51r((void *)&t76, (void *)NULL, cx, NULL, t74, t75);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 1;
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t76);
                    goto gm_fdone;
                }
                gm_l22 = GM_ZERO(gm_t3d480iurj7vi);
            }
gm_lb5:;
            memmove(((uint8_t *)&gm_l19), ((uint8_t *)&gm_l22), 48);
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)3ULL));
            if (!t78) {
                goto gm_lb9;
            }
            void * t79 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
            gm_l11 = t79;
            {
                void * t80 = gm_l0;
                void * t81 = (void *)(((uint8_t *)t80) + 8);
                gm_t88rcucg1b7uk t82 = gm_l2;
                gm_f_bits_layout_23rect9((void *)&gm_l26, (void *)NULL, cx, NULL, t81, t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t83 = (uint8_t)((((uint8_t *)&gm_l26))[24] != 0);
            if (t83) {
                memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l26), 24);
            } else {
                gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                gm_b16_8 t85;
                GM_ST(void *, (uint8_t *)&t85, (void *)(gm_sfali8nl85hc9));
                GM_ST(uintptr_t, (uint8_t *)&t85 + 8, (uintptr_t)(24));
                gm_t08olq97rscn3 t86;
                gm_f_unsupported_531q51r((void *)&t86, (void *)NULL, cx, NULL, t84, t85);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t86);
                goto gm_fdone;
            }
            gm_l13 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
            void * t87 = gm_l11;
            gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)t87));
            gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
            gm_l14 = t89;
            gm_l15 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t90 = gm_l15;
                    uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint8_t t92 = (t90 < t91);
                    if (!t92) {
                        goto gm_lb10;
                    }
                    {
                        {
                            uint64_t t93 = gm_l15;
                            void * t94 = GM_LD(void *, ((uint8_t *)&gm_l14));
                            uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                            uint64_t t96 = gm_l15;
                            gm_t6evimt84lndq t97 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t94) + (uintptr_t)t96 * 48));
                            GM_ST(uint64_t, (uint8_t *)&gm_l27 + 8, 0);
                            GM_ST(uint64_t, ((uint8_t *)&gm_l27 + 0), t93);
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l27 + 16), t97);
                        }
                        {
                            {
                                uint64_t t98 = GM_LD(uint64_t, ((uint8_t *)&gm_l27));
                                gm_l16 = t98;
                                {
                                    memmove(((uint8_t *)&F.l17), (((uint8_t *)&gm_l27) + 16), 48);
                                }
                                void * t99 = GM_LD(void *, (((uint8_t *)&gm_l12) + 8));
                                uint64_t t100 = GM_LD(uint64_t, ((((uint8_t *)&gm_l12) + 8) + 8));
                                uint64_t t101 = gm_l16;
                                if ((uintptr_t)t101 >= (uintptr_t)(t100)) gm_trap_index((uintptr_t)t101, t100, gm_srcuro7l7pd15c2, 518, 22);
                                gm_tov4mtrfp5e7v t102 = GM_LD(gm_tov4mtrfp5e7v, (((uint8_t *)t99) + (uintptr_t)t101 * 12));
                                gm_l18 = t102;
                                {
                                    unsigned __int128 t103 = gm_l13;
                                    void * t104 = gm_l0;
                                    gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l18) + 8));
                                    gm_t6evimt84lndq t106 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l17));
                                    gm_f_bits_of_ilgn83m((void *)&gm_l28, (void *)NULL, cx, NULL, t104, &t106, t105);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t107 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
                                    if (t107) {
                                    } else {
                                        gm_t08olq97rscn3 t108 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l28) + 16));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                                        ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 1;
                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t108);
                                        goto gm_fdone;
                                    }
                                    unsigned __int128 t109 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l28) + 16));
                                    uint32_t t110 = GM_LD(uint32_t, ((uint8_t *)&gm_l18));
                                    unsigned __int128 t111 = (unsigned __int128)t110;
                                    unsigned __int128 n112 = (unsigned __int128)t111;
                                    if (n112 >= 128) gm_trap_shift((uint64_t)n112, "u128", gm_srcuro7l7pd15c2, 519, 24);
                                    unsigned __int128 r113 = (unsigned __int128)((unsigned __int128)t109 << (int)n112);
                                    bool o114 = (unsigned __int128)(r113 >> (int)n112) != t109;
                                    if (o114) gm_trap("integer overflow in `<<`", gm_srcuro7l7pd15c2, 519, 24);
                                    unsigned __int128 t115 = r113;
                                    unsigned __int128 t116 = (unsigned __int128)(t103 | t115);
                                    gm_l13 = t116;
                                }
                                goto gm_lb13;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 517, 13);
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint64_t t117 = gm_l15;
                    uint64_t t118 = (uint64_t)((uint64_t)t117 + (uint64_t)((uint64_t)1ULL));
                    gm_l15 = t118;
                }
            }
gm_lb10:;
            {
                unsigned __int128 t119 = gm_l13;
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l19 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l19 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l19 + 40, 0);
                ((uint8_t *)&gm_l19)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l19 + 16), t119);
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            {
                gm_tl874t2atnlh3 t120 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                gm_b16_8 t121;
                GM_ST(void *, (uint8_t *)&t121, (void *)(gm_sfali8nl85hc9));
                GM_ST(uintptr_t, (uint8_t *)&t121 + 8, (uintptr_t)(24));
                gm_t08olq97rscn3 t122;
                gm_f_unsupported_531q51r((void *)&t122, (void *)NULL, cx, NULL, t120, t121);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l19 + 8, 0);
                ((uint8_t *)&gm_l19)[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&gm_l19 + 16), t122);
            }
            goto gm_lb1;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 502, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l19), 48);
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
__attribute__((aligned(4))) void gm_f_bits_of_ilgn83m_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_bits_of_ilgn83m F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint8_t gm_l3; /* b */
    unsigned __int128 gm_l4; /* bits */
    uint32_t gm_l5; /* w */
    uint32_t gm_l6; /* index */
    uint32_t gm_l7; /* id */
    gm_t88rcucg1b7uk gm_l8; /* tag_ty */
    gm_b16_8 gm_l9; /* variants */
    __int128 gm_l10; /* tag */
    void * gm_l11; /* a */
    gm_tcmkompbl09il gm_l12; /* bl */
    unsigned __int128 gm_l13; /* raw */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* k */
    gm_tov4mtrfp5e7v gm_l18; /* f */
    GM_STACK_CHECK(&F, 1712u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_t3d480iurj7vi gm_l19;
    gm_t3d480iurj7vi gm_l20;
    gm_t3d480iurj7vi gm_l21;
    gm_t3d480iurj7vi gm_l22;
    gm_tlehlk3mrhb8h gm_l23;
    gm_t3d480iurj7vi gm_l24;
    gm_ta24rd13gupia gm_l25;
    gm_t57euh612ligr gm_l26;
    gm_thf8as07kj3uj gm_l27;
    gm_t3d480iurj7vi gm_l28;
    {
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)2ULL));
            if (!t18) {
                goto gm_lb2;
            }
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
            gm_l3 = t19;
            uint8_t t20 = gm_l3;
            if (t20) {
                GM_ST(uint8_t, (uint8_t *)&gm_l20 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l20 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l20 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l20 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l20 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l20 + 40, 0);
                ((uint8_t *)&gm_l20)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l20 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
            } else {
                GM_ST(uint8_t, (uint8_t *)&gm_l20 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l20 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l20 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l20 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l20 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l20 + 40, 0);
                ((uint8_t *)&gm_l20)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l20 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            }
            memmove(((uint8_t *)&gm_l19), ((uint8_t *)&gm_l20), 48);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
            if (!t22) {
                goto gm_lb3;
            }
            unsigned __int128 t23 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
            gm_l4 = t23;
            void * t24 = gm_l0;
            void * t25 = (void *)(((uint8_t *)t24) + 8);
            gm_t88rcucg1b7uk t26 = gm_l2;
            uint32_t t27 = gm_f_bit_width_u86m8ir_sso7d0d((void *)NULL, cx, NULL, t25, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t27;
            uint32_t t28 = gm_l5;
            uint8_t t29 = (t28 >= ((uint32_t)128ULL));
            if (t29) {
                unsigned __int128 t30 = gm_l4;
                GM_ST(uint8_t, (uint8_t *)&gm_l21 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l21 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l21 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l21 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l21 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l21 + 40, 0);
                ((uint8_t *)&gm_l21)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l21 + 16), t30);
            } else {
                unsigned __int128 t31 = gm_l4;
                uint32_t t32 = gm_l5;
                unsigned __int128 t33 = (unsigned __int128)t32;
                unsigned __int128 n34 = (unsigned __int128)t33;
                if (n34 >= 128) gm_trap_shift((uint64_t)n34, "u128", gm_srcuro7l7pd15c2, 506, 47);
                unsigned __int128 r35 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n34);
                bool o36 = (unsigned __int128)(r35 >> (int)n34) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                if (o36) gm_trap("integer overflow in `<<`", gm_srcuro7l7pd15c2, 506, 47);
                unsigned __int128 t37 = r35;
                unsigned __int128 x40 = t37;
                unsigned __int128 r38 = (unsigned __int128)(x40 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o39 = r38 > x40;
                if (o39) gm_trap("integer overflow in `-`", gm_srcuro7l7pd15c2, 506, 46);
                unsigned __int128 t41 = r38;
                unsigned __int128 t42 = (unsigned __int128)(t31 & t41);
                GM_ST(uint8_t, (uint8_t *)&gm_l21 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l21 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l21 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l21 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l21 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l21 + 40, 0);
                ((uint8_t *)&gm_l21)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l21 + 16), t42);
            }
            memmove(((uint8_t *)&gm_l19), ((uint8_t *)&gm_l21), 48);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)10ULL));
            if (!t44) {
                goto gm_lb4;
            }
            uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
            gm_l6 = t45;
            {
                {
                    {
                        void * t46 = gm_l0;
                        void * t47 = (void *)(((uint8_t *)t46) + 8);
                        gm_t88rcucg1b7uk t48 = gm_l2;
                        gm_f_kind_ghvav22((void *)&gm_l23, t47, GM_CONV(gm_csguankko4lmhd, t48));
                    }
                    uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l23) + 0));
                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)17ULL));
                    if (!t50) {
                        goto gm_lb6;
                    }
                    uint32_t t51 = GM_LD(uint32_t, (((uint8_t *)&gm_l23) + 8));
                    gm_l7 = t51;
                    {
                        {
                            void * t52 = gm_l0;
                            void * t53 = GM_LD(void *, ((uint8_t *)t52));
                            uint32_t t54 = gm_l7;
                            void * t55 = gm_f_adt_r1a98jq(t53, t54);
                            uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)t55) + 24) + 0));
                            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)1ULL));
                            if (!t57) {
                                goto gm_lb8;
                            }
                            gm_t88rcucg1b7uk t58 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t55) + 24) + 8));
                            gm_l8 = t58;
                            gm_b16_8 t59 = GM_LD(gm_b16_8, (((((uint8_t *)t55) + 24) + 8) + 8));
                            gm_l9 = t59;
                            {
                                void * t60 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint32_t t62 = gm_l6;
                                if ((uintptr_t)t62 >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)t62, t61, gm_srcuro7l7pd15c2, 511, 35);
                                gm_tbil905j7kv47 t63 = GM_LD(gm_tbil905j7kv47, ((((uint8_t *)t60) + (uintptr_t)t62 * 72) + 24));
                                gm_f_to_i128_o7ud1ue((void *)&gm_l25, &t63);
                            }
                            uint8_t t64 = (uint8_t)((((uint8_t *)&gm_l25))[16] != 0);
                            if (t64) {
                                __int128 t65 = GM_LD(__int128, ((uint8_t *)&gm_l25));
                                gm_l10 = t65;
                            } else {
                                gm_l10 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            }
                            {
                                void * t66 = gm_l0;
                                __int128 t67 = gm_l10;
                                if (!((__int128)(t67) >= ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) && ((__int128)(t67) < 0 || (unsigned __int128)(t67) <= (((unsigned __int128)18446744073709551615ULL << 64) | 18446744073709551615ULL)))) gm_trap("integer conversion out of range", gm_srcuro7l7pd15c2, 512, 33);
                                unsigned __int128 t68 = (unsigned __int128)t67;
                                gm_t88rcucg1b7uk t69 = gm_l8;
                                gm_t6evimt84lndq t70;
                                GM_ST(uint8_t, (uint8_t *)&t70 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t70 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t70 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t70 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t70 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t70 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)0ULL));
                                GM_ST(unsigned __int128, ((uint8_t *)&t70 + 16), t68);
                                gm_f_bits_of_ilgn83m_sso7d0d((void *)&gm_l24, (void *)NULL, cx, NULL, t66, &t70, t69);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            gm_tl874t2atnlh3 t71 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            gm_b16_8 t72;
                            GM_ST(void *, (uint8_t *)&t72, (void *)(gm_sfali8nl85hc9));
                            GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(24));
                            gm_t08olq97rscn3 t73;
                            gm_f_unsupported_531q51r_sso7d0d((void *)&t73, (void *)NULL, cx, NULL, t71, t72);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t73);
                            goto gm_fdone;
                        }
                        gm_l24 = GM_ZERO(gm_t3d480iurj7vi);
                    }
gm_lb7:;
                    {
                        memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l24), 48);
                    }
                    goto gm_lb5;
                }
gm_lb6:;
                {
                    gm_tl874t2atnlh3 t74 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                    gm_b16_8 t75;
                    GM_ST(void *, (uint8_t *)&t75, (void *)(gm_sfali8nl85hc9));
                    GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(24));
                    gm_t08olq97rscn3 t76;
                    gm_f_unsupported_531q51r_sso7d0d((void *)&t76, (void *)NULL, cx, NULL, t74, t75);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 1;
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t76);
                    goto gm_fdone;
                }
                gm_l22 = GM_ZERO(gm_t3d480iurj7vi);
            }
gm_lb5:;
            memmove(((uint8_t *)&gm_l19), ((uint8_t *)&gm_l22), 48);
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)3ULL));
            if (!t78) {
                goto gm_lb9;
            }
            void * t79 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
            gm_l11 = t79;
            {
                void * t80 = gm_l0;
                void * t81 = (void *)(((uint8_t *)t80) + 8);
                gm_t88rcucg1b7uk t82 = gm_l2;
                gm_f_bits_layout_23rect9_sso7d0d((void *)&gm_l26, (void *)NULL, cx, NULL, t81, t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t83 = (uint8_t)((((uint8_t *)&gm_l26))[24] != 0);
            if (t83) {
                memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l26), 24);
            } else {
                gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                gm_b16_8 t85;
                GM_ST(void *, (uint8_t *)&t85, (void *)(gm_sfali8nl85hc9));
                GM_ST(uintptr_t, (uint8_t *)&t85 + 8, (uintptr_t)(24));
                gm_t08olq97rscn3 t86;
                gm_f_unsupported_531q51r_sso7d0d((void *)&t86, (void *)NULL, cx, NULL, t84, t85);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t86);
                goto gm_fdone;
            }
            gm_l13 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
            void * t87 = gm_l11;
            gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)t87));
            gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
            gm_l14 = t89;
            gm_l15 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t90 = gm_l15;
                    uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint8_t t92 = (t90 < t91);
                    if (!t92) {
                        goto gm_lb10;
                    }
                    {
                        {
                            uint64_t t93 = gm_l15;
                            void * t94 = GM_LD(void *, ((uint8_t *)&gm_l14));
                            uint64_t t95 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                            uint64_t t96 = gm_l15;
                            gm_t6evimt84lndq t97 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t94) + (uintptr_t)t96 * 48));
                            GM_ST(uint64_t, (uint8_t *)&gm_l27 + 8, 0);
                            GM_ST(uint64_t, ((uint8_t *)&gm_l27 + 0), t93);
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l27 + 16), t97);
                        }
                        {
                            {
                                uint64_t t98 = GM_LD(uint64_t, ((uint8_t *)&gm_l27));
                                gm_l16 = t98;
                                {
                                    memmove(((uint8_t *)&F.l17), (((uint8_t *)&gm_l27) + 16), 48);
                                }
                                void * t99 = GM_LD(void *, (((uint8_t *)&gm_l12) + 8));
                                uint64_t t100 = GM_LD(uint64_t, ((((uint8_t *)&gm_l12) + 8) + 8));
                                uint64_t t101 = gm_l16;
                                if ((uintptr_t)t101 >= (uintptr_t)(t100)) gm_trap_index((uintptr_t)t101, t100, gm_srcuro7l7pd15c2, 518, 22);
                                gm_tov4mtrfp5e7v t102 = GM_LD(gm_tov4mtrfp5e7v, (((uint8_t *)t99) + (uintptr_t)t101 * 12));
                                gm_l18 = t102;
                                {
                                    unsigned __int128 t103 = gm_l13;
                                    void * t104 = gm_l0;
                                    gm_t88rcucg1b7uk t105 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l18) + 8));
                                    gm_t6evimt84lndq t106 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l17));
                                    gm_f_bits_of_ilgn83m_sso7d0d((void *)&gm_l28, (void *)NULL, cx, NULL, t104, &t106, t105);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t107 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
                                    if (t107) {
                                    } else {
                                        gm_t08olq97rscn3 t108 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l28) + 16));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 8, 0);
                                        ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out))[0] = 1;
                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t3d480iurj7vi *)gm_out) + 16), t108);
                                        goto gm_fdone;
                                    }
                                    unsigned __int128 t109 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l28) + 16));
                                    uint32_t t110 = GM_LD(uint32_t, ((uint8_t *)&gm_l18));
                                    unsigned __int128 t111 = (unsigned __int128)t110;
                                    unsigned __int128 n112 = (unsigned __int128)t111;
                                    if (n112 >= 128) gm_trap_shift((uint64_t)n112, "u128", gm_srcuro7l7pd15c2, 519, 24);
                                    unsigned __int128 r113 = (unsigned __int128)((unsigned __int128)t109 << (int)n112);
                                    bool o114 = (unsigned __int128)(r113 >> (int)n112) != t109;
                                    if (o114) gm_trap("integer overflow in `<<`", gm_srcuro7l7pd15c2, 519, 24);
                                    unsigned __int128 t115 = r113;
                                    unsigned __int128 t116 = (unsigned __int128)(t103 | t115);
                                    gm_l13 = t116;
                                }
                                goto gm_lb13;
                            }
gm_lb14:;
                            gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 517, 13);
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint64_t t117 = gm_l15;
                    uint64_t t118 = (uint64_t)((uint64_t)t117 + (uint64_t)((uint64_t)1ULL));
                    gm_l15 = t118;
                }
            }
gm_lb10:;
            {
                unsigned __int128 t119 = gm_l13;
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l19 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l19 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l19 + 40, 0);
                ((uint8_t *)&gm_l19)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l19 + 16), t119);
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            {
                gm_tl874t2atnlh3 t120 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                gm_b16_8 t121;
                GM_ST(void *, (uint8_t *)&t121, (void *)(gm_sfali8nl85hc9));
                GM_ST(uintptr_t, (uint8_t *)&t121 + 8, (uintptr_t)(24));
                gm_t08olq97rscn3 t122;
                gm_f_unsupported_531q51r_sso7d0d((void *)&t122, (void *)NULL, cx, NULL, t120, t121);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l19 + 8, 0);
                ((uint8_t *)&gm_l19)[0] = 1;
                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&gm_l19 + 16), t122);
            }
            goto gm_lb1;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 502, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l19), 48);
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
inline __attribute__((aligned(4))) void gm_f_c_fields_f08m9d6(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_c_fields_f08m9d6 F;
    uint64_t gm_l0; /* len */
    gm_b16_8 gm_l1; /* relocs */
    uint64_t gm_l2; /* ptr_bytes */
    uint64_t gm_l4; /* pos */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 715u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_u7o3jhi((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t7;
    }
    gm_l4 = ((uint64_t)0ULL);
    gm_b16_8 t8 = gm_l1;
    gm_l5 = t8;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l6;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t14 = gm_l6;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t12) + (uintptr_t)t14 * 40), 40);
                        }
                        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&F.l7));
                        uint64_t t16 = gm_l4;
                        uint8_t t17 = (t15 > t16);
                        if (t17) {
                            void * t18 = (void *)((uint8_t *)&F.l3);
                            uint64_t t19 = gm_l4;
                            uint64_t t20 = GM_LD(uint64_t, ((uint8_t *)&F.l7));
                            uint64_t t21 = gm_l4;
                            uint64_t x24 = t20;
                            uint64_t r22 = (uint64_t)(x24 - t21); bool o23 = r22 > x24;
                            if (o23) gm_trap("integer overflow in `-`", gm_srcuro7l7pd15c2, 119, 62);
                            uint64_t t25 = r22;
                            gm_tqfre2519u2bg t26;
                            memset(&t26, 0, sizeof t26);
                            gm_t44l029marmgu t27;
                            GM_ST(uint64_t, ((uint8_t *)&t27 + 0), t19);
                            GM_ST(uint64_t, ((uint8_t *)&t27 + 8), t25);
                            GM_ST(gm_tqfre2519u2bg, ((uint8_t *)&t27 + 16), t26);
                            gm_b0_1 t28 = gm_f_push_dvmnsfc((void *)NULL, cx, NULL, t18, &t27);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t29 = (void *)((uint8_t *)&F.l3);
                            uint64_t t30 = GM_LD(uint64_t, ((uint8_t *)&F.l7));
                            uint64_t t31 = gm_l2;
                            gm_tolo0a0gi7j55 t32 = GM_LD(gm_tolo0a0gi7j55, ((uint8_t *)&F.l7));
                            gm_tqfre2519u2bg t33;
                            GM_ST(uint8_t, (uint8_t *)&t33 + 41, 0);
                            GM_ST(uint16_t, (uint8_t *)&t33 + 42, 0);
                            GM_ST(uint32_t, (uint8_t *)&t33 + 44, 0);
                            GM_ST(gm_tolo0a0gi7j55, ((uint8_t *)&t33), t32);
                            ((uint8_t *)&t33)[40] = 1;
                            gm_t44l029marmgu t34;
                            GM_ST(uint64_t, ((uint8_t *)&t34 + 0), t30);
                            GM_ST(uint64_t, ((uint8_t *)&t34 + 8), t31);
                            GM_ST(gm_tqfre2519u2bg, ((uint8_t *)&t34 + 16), t33);
                            gm_b0_1 t35 = gm_f_push_dvmnsfc((void *)NULL, cx, NULL, t29, &t34);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint64_t t36 = GM_LD(uint64_t, ((uint8_t *)&F.l7));
                        uint64_t t37 = gm_l2;
                        uint64_t r38; bool o39 = __builtin_add_overflow(t36, t37, &r38);
                        if (o39) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 121, 15);
                        uint64_t t40 = r38;
                        gm_l4 = t40;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 118, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t41 = gm_l6;
            uint64_t t42 = (uint64_t)((uint64_t)t41 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t42;
        }
    }
gm_lb1:;
    uint64_t t43 = gm_l4;
    uint64_t t44 = gm_l0;
    uint8_t t45 = (t43 < t44);
    if (t45) {
        void * t46 = (void *)((uint8_t *)&F.l3);
        uint64_t t47 = gm_l4;
        uint64_t t48 = gm_l0;
        uint64_t t49 = gm_l4;
        uint64_t x52 = t48;
        uint64_t r50 = (uint64_t)(x52 - t49); bool o51 = r50 > x52;
        if (o51) gm_trap("integer overflow in `-`", gm_srcuro7l7pd15c2, 123, 53);
        uint64_t t53 = r50;
        gm_tqfre2519u2bg t54;
        memset(&t54, 0, sizeof t54);
        gm_t44l029marmgu t55;
        GM_ST(uint64_t, ((uint8_t *)&t55 + 0), t47);
        GM_ST(uint64_t, ((uint8_t *)&t55 + 8), t53);
        GM_ST(gm_tqfre2519u2bg, ((uint8_t *)&t55 + 16), t54);
        gm_b0_1 t56 = gm_f_push_dvmnsfc((void *)NULL, cx, NULL, t46, &t55);
        if (gm_unw.kind) {
            goto gm_lad;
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
inline __attribute__((aligned(4))) void gm_f_c_fields_f08m9d6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_c_fields_f08m9d6 F;
    uint64_t gm_l0; /* len */
    gm_b16_8 gm_l1; /* relocs */
    uint64_t gm_l2; /* ptr_bytes */
    uint64_t gm_l4; /* pos */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 715u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_u7o3jhi_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t7;
    }
    gm_l4 = ((uint64_t)0ULL);
    gm_b16_8 t8 = gm_l1;
    gm_l5 = t8;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l6;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t14 = gm_l6;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t12) + (uintptr_t)t14 * 40), 40);
                        }
                        uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&F.l7));
                        uint64_t t16 = gm_l4;
                        uint8_t t17 = (t15 > t16);
                        if (t17) {
                            void * t18 = (void *)((uint8_t *)&F.l3);
                            uint64_t t19 = gm_l4;
                            uint64_t t20 = GM_LD(uint64_t, ((uint8_t *)&F.l7));
                            uint64_t t21 = gm_l4;
                            uint64_t x24 = t20;
                            uint64_t r22 = (uint64_t)(x24 - t21); bool o23 = r22 > x24;
                            if (o23) gm_trap("integer overflow in `-`", gm_srcuro7l7pd15c2, 119, 62);
                            uint64_t t25 = r22;
                            gm_tqfre2519u2bg t26;
                            memset(&t26, 0, sizeof t26);
                            gm_t44l029marmgu t27;
                            GM_ST(uint64_t, ((uint8_t *)&t27 + 0), t19);
                            GM_ST(uint64_t, ((uint8_t *)&t27 + 8), t25);
                            GM_ST(gm_tqfre2519u2bg, ((uint8_t *)&t27 + 16), t26);
                            gm_b0_1 t28 = gm_f_push_dvmnsfc_sso7d0d((void *)NULL, cx, NULL, t18, &t27);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t29 = (void *)((uint8_t *)&F.l3);
                            uint64_t t30 = GM_LD(uint64_t, ((uint8_t *)&F.l7));
                            uint64_t t31 = gm_l2;
                            gm_tolo0a0gi7j55 t32 = GM_LD(gm_tolo0a0gi7j55, ((uint8_t *)&F.l7));
                            gm_tqfre2519u2bg t33;
                            GM_ST(uint8_t, (uint8_t *)&t33 + 41, 0);
                            GM_ST(uint16_t, (uint8_t *)&t33 + 42, 0);
                            GM_ST(uint32_t, (uint8_t *)&t33 + 44, 0);
                            GM_ST(gm_tolo0a0gi7j55, ((uint8_t *)&t33), t32);
                            ((uint8_t *)&t33)[40] = 1;
                            gm_t44l029marmgu t34;
                            GM_ST(uint64_t, ((uint8_t *)&t34 + 0), t30);
                            GM_ST(uint64_t, ((uint8_t *)&t34 + 8), t31);
                            GM_ST(gm_tqfre2519u2bg, ((uint8_t *)&t34 + 16), t33);
                            gm_b0_1 t35 = gm_f_push_dvmnsfc_sso7d0d((void *)NULL, cx, NULL, t29, &t34);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint64_t t36 = GM_LD(uint64_t, ((uint8_t *)&F.l7));
                        uint64_t t37 = gm_l2;
                        uint64_t r38; bool o39 = __builtin_add_overflow(t36, t37, &r38);
                        if (o39) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 121, 15);
                        uint64_t t40 = r38;
                        gm_l4 = t40;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 118, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t41 = gm_l6;
            uint64_t t42 = (uint64_t)((uint64_t)t41 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t42;
        }
    }
gm_lb1:;
    uint64_t t43 = gm_l4;
    uint64_t t44 = gm_l0;
    uint8_t t45 = (t43 < t44);
    if (t45) {
        void * t46 = (void *)((uint8_t *)&F.l3);
        uint64_t t47 = gm_l4;
        uint64_t t48 = gm_l0;
        uint64_t t49 = gm_l4;
        uint64_t x52 = t48;
        uint64_t r50 = (uint64_t)(x52 - t49); bool o51 = r50 > x52;
        if (o51) gm_trap("integer overflow in `-`", gm_srcuro7l7pd15c2, 123, 53);
        uint64_t t53 = r50;
        gm_tqfre2519u2bg t54;
        memset(&t54, 0, sizeof t54);
        gm_t44l029marmgu t55;
        GM_ST(uint64_t, ((uint8_t *)&t55 + 0), t47);
        GM_ST(uint64_t, ((uint8_t *)&t55 + 8), t53);
        GM_ST(gm_tqfre2519u2bg, ((uint8_t *)&t55 + 16), t54);
        gm_b0_1 t56 = gm_f_push_dvmnsfc_sso7d0d((void *)NULL, cx, NULL, t46, &t55);
        if (gm_unw.kind) {
            goto gm_lad;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_cell_storage_1rtp280(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_cell_storage_1rtp280 F;
    void * gm_l0; /* g */
    void * gm_l1; /* cell */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* key */
    uint64_t gm_l4; /* addr */
    uint32_t gm_l5; /* i */
    uint32_t gm_l6; /* i */
    gm_b16_8 gm_l7; /* name */
    GM_STACK_CHECK(&F, 409u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9805qtonbsag gm_l8;
    void * t4 = gm_l1;
    uint64_t t5 = (uintptr_t)t4;
    gm_l4 = t5;
    {
        {
            void * t6 = gm_l0;
            void * t7 = (void *)(((uint8_t *)t6) + 3584);
            uint64_t t8 = gm_l4;
            gm_t9805qtonbsag t9 = gm_f_get_5ktivom(t7, t8);
            gm_l8 = t9;
            uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
            if (!t10) {
                goto gm_lb2;
            }
            uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
            gm_l5 = t11;
            void * t12 = gm_l0;
            void * t13 = GM_LD(void *, (((uint8_t *)t12) + 3544));
            uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 3544) + 8));
            uint32_t t15 = gm_l5;
            if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srcuro7l7pd15c2, 53, 43);
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((((uint8_t *)t13) + (uintptr_t)t15 * 32) + 16));
            F.ret = t16;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t17 = gm_l0;
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t17) + 3544) + 8));
    if (!((uint64_t)(t18) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcuro7l7pd15c2, 54, 10);
    uint32_t t19 = (uint32_t)t18;
    gm_l6 = t19;
    void * t20 = gm_l0;
    void * t21 = (void *)(((uint8_t *)t20) + 1272);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sbe61ep7tock5));
    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(4));
    gm_b16_8 t23 = gm_l3;
    gm_b16_8 t24 = gm_f_keyed_h72lrop((void *)NULL, cx, NULL, t21, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t24;
    void * t25 = gm_l0;
    void * t26 = (void *)(((uint8_t *)t25) + 3544);
    void * t27 = gm_l1;
    gm_t88rcucg1b7uk t28 = gm_l2;
    gm_b16_8 t29 = gm_l7;
    gm_to3r6jqo24gs1 t30;
    GM_ST(uint32_t, (uint8_t *)&t30 + 12, 0);
    GM_ST(void *, ((uint8_t *)&t30 + 0), t27);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t30 + 8), t28);
    GM_ST(gm_b16_8, ((uint8_t *)&t30 + 16), t29);
    gm_b0_1 t31 = gm_f_push_dffnss0((void *)NULL, cx, NULL, t26, &t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t32 = gm_l0;
    void * t33 = (void *)(((uint8_t *)t32) + 3584);
    uint64_t t34 = gm_l4;
    uint32_t t35 = gm_l6;
    gm_b0_1 t36 = gm_f_put_uldb5pe((void *)NULL, cx, NULL, t33, t34, t35);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t37 = gm_l7;
    F.ret = t37;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_cell_storage_1rtp280_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3) {
    struct gm_fr_cell_storage_1rtp280 F;
    void * gm_l0; /* g */
    void * gm_l1; /* cell */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* key */
    uint64_t gm_l4; /* addr */
    uint32_t gm_l5; /* i */
    uint32_t gm_l6; /* i */
    gm_b16_8 gm_l7; /* name */
    GM_STACK_CHECK(&F, 409u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9805qtonbsag gm_l8;
    void * t4 = gm_l1;
    uint64_t t5 = (uintptr_t)t4;
    gm_l4 = t5;
    {
        {
            void * t6 = gm_l0;
            void * t7 = (void *)(((uint8_t *)t6) + 3584);
            uint64_t t8 = gm_l4;
            gm_t9805qtonbsag t9 = gm_f_get_5ktivom(t7, t8);
            gm_l8 = t9;
            uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
            if (!t10) {
                goto gm_lb2;
            }
            uint32_t t11 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
            gm_l5 = t11;
            void * t12 = gm_l0;
            void * t13 = GM_LD(void *, (((uint8_t *)t12) + 3544));
            uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 3544) + 8));
            uint32_t t15 = gm_l5;
            if ((uintptr_t)t15 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t15, t14, gm_srcuro7l7pd15c2, 53, 43);
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((((uint8_t *)t13) + (uintptr_t)t15 * 32) + 16));
            F.ret = t16;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t17 = gm_l0;
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t17) + 3544) + 8));
    if (!((uint64_t)(t18) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcuro7l7pd15c2, 54, 10);
    uint32_t t19 = (uint32_t)t18;
    gm_l6 = t19;
    void * t20 = gm_l0;
    void * t21 = (void *)(((uint8_t *)t20) + 1272);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sbe61ep7tock5));
    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(4));
    gm_b16_8 t23 = gm_l3;
    gm_b16_8 t24 = gm_f_keyed_h72lrop_sso7d0d((void *)NULL, cx, NULL, t21, t22, t23);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t24;
    void * t25 = gm_l0;
    void * t26 = (void *)(((uint8_t *)t25) + 3544);
    void * t27 = gm_l1;
    gm_t88rcucg1b7uk t28 = gm_l2;
    gm_b16_8 t29 = gm_l7;
    gm_to3r6jqo24gs1 t30;
    GM_ST(uint32_t, (uint8_t *)&t30 + 12, 0);
    GM_ST(void *, ((uint8_t *)&t30 + 0), t27);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t30 + 8), t28);
    GM_ST(gm_b16_8, ((uint8_t *)&t30 + 16), t29);
    gm_b0_1 t31 = gm_f_push_dffnss0_sso7d0d((void *)NULL, cx, NULL, t26, &t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t32 = gm_l0;
    void * t33 = (void *)(((uint8_t *)t32) + 3584);
    uint64_t t34 = gm_l4;
    uint32_t t35 = gm_l6;
    gm_b0_1 t36 = gm_f_put_uldb5pe_sso7d0d((void *)NULL, cx, NULL, t33, t34, t35);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t37 = gm_l7;
    F.ret = t37;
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
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_cell_type_0jgf3ue(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cell_type_0jgf3ue F;
    void * gm_l0; /* g */
    void * gm_l1; /* cell */
    uint32_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t9805qtonbsag gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 3584);
    void * t4 = gm_l1;
    uint64_t t5 = (uintptr_t)t4;
    gm_t9805qtonbsag t6 = gm_f_get_5ktivom(t3, t5);
    gm_l3 = t6;
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
    if (t7) {
        uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
        gm_l2 = t8;
    } else {
        gm_tkn42u7na3t81 t9;
        memset(&t9, 0, sizeof t9);
        F.ret = t9;
        goto gm_fret;
    }
    void * t10 = gm_l0;
    void * t11 = GM_LD(void *, (((uint8_t *)t10) + 3544));
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t10) + 3544) + 8));
    uint32_t t13 = gm_l2;
    uint64_t t14 = (uint64_t)t13;
    if ((uintptr_t)t14 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t14, t12, gm_srcuro7l7pd15c2, 488, 5);
    gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t11) + (uintptr_t)t14 * 32) + 8));
    gm_tkn42u7na3t81 t16;
    GM_ST(uint8_t, (uint8_t *)&t16 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t16 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t16), t15);
    ((uint8_t *)&t16)[4] = 1;
    F.ret = t16;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_const_storage_0d7nj5d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_const_storage_0d7nj5d F;
    void * gm_l0; /* g */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tl874t2atnlh3 gm_l3; /* at */
    void * gm_l4; /* s */
    uint32_t gm_l5; /* id */
    void * gm_l6; /* def */
    void * gm_l7; /* cell */
    GM_STACK_CHECK(&F, 530u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9805qtonbsag gm_l8;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    gm_l4 = t4;
    void * t5 = gm_l4;
    gm_tl874t2atnlh3 t6 = gm_l1;
    gm_t88rcucg1b7uk t7 = gm_l2;
    gm_t9805qtonbsag t8 = gm_f_const_id_2mlh0og(t5, GM_CONV(gm_cseahvg8v7p0vs, t6), GM_CONV(gm_csguankko4lmhd, t7));
    gm_l8 = t8;
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
    if (t9) {
        uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
        gm_l5 = t10;
    } else {
        gm_tl874t2atnlh3 t11 = gm_l3;
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_s0ggo8ek7kfrt));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(33));
        gm_t08olq97rscn3 t13;
        gm_f_unsupported_531q51r((void *)&t13, (void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t13);
        goto gm_fdone;
    }
    void * t14 = gm_l4;
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 2232));
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 2232) + 8));
    uint32_t t17 = gm_l5;
    uint64_t t18 = (uint64_t)t17;
    if ((uintptr_t)t18 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t18, t16, gm_srcuro7l7pd15c2, 45, 13);
    void * t19 = (void *)(((uint8_t *)t15) + (uintptr_t)t18 * 88);
    gm_l6 = t19;
    void * t20 = gm_l6;
    uint8_t t21 = (uint8_t)(GM_LD(void *, (((uint8_t *)t20) + 80)) != 0);
    if (t21) {
        void * t22 = GM_LD(void *, (((uint8_t *)t20) + 80));
        gm_l7 = t22;
    } else {
        gm_tl874t2atnlh3 t23 = gm_l3;
        gm_b16_8 t24;
        GM_ST(void *, (uint8_t *)&t24, (void *)(gm_s3js9g3l46oiv));
        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(39));
        gm_t08olq97rscn3 t25;
        gm_f_unsupported_531q51r((void *)&t25, (void *)NULL, cx, NULL, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t25);
        goto gm_fdone;
    }
    {
        void * t26 = gm_l0;
        void * t27 = gm_l7;
        gm_t88rcucg1b7uk t28 = gm_l2;
        void * t29 = gm_l0;
        void * t30 = gm_l6;
        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t30) + 32));
        gm_b16_8 t32 = gm_f_module_key_m4hm4f5((void *)NULL, cx, NULL, t29, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t33 = gm_l6;
        gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)t33));
        void * t35 = gm_l0;
        void * t36 = (void *)(((uint8_t *)t35) + 8);
        gm_t88rcucg1b7uk t37 = gm_l2;
        gm_b16_8 t38 = gm_f_show_5qbi623((void *)NULL, cx, NULL, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tfeab279c16rr t39;
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t32);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 16), t34);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 32), t38);
        gm_b16_8 t40 = gm_f_format_17eulka((void *)NULL, cx, NULL, &t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
        gm_b16_8 t42 = gm_f_cell_storage_1rtp280((void *)NULL, cx, NULL, t26, t27, t28, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t42);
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
inline __attribute__((aligned(4))) void gm_f_const_storage_0d7nj5d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_const_storage_0d7nj5d F;
    void * gm_l0; /* g */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tl874t2atnlh3 gm_l3; /* at */
    void * gm_l4; /* s */
    uint32_t gm_l5; /* id */
    void * gm_l6; /* def */
    void * gm_l7; /* cell */
    GM_STACK_CHECK(&F, 530u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t9805qtonbsag gm_l8;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    gm_l4 = t4;
    void * t5 = gm_l4;
    gm_tl874t2atnlh3 t6 = gm_l1;
    gm_t88rcucg1b7uk t7 = gm_l2;
    gm_t9805qtonbsag t8 = gm_f_const_id_2mlh0og(t5, GM_CONV(gm_cseahvg8v7p0vs, t6), GM_CONV(gm_csguankko4lmhd, t7));
    gm_l8 = t8;
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
    if (t9) {
        uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
        gm_l5 = t10;
    } else {
        gm_tl874t2atnlh3 t11 = gm_l3;
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_s0ggo8ek7kfrt));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(33));
        gm_t08olq97rscn3 t13;
        gm_f_unsupported_531q51r_sso7d0d((void *)&t13, (void *)NULL, cx, NULL, t11, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t13);
        goto gm_fdone;
    }
    void * t14 = gm_l4;
    void * t15 = GM_LD(void *, (((uint8_t *)t14) + 2232));
    uint64_t t16 = GM_LD(uint64_t, ((((uint8_t *)t14) + 2232) + 8));
    uint32_t t17 = gm_l5;
    uint64_t t18 = (uint64_t)t17;
    if ((uintptr_t)t18 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t18, t16, gm_srcuro7l7pd15c2, 45, 13);
    void * t19 = (void *)(((uint8_t *)t15) + (uintptr_t)t18 * 88);
    gm_l6 = t19;
    void * t20 = gm_l6;
    uint8_t t21 = (uint8_t)(GM_LD(void *, (((uint8_t *)t20) + 80)) != 0);
    if (t21) {
        void * t22 = GM_LD(void *, (((uint8_t *)t20) + 80));
        gm_l7 = t22;
    } else {
        gm_tl874t2atnlh3 t23 = gm_l3;
        gm_b16_8 t24;
        GM_ST(void *, (uint8_t *)&t24, (void *)(gm_s3js9g3l46oiv));
        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(39));
        gm_t08olq97rscn3 t25;
        gm_f_unsupported_531q51r_sso7d0d((void *)&t25, (void *)NULL, cx, NULL, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t25);
        goto gm_fdone;
    }
    {
        void * t26 = gm_l0;
        void * t27 = gm_l7;
        gm_t88rcucg1b7uk t28 = gm_l2;
        void * t29 = gm_l0;
        void * t30 = gm_l6;
        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t30) + 32));
        gm_b16_8 t32 = gm_f_module_key_m4hm4f5_sso7d0d((void *)NULL, cx, NULL, t29, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t33 = gm_l6;
        gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)t33));
        void * t35 = gm_l0;
        void * t36 = (void *)(((uint8_t *)t35) + 8);
        gm_t88rcucg1b7uk t37 = gm_l2;
        gm_b16_8 t38 = gm_f_show_5qbi623_sso7d0d((void *)NULL, cx, NULL, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tfeab279c16rr t39;
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t32);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 16), t34);
        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 32), t38);
        gm_b16_8 t40 = gm_f_format_17eulka_sso7d0d((void *)NULL, cx, NULL, &t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
        gm_b16_8 t42 = gm_f_cell_storage_1rtp280_sso7d0d((void *)NULL, cx, NULL, t26, t27, t28, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t42);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_mut_const_gotpisg(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, uint64_t a4, gm_b16_8 a5, gm_b16_8 a6) {
    struct gm_fr_emit_mut_const_gotpisg F;
    void * gm_l0; /* g */
    void * gm_l1; /* decls */
    void * gm_l2; /* init */
    gm_b16_8 gm_l3; /* name */
    uint64_t gm_l4; /* al */
    gm_b16_8 gm_l5; /* bytes */
    gm_b16_8 gm_l6; /* relocs */
    gm_b16_8 gm_l7; /* sb */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    GM_STACK_CHECK(&F, 514u);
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
    void * t7 = gm_l1;
    gm_b16_8 t8 = gm_l3;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t t10 = (t9 > ((uint64_t)1ULL) ? t9 : ((uint64_t)1ULL));
    uint64_t t11 = gm_l4;
    gm_tgbgti82mf879 t12;
    GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t8);
    GM_ST(uint64_t, ((uint8_t *)&t12 + 16), t10);
    GM_ST(uint64_t, ((uint8_t *)&t12 + 24), t11);
    gm_b0_1 t13 = gm_f_write_h3an7cv((void *)NULL, cx, NULL, t7, &t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint8_t t15 = (t14 > ((uint64_t)0ULL));
    if (t15) {
        void * t16 = gm_l0;
        gm_b16_8 t17 = gm_l5;
        gm_b16_8 t18 = gm_f_static_bytes_u0uvco3((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t18;
        void * t19 = gm_l2;
        gm_b16_8 t20 = gm_l3;
        gm_b16_8 t21 = gm_l7;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        gm_tftksr4op114e t23;
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t20);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 16), t21);
        GM_ST(uint64_t, ((uint8_t *)&t23 + 32), t22);
        gm_b0_1 t24 = gm_f_write_snsbmln((void *)NULL, cx, NULL, t19, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t25 = gm_l6;
    gm_l8 = t25;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t26 = gm_l9;
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t31 = gm_l9;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l10), (((uint8_t *)t29) + (uintptr_t)t31 * 40), 40);
                        }
                        {
                            void * t32 = gm_l2;
                            gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)&F.l10) + 8));
                            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 24));
                            gm_b16_8 t35 = gm_l3;
                            uint64_t t36 = GM_LD(uint64_t, ((uint8_t *)&F.l10));
                            gm_thddbqb6snabm t37;
                            GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t33);
                            GM_ST(uint64_t, ((uint8_t *)&t37 + 16), t34);
                            GM_ST(gm_b16_8, ((uint8_t *)&t37 + 24), t35);
                            GM_ST(uint64_t, ((uint8_t *)&t37 + 40), t36);
                            gm_b0_1 t38 = gm_f_write_th5g0ba((void *)NULL, cx, NULL, t32, &t37);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 197, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l9;
            uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t40;
        }
    }
gm_lb1:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_mut_const_gotpisg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, uint64_t a4, gm_b16_8 a5, gm_b16_8 a6) {
    struct gm_fr_emit_mut_const_gotpisg F;
    void * gm_l0; /* g */
    void * gm_l1; /* decls */
    void * gm_l2; /* init */
    gm_b16_8 gm_l3; /* name */
    uint64_t gm_l4; /* al */
    gm_b16_8 gm_l5; /* bytes */
    gm_b16_8 gm_l6; /* relocs */
    gm_b16_8 gm_l7; /* sb */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    GM_STACK_CHECK(&F, 514u);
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
    void * t7 = gm_l1;
    gm_b16_8 t8 = gm_l3;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t t10 = (t9 > ((uint64_t)1ULL) ? t9 : ((uint64_t)1ULL));
    uint64_t t11 = gm_l4;
    gm_tgbgti82mf879 t12;
    GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t8);
    GM_ST(uint64_t, ((uint8_t *)&t12 + 16), t10);
    GM_ST(uint64_t, ((uint8_t *)&t12 + 24), t11);
    gm_b0_1 t13 = gm_f_write_h3an7cv_sso7d0d((void *)NULL, cx, NULL, t7, &t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint8_t t15 = (t14 > ((uint64_t)0ULL));
    if (t15) {
        void * t16 = gm_l0;
        gm_b16_8 t17 = gm_l5;
        gm_b16_8 t18 = gm_f_static_bytes_u0uvco3_sso7d0d((void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t18;
        void * t19 = gm_l2;
        gm_b16_8 t20 = gm_l3;
        gm_b16_8 t21 = gm_l7;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        gm_tftksr4op114e t23;
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t20);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 16), t21);
        GM_ST(uint64_t, ((uint8_t *)&t23 + 32), t22);
        gm_b0_1 t24 = gm_f_write_snsbmln_sso7d0d((void *)NULL, cx, NULL, t19, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t25 = gm_l6;
    gm_l8 = t25;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t26 = gm_l9;
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t31 = gm_l9;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l10), (((uint8_t *)t29) + (uintptr_t)t31 * 40), 40);
                        }
                        {
                            void * t32 = gm_l2;
                            gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)&F.l10) + 8));
                            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 24));
                            gm_b16_8 t35 = gm_l3;
                            uint64_t t36 = GM_LD(uint64_t, ((uint8_t *)&F.l10));
                            gm_thddbqb6snabm t37;
                            GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t33);
                            GM_ST(uint64_t, ((uint8_t *)&t37 + 16), t34);
                            GM_ST(gm_b16_8, ((uint8_t *)&t37 + 24), t35);
                            GM_ST(uint64_t, ((uint8_t *)&t37 + 40), t36);
                            gm_b0_1 t38 = gm_f_write_th5g0ba_sso7d0d((void *)NULL, cx, NULL, t32, &t37);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 197, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t39 = gm_l9;
            uint64_t t40 = (uint64_t)((uint64_t)t39 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t40;
        }
    }
gm_lb1:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_static_const_9m70d5v(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, uint64_t a3, gm_b16_8 a4, gm_b16_8 a5, void * a6, uint64_t a7) {
    struct gm_fr_emit_static_const_9m70d5v F;
    void * gm_l0; /* types */
    void * gm_l1; /* decls */
    gm_b16_8 gm_l2; /* name */
    uint64_t gm_l3; /* al */
    gm_b16_8 gm_l4; /* bytes */
    gm_b16_8 gm_l5; /* relocs */
    void * gm_l6; /* layouts */
    uint64_t gm_l7; /* ptr_bytes */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* k */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* k */
    GM_STACK_CHECK(&F, 1551u);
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
    gm_t651kbmas7o9b gm_l19;
    gm_trqfvmjtt4sij gm_l20;
    gm_t4d3fc8larde9 gm_l21;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint8_t t15 = ((t14 == ((uint64_t)0ULL)));
    if (t15) {
        void * t16 = gm_l1;
        gm_b16_8 t17 = gm_l2;
        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t19 = (t18 > ((uint64_t)1ULL) ? t18 : ((uint64_t)1ULL));
        uint64_t t20 = gm_l3;
        gm_tgbgti82mf879 t21;
        GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t17);
        GM_ST(uint64_t, ((uint8_t *)&t21 + 16), t19);
        GM_ST(uint64_t, ((uint8_t *)&t21 + 24), t20);
        gm_b0_1 t22 = gm_f_write_28ae9gk((void *)NULL, cx, NULL, t16, &t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t23 = gm_l1;
        gm_b16_8 t24 = gm_l4;
        gm_b0_1 t25 = gm_f_write_byte_list_dej7q8h((void *)NULL, cx, NULL, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t26 = gm_l1;
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(gm_sg398rgmck67b));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(3));
        gm_b0_1 t28 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t26, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint64_t t30 = (uint64_t)t29;
    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t t32 = (uint64_t)t31;
    uint64_t t33 = gm_l7;
    uint64_t r34; bool o35 = __builtin_mul_overflow(t32, t33, &r34);
    if (o35) gm_trap("integer overflow in `*`", gm_srcuro7l7pd15c2, 159, 26);
    uint64_t t36 = r34;
    uint8_t t37 = ((t30 == t36));
    if (t37) {
        void * t38 = gm_l1;
        gm_b16_8 t39 = gm_l2;
        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t41 = gm_l3;
        gm_tgbgti82mf879 t42;
        GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t39);
        GM_ST(uint64_t, ((uint8_t *)&t42 + 16), t40);
        GM_ST(uint64_t, ((uint8_t *)&t42 + 24), t41);
        gm_b0_1 t43 = gm_f_write_tfcldh0((void *)NULL, cx, NULL, t38, &t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t44 = gm_l5;
        gm_l8 = t44;
        gm_l9 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t45 = gm_l9;
                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t47 = (t45 < t46);
                if (!t47) {
                    goto gm_lb1;
                }
                {
                    {
                        uint64_t t48 = gm_l9;
                        void * t49 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t51 = gm_l9;
                        gm_tolo0a0gi7j55 t52 = GM_LD(gm_tolo0a0gi7j55, (((uint8_t *)t49) + (uintptr_t)t51 * 40));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l19 + 0), t48);
                        GM_ST(gm_tolo0a0gi7j55, ((uint8_t *)&gm_l19 + 8), t52);
                    }
                    {
                        {
                            uint64_t t53 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                            gm_l10 = t53;
                            {
                                memmove(((uint8_t *)&F.l11), (((uint8_t *)&gm_l19) + 8), 40);
                            }
                            uint64_t t54 = gm_l10;
                            uint8_t t55 = (t54 > ((uint64_t)0ULL));
                            if (t55) {
                                void * t56 = gm_l1;
                                gm_b16_8 t57;
                                GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sg5gdnrith2i6));
                                GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(2));
                                gm_b0_1 t58 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t56, t57);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t59 = gm_l1;
                                void * t60 = gm_l6;
                                uint64_t t61 = gm_l7;
                                gm_b16_8 t62 = gm_f_reloc_const_expr_n0npv0j((void *)NULL, cx, NULL, &(*(gm_tolo0a0gi7j55 *)((uint8_t *)&F.l11)), t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t63 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t59, t62);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 161, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t64 = gm_l9;
                uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                gm_l9 = t65;
            }
        }
gm_lb1:;
        void * t66 = gm_l1;
        gm_b16_8 t67;
        GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sg398rgmck67b));
        GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(3));
        gm_b0_1 t68 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t66, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t69;
        gm_f_list_uvfu1k1((void *)&t69, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t69;
    }
    {
        gm_trqfvmjtt4sij t70;
        gm_f_list_uvfu1k1((void *)&t70, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l13 = t70;
    }
    {
        uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t72 = (uint64_t)t71;
        gm_b16_8 t73 = gm_l5;
        uint64_t t74 = gm_l7;
        gm_f_c_fields_f08m9d6((void *)&gm_l20, (void *)NULL, cx, NULL, t72, t73, t74);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
    gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
    gm_l14 = t76;
    gm_l15 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t77 = gm_l15;
            uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
            uint8_t t79 = (t77 < t78);
            if (!t79) {
                goto gm_lb6;
            }
            {
                {
                    uint64_t t80 = gm_l15;
                    void * t81 = GM_LD(void *, ((uint8_t *)&gm_l14));
                    uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint64_t t83 = gm_l15;
                    gm_t44l029marmgu t84 = GM_LD(gm_t44l029marmgu, (((uint8_t *)t81) + (uintptr_t)t83 * 64));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l21 + 0), t80);
                    GM_ST(gm_t44l029marmgu, ((uint8_t *)&gm_l21 + 8), t84);
                }
                {
                    {
                        uint64_t t85 = GM_LD(uint64_t, ((uint8_t *)&gm_l21));
                        gm_l16 = t85;
                        memmove(((uint8_t *)&F.l17), (((uint8_t *)&gm_l21) + 8), 64);
                        uint64_t t86 = gm_l16;
                        uint8_t t87 = (t86 > ((uint64_t)0ULL));
                        if (t87) {
                            void * t88 = (void *)((uint8_t *)&F.l12);
                            gm_b0_1 t89 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t88, ((uint8_t)32ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t90 = (void *)((uint8_t *)&F.l13);
                            gm_b16_8 t91;
                            GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(2));
                            gm_b0_1 t92 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t90, t91);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t93 = (uint8_t)(((((uint8_t *)&F.l17) + 16))[40] != 0);
                                if (!t93) {
                                    goto gm_lb12;
                                }
                                {
                                    memmove(((uint8_t *)&F.l18), (((uint8_t *)&F.l17) + 16), 40);
                                }
                                void * t94 = (void *)((uint8_t *)&F.l12);
                                uint64_t t95 = gm_l16;
                                gm_t4ce0jd3tdro4 t96;
                                GM_ST(uint64_t, ((uint8_t *)&t96 + 0), t95);
                                gm_b0_1 t97 = gm_f_write_d3cj035((void *)NULL, cx, NULL, t94, t96);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    void * t98 = (void *)((uint8_t *)&F.l13);
                                    void * t99 = gm_l6;
                                    uint64_t t100 = gm_l7;
                                    gm_b16_8 t101 = gm_f_reloc_const_expr_n0npv0j((void *)NULL, cx, NULL, &(*(gm_tolo0a0gi7j55 *)((uint8_t *)&F.l18)), t99, t100);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t102 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t98, t101);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                            void * t103 = (void *)((uint8_t *)&F.l12);
                            uint64_t t104 = gm_l16;
                            uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                            gm_t2lqu8jsj511d t106;
                            GM_ST(uint64_t, ((uint8_t *)&t106 + 0), t104);
                            GM_ST(uint64_t, ((uint8_t *)&t106 + 8), t105);
                            gm_b0_1 t107 = gm_f_write_r09b5s4((void *)NULL, cx, NULL, t103, t106);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t108 = (void *)((uint8_t *)&F.l13);
                            gm_b0_1 t109 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t108, ((uint8_t)123ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t110 = (void *)((uint8_t *)&F.l13);
                            void * t111 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t113 = GM_LD(uint64_t, ((uint8_t *)&F.l17));
                            uint64_t t114 = (uint64_t)t113;
                            uint64_t t115 = GM_LD(uint64_t, ((uint8_t *)&F.l17));
                            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                            uint64_t r117; bool o118 = __builtin_add_overflow(t115, t116, &r117);
                            if (o118) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 181, 62);
                            uint64_t t119 = r117;
                            uint64_t t120 = (uint64_t)t119;
                            uint64_t t121 = (uintptr_t)t114;
                            uint64_t t122 = (uintptr_t)t120;
                            if (t121 > t122 || t122 > (uintptr_t)t112) gm_trap_slice(t121, t122, t112, gm_srcuro7l7pd15c2, 181, 36);
                            uint64_t t123 = ((uintptr_t)t120) - (uintptr_t)t114;
                            gm_b16_8 t124;
                            GM_ST(void *, (uint8_t *)&t124, (void *)(((uint8_t *)t111 + (uintptr_t)t114 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t124 + 8, (uintptr_t)(t123));
                            gm_b0_1 t125 = gm_f_write_byte_list_dej7q8h((void *)NULL, cx, NULL, t110, t124);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t126 = (void *)((uint8_t *)&F.l13);
                            gm_b0_1 t127 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t126, ((uint8_t)125ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
gm_lb11:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 170, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t128 = gm_l15;
            uint64_t t129 = (uint64_t)((uint64_t)t128 + (uint64_t)((uint64_t)1ULL));
            gm_l15 = t129;
        }
    }
gm_lb6:;
    {
        void * t130 = gm_l0;
        gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
        gm_b16_8 t132 = gm_l2;
        gm_t6j6smj7qoctu t133;
        GM_ST(gm_b16_8, ((uint8_t *)&t133 + 0), t131);
        GM_ST(gm_b16_8, ((uint8_t *)&t133 + 16), t132);
        gm_b0_1 t134 = gm_f_write_kckisnd((void *)NULL, cx, NULL, t130, &t133);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t135 = gm_l1;
        gm_b16_8 t136 = gm_l2;
        gm_b16_8 t137 = gm_l2;
        uint64_t t138 = gm_l3;
        gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
        gm_tmr5oep1578tb t140;
        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 0), t136);
        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 16), t137);
        GM_ST(uint64_t, ((uint8_t *)&t140 + 32), t138);
        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 40), t139);
        gm_b0_1 t141 = gm_f_write_2ccar5c((void *)NULL, cx, NULL, t135, &t140);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_static_const_9m70d5v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, uint64_t a3, gm_b16_8 a4, gm_b16_8 a5, void * a6, uint64_t a7) {
    struct gm_fr_emit_static_const_9m70d5v F;
    void * gm_l0; /* types */
    void * gm_l1; /* decls */
    gm_b16_8 gm_l2; /* name */
    uint64_t gm_l3; /* al */
    gm_b16_8 gm_l4; /* bytes */
    gm_b16_8 gm_l5; /* relocs */
    void * gm_l6; /* layouts */
    uint64_t gm_l7; /* ptr_bytes */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* k */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* k */
    GM_STACK_CHECK(&F, 1551u);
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
    gm_t651kbmas7o9b gm_l19;
    gm_trqfvmjtt4sij gm_l20;
    gm_t4d3fc8larde9 gm_l21;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint8_t t15 = ((t14 == ((uint64_t)0ULL)));
    if (t15) {
        void * t16 = gm_l1;
        gm_b16_8 t17 = gm_l2;
        uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t19 = (t18 > ((uint64_t)1ULL) ? t18 : ((uint64_t)1ULL));
        uint64_t t20 = gm_l3;
        gm_tgbgti82mf879 t21;
        GM_ST(gm_b16_8, ((uint8_t *)&t21 + 0), t17);
        GM_ST(uint64_t, ((uint8_t *)&t21 + 16), t19);
        GM_ST(uint64_t, ((uint8_t *)&t21 + 24), t20);
        gm_b0_1 t22 = gm_f_write_28ae9gk_sso7d0d((void *)NULL, cx, NULL, t16, &t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t23 = gm_l1;
        gm_b16_8 t24 = gm_l4;
        gm_b0_1 t25 = gm_f_write_byte_list_dej7q8h_sso7d0d((void *)NULL, cx, NULL, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t26 = gm_l1;
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(gm_sg398rgmck67b));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(3));
        gm_b0_1 t28 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t26, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint64_t t30 = (uint64_t)t29;
    uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t t32 = (uint64_t)t31;
    uint64_t t33 = gm_l7;
    uint64_t r34; bool o35 = __builtin_mul_overflow(t32, t33, &r34);
    if (o35) gm_trap("integer overflow in `*`", gm_srcuro7l7pd15c2, 159, 26);
    uint64_t t36 = r34;
    uint8_t t37 = ((t30 == t36));
    if (t37) {
        void * t38 = gm_l1;
        gm_b16_8 t39 = gm_l2;
        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t41 = gm_l3;
        gm_tgbgti82mf879 t42;
        GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t39);
        GM_ST(uint64_t, ((uint8_t *)&t42 + 16), t40);
        GM_ST(uint64_t, ((uint8_t *)&t42 + 24), t41);
        gm_b0_1 t43 = gm_f_write_tfcldh0_sso7d0d((void *)NULL, cx, NULL, t38, &t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t44 = gm_l5;
        gm_l8 = t44;
        gm_l9 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t45 = gm_l9;
                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint8_t t47 = (t45 < t46);
                if (!t47) {
                    goto gm_lb1;
                }
                {
                    {
                        uint64_t t48 = gm_l9;
                        void * t49 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t51 = gm_l9;
                        gm_tolo0a0gi7j55 t52 = GM_LD(gm_tolo0a0gi7j55, (((uint8_t *)t49) + (uintptr_t)t51 * 40));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l19 + 0), t48);
                        GM_ST(gm_tolo0a0gi7j55, ((uint8_t *)&gm_l19 + 8), t52);
                    }
                    {
                        {
                            uint64_t t53 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                            gm_l10 = t53;
                            {
                                memmove(((uint8_t *)&F.l11), (((uint8_t *)&gm_l19) + 8), 40);
                            }
                            uint64_t t54 = gm_l10;
                            uint8_t t55 = (t54 > ((uint64_t)0ULL));
                            if (t55) {
                                void * t56 = gm_l1;
                                gm_b16_8 t57;
                                GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sg5gdnrith2i6));
                                GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(2));
                                gm_b0_1 t58 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t56, t57);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t59 = gm_l1;
                                void * t60 = gm_l6;
                                uint64_t t61 = gm_l7;
                                gm_b16_8 t62 = gm_f_reloc_const_expr_n0npv0j_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tolo0a0gi7j55 *)((uint8_t *)&F.l11)), t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t63 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t59, t62);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 161, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t64 = gm_l9;
                uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                gm_l9 = t65;
            }
        }
gm_lb1:;
        void * t66 = gm_l1;
        gm_b16_8 t67;
        GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sg398rgmck67b));
        GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(3));
        gm_b0_1 t68 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t66, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t69;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t69, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t69;
    }
    {
        gm_trqfvmjtt4sij t70;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t70, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l13 = t70;
    }
    {
        uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t72 = (uint64_t)t71;
        gm_b16_8 t73 = gm_l5;
        uint64_t t74 = gm_l7;
        gm_f_c_fields_f08m9d6_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t72, t73, t74);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
    gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
    gm_l14 = t76;
    gm_l15 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t77 = gm_l15;
            uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
            uint8_t t79 = (t77 < t78);
            if (!t79) {
                goto gm_lb6;
            }
            {
                {
                    uint64_t t80 = gm_l15;
                    void * t81 = GM_LD(void *, ((uint8_t *)&gm_l14));
                    uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint64_t t83 = gm_l15;
                    gm_t44l029marmgu t84 = GM_LD(gm_t44l029marmgu, (((uint8_t *)t81) + (uintptr_t)t83 * 64));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l21 + 0), t80);
                    GM_ST(gm_t44l029marmgu, ((uint8_t *)&gm_l21 + 8), t84);
                }
                {
                    {
                        uint64_t t85 = GM_LD(uint64_t, ((uint8_t *)&gm_l21));
                        gm_l16 = t85;
                        memmove(((uint8_t *)&F.l17), (((uint8_t *)&gm_l21) + 8), 64);
                        uint64_t t86 = gm_l16;
                        uint8_t t87 = (t86 > ((uint64_t)0ULL));
                        if (t87) {
                            void * t88 = (void *)((uint8_t *)&F.l12);
                            gm_b0_1 t89 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t88, ((uint8_t)32ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t90 = (void *)((uint8_t *)&F.l13);
                            gm_b16_8 t91;
                            GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sg5gdnrith2i6));
                            GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(2));
                            gm_b0_1 t92 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t90, t91);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t93 = (uint8_t)(((((uint8_t *)&F.l17) + 16))[40] != 0);
                                if (!t93) {
                                    goto gm_lb12;
                                }
                                {
                                    memmove(((uint8_t *)&F.l18), (((uint8_t *)&F.l17) + 16), 40);
                                }
                                void * t94 = (void *)((uint8_t *)&F.l12);
                                uint64_t t95 = gm_l16;
                                gm_t4ce0jd3tdro4 t96;
                                GM_ST(uint64_t, ((uint8_t *)&t96 + 0), t95);
                                gm_b0_1 t97 = gm_f_write_d3cj035_sso7d0d((void *)NULL, cx, NULL, t94, t96);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    void * t98 = (void *)((uint8_t *)&F.l13);
                                    void * t99 = gm_l6;
                                    uint64_t t100 = gm_l7;
                                    gm_b16_8 t101 = gm_f_reloc_const_expr_n0npv0j_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tolo0a0gi7j55 *)((uint8_t *)&F.l18)), t99, t100);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t102 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t98, t101);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                            void * t103 = (void *)((uint8_t *)&F.l12);
                            uint64_t t104 = gm_l16;
                            uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                            gm_t2lqu8jsj511d t106;
                            GM_ST(uint64_t, ((uint8_t *)&t106 + 0), t104);
                            GM_ST(uint64_t, ((uint8_t *)&t106 + 8), t105);
                            gm_b0_1 t107 = gm_f_write_r09b5s4_sso7d0d((void *)NULL, cx, NULL, t103, t106);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t108 = (void *)((uint8_t *)&F.l13);
                            gm_b0_1 t109 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t108, ((uint8_t)123ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t110 = (void *)((uint8_t *)&F.l13);
                            void * t111 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t113 = GM_LD(uint64_t, ((uint8_t *)&F.l17));
                            uint64_t t114 = (uint64_t)t113;
                            uint64_t t115 = GM_LD(uint64_t, ((uint8_t *)&F.l17));
                            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&F.l17) + 8));
                            uint64_t r117; bool o118 = __builtin_add_overflow(t115, t116, &r117);
                            if (o118) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 181, 62);
                            uint64_t t119 = r117;
                            uint64_t t120 = (uint64_t)t119;
                            uint64_t t121 = (uintptr_t)t114;
                            uint64_t t122 = (uintptr_t)t120;
                            if (t121 > t122 || t122 > (uintptr_t)t112) gm_trap_slice(t121, t122, t112, gm_srcuro7l7pd15c2, 181, 36);
                            uint64_t t123 = ((uintptr_t)t120) - (uintptr_t)t114;
                            gm_b16_8 t124;
                            GM_ST(void *, (uint8_t *)&t124, (void *)(((uint8_t *)t111 + (uintptr_t)t114 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t124 + 8, (uintptr_t)(t123));
                            gm_b0_1 t125 = gm_f_write_byte_list_dej7q8h_sso7d0d((void *)NULL, cx, NULL, t110, t124);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t126 = (void *)((uint8_t *)&F.l13);
                            gm_b0_1 t127 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t126, ((uint8_t)125ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
gm_lb11:;
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 170, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t128 = gm_l15;
            uint64_t t129 = (uint64_t)((uint64_t)t128 + (uint64_t)((uint64_t)1ULL));
            gm_l15 = t129;
        }
    }
gm_lb6:;
    {
        void * t130 = gm_l0;
        gm_b16_8 t131 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
        gm_b16_8 t132 = gm_l2;
        gm_t6j6smj7qoctu t133;
        GM_ST(gm_b16_8, ((uint8_t *)&t133 + 0), t131);
        GM_ST(gm_b16_8, ((uint8_t *)&t133 + 16), t132);
        gm_b0_1 t134 = gm_f_write_kckisnd_sso7d0d((void *)NULL, cx, NULL, t130, &t133);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t135 = gm_l1;
        gm_b16_8 t136 = gm_l2;
        gm_b16_8 t137 = gm_l2;
        uint64_t t138 = gm_l3;
        gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
        gm_tmr5oep1578tb t140;
        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 0), t136);
        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 16), t137);
        GM_ST(uint64_t, ((uint8_t *)&t140 + 32), t138);
        GM_ST(gm_b16_8, ((uint8_t *)&t140 + 40), t139);
        gm_b0_1 t141 = gm_f_write_2ccar5c_sso7d0d((void *)NULL, cx, NULL, t135, &t140);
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
inline __attribute__((aligned(4))) void gm_f_eval_static_cell_vj65jm2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_eval_static_cell_vj65jm2 F;
    void * gm_l0; /* g */
    gm_to3r6jqo24gs1 gm_l1; /* sc */
    uint64_t gm_l2; /* size */
    uint64_t gm_l3; /* al */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 686u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqgtd5gtgj65s gm_l8;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 16));
    GM_ST(gm_b16_8, (((uint8_t *)t7) + 3640), t8);
    void * t9 = gm_l0;
    void * t10 = (void *)(((uint8_t *)t9) + 8);
    gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 8));
    uint64_t t12 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t12;
    void * t13 = gm_l0;
    void * t14 = (void *)(((uint8_t *)t13) + 8);
    gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 8));
    uint64_t t16 = gm_f_align_uu2harl((void *)NULL, cx, NULL, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t17 = (t16 > ((uint64_t)1ULL) ? t16 : ((uint64_t)1ULL));
    gm_l3 = t17;
    {
        gm_trqfvmjtt4sij t18;
        gm_f_list_uvfu1k1((void *)&t18, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t18;
    }
    void * t19 = (void *)((uint8_t *)&F.l4);
    uint64_t t20 = gm_l2;
    uint64_t t21 = (uint64_t)t20;
    gm_b0_1 t22 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t19, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
                        void * t27 = (void *)((uint8_t *)&F.l4);
                        gm_b0_1 t28 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t27, ((uint8_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 68, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t29 = gm_l6;
            uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t30;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t31;
        gm_f_list_opmir2c((void *)&t31, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t31;
    }
    {
        void * t32 = gm_l0;
        void * t33 = GM_LD(void *, ((uint8_t *)a1));
        gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 8));
        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        void * t36 = (void *)((uint8_t *)&F.l7);
        gm_t6evimt84lndq t37 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t33));
        gm_f_value_bytes_qm8egmj((void *)&gm_l8, (void *)NULL, cx, NULL, t32, &t37, t34, t35, ((uint64_t)0ULL), t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t38) {
    } else {
        gm_t08olq97rscn3 t39 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l8) + 8));
        memset(&(*(gm_thurhjcd6q4tj *)gm_out), 0, sizeof (*(gm_thurhjcd6q4tj *)gm_out));
        ((uint8_t *)&(*(gm_thurhjcd6q4tj *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_thurhjcd6q4tj *)gm_out) + 8), t39);
        goto gm_fdone;
    }
    {
        gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 16));
        uint64_t t41 = gm_l3;
        gm_trqfvmjtt4sij t42 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l4));
        gm_trqfvmjtt4sij t43 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l7));
        gm_tl8q535sl1cmf t44;
        GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t40);
        GM_ST(uint64_t, ((uint8_t *)&t44 + 16), t41);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t44 + 24), t42);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t44 + 64), t43);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thurhjcd6q4tj *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thurhjcd6q4tj *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thurhjcd6q4tj *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_thurhjcd6q4tj *)gm_out))[0] = 0;
        GM_ST(gm_tl8q535sl1cmf, ((uint8_t *)&(*(gm_thurhjcd6q4tj *)gm_out) + 8), t44);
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
inline __attribute__((aligned(4))) void gm_f_eval_static_cell_vj65jm2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_eval_static_cell_vj65jm2 F;
    void * gm_l0; /* g */
    gm_to3r6jqo24gs1 gm_l1; /* sc */
    uint64_t gm_l2; /* size */
    uint64_t gm_l3; /* al */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 686u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqgtd5gtgj65s gm_l8;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 16));
    GM_ST(gm_b16_8, (((uint8_t *)t7) + 3640), t8);
    void * t9 = gm_l0;
    void * t10 = (void *)(((uint8_t *)t9) + 8);
    gm_t88rcucg1b7uk t11 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 8));
    uint64_t t12 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t12;
    void * t13 = gm_l0;
    void * t14 = (void *)(((uint8_t *)t13) + 8);
    gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 8));
    uint64_t t16 = gm_f_align_uu2harl_sso7d0d((void *)NULL, cx, NULL, t14, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t17 = (t16 > ((uint64_t)1ULL) ? t16 : ((uint64_t)1ULL));
    gm_l3 = t17;
    {
        gm_trqfvmjtt4sij t18;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t18, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t18;
    }
    void * t19 = (void *)((uint8_t *)&F.l4);
    uint64_t t20 = gm_l2;
    uint64_t t21 = (uint64_t)t20;
    gm_b0_1 t22 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t19, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
                        void * t27 = (void *)((uint8_t *)&F.l4);
                        gm_b0_1 t28 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t27, ((uint8_t)0ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 68, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t29 = gm_l6;
            uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t30;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t31;
        gm_f_list_opmir2c_sso7d0d((void *)&t31, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t31;
    }
    {
        void * t32 = gm_l0;
        void * t33 = GM_LD(void *, ((uint8_t *)a1));
        gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a1) + 8));
        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        void * t36 = (void *)((uint8_t *)&F.l7);
        gm_t6evimt84lndq t37 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t33));
        gm_f_value_bytes_qm8egmj_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t32, &t37, t34, t35, ((uint64_t)0ULL), t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t38 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t38) {
    } else {
        gm_t08olq97rscn3 t39 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l8) + 8));
        memset(&(*(gm_thurhjcd6q4tj *)gm_out), 0, sizeof (*(gm_thurhjcd6q4tj *)gm_out));
        ((uint8_t *)&(*(gm_thurhjcd6q4tj *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_thurhjcd6q4tj *)gm_out) + 8), t39);
        goto gm_fdone;
    }
    {
        gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 16));
        uint64_t t41 = gm_l3;
        gm_trqfvmjtt4sij t42 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l4));
        gm_trqfvmjtt4sij t43 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l7));
        gm_tl8q535sl1cmf t44;
        GM_ST(gm_b16_8, ((uint8_t *)&t44 + 0), t40);
        GM_ST(uint64_t, ((uint8_t *)&t44 + 16), t41);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t44 + 24), t42);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t44 + 64), t43);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thurhjcd6q4tj *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thurhjcd6q4tj *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thurhjcd6q4tj *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_thurhjcd6q4tj *)gm_out))[0] = 0;
        GM_ST(gm_tl8q535sl1cmf, ((uint8_t *)&(*(gm_thurhjcd6q4tj *)gm_out) + 8), t44);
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
extern __attribute__((aligned(4))) uint8_t gm_f_fn_1a29m1r(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_gen_consts_6ibghrc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_gen_consts_6ibghrc F;
    void * gm_l0; /* g */
    uint64_t gm_l5; /* i */
    gm_to3r6jqo24gs1 gm_l6; /* sc */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* gi */
    gm_b16_8 gm_l12; /* t */
    uint64_t gm_l13; /* size */
    uint64_t gm_l14; /* al */
    gm_b16_8 gm_l15; /* link */
    gm_b16_8 gm_l16; /* tls */
    gm_b16_8 gm_l17; /* tls */
    void * gm_l19; /* target */
    void * gm_l20; /* cell */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    gm_b16_8 gm_l25; /* sb */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_to3r6jqo24gs1 gm_l29; /* sc */
    uint64_t gm_l30; /* ptr_bytes */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint64_t gm_l36; /* k */
    uint64_t gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    uint64_t gm_l40; /* k */
    uint64_t gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint64_t gm_l44; /* k */
    void * gm_l45; /* ec */
    gm_b16_8 gm_l46; /* <tmp> */
    uint64_t gm_l47; /* <tmp> */
    uint64_t gm_l48; /* k */
    void * gm_l49; /* ec */
    gm_b16_8 gm_l50; /* <tmp> */
    uint64_t gm_l51; /* <tmp> */
    uint64_t gm_l53; /* al */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    gm_tf1bjg81u0glv gm_l57; /* r */
    GM_STACK_CHECK(&F, 5672u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tfeab279c16rr gm_l58;
    gm_thurhjcd6q4tj gm_l59;
    gm_tqgtd5gtgj65s gm_l60;
    gm_t964gsbl2irde gm_l61;
    uint64_t gm_l62;
    gm_tqgtd5gtgj65s gm_l63;
    gm_thurhjcd6q4tj gm_l64;
    gm_tqgtd5gtgj65s gm_l65;
    {
        {
            {
                gm_trqfvmjtt4sij t64;
                gm_f_list_uvfu1k1((void *)&t64, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l1 = t64;
                gm_trqfvmjtt4sij t65;
                gm_f_list_uvfu1k1((void *)&t65, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t65;
                gm_trqfvmjtt4sij t66;
                gm_f_list_uvfu1k1((void *)&t66, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l3 = t66;
                void * t67 = (void *)((uint8_t *)&F.l3);
                gm_b16_8 t68;
                GM_ST(void *, (uint8_t *)&t68, (void *)(gm_s31vj4bjbj0gj));
                GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(35));
                gm_b0_1 t69 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t67, t68);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_trqfvmjtt4sij t70;
                gm_f_list_kpclbhb((void *)&t70, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l4 = t70;
                gm_l5 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        if (!((uint8_t)1)) {
                            goto gm_lb2;
                        }
                        {
                            {
                                for (;;) {
                                    uint64_t t71 = gm_l5;
                                    void * t72 = gm_l0;
                                    uint64_t t73 = GM_LD(uint64_t, ((((uint8_t *)t72) + 3544) + 8));
                                    uint8_t t74 = (t71 < t73);
                                    if (!t74) {
                                        goto gm_lb5;
                                    }
                                    {
                                        {
                                            void * t75 = gm_l0;
                                            void * t76 = GM_LD(void *, (((uint8_t *)t75) + 3544));
                                            uint64_t t77 = GM_LD(uint64_t, ((((uint8_t *)t75) + 3544) + 8));
                                            uint64_t t78 = gm_l5;
                                            if ((uintptr_t)t78 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t78, t77, gm_srcuro7l7pd15c2, 233, 19);
                                            memmove(((uint8_t *)&gm_l6), (((uint8_t *)t76) + (uintptr_t)t78 * 32), 32);
                                        }
                                        uint64_t t79 = gm_l5;
                                        uint64_t r80; bool o81 = __builtin_add_overflow(t79, ((uint64_t)1ULL), &r80);
                                        if (o81) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 234, 13);
                                        uint64_t t82 = r80;
                                        gm_l5 = t82;
                                        {
                                            void * t83 = (void *)((uint8_t *)&F.l4);
                                            void * t84 = gm_l0;
                                            gm_to3r6jqo24gs1 t85 = GM_LD(gm_to3r6jqo24gs1, ((uint8_t *)&gm_l6));
                                            gm_f_eval_static_cell_vj65jm2((void *)&gm_l59, (void *)NULL, cx, NULL, t84, &t85);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t86 = (uint8_t)!((((uint8_t *)&gm_l59))[0] != 0);
                                            if (t86) {
                                            } else {
                                                gm_t08olq97rscn3 t87 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l59) + 8));
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 40, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 48, 0);
                                                ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out))[0] = 1;
                                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 8), t87);
                                                goto gm_fdone;
                                            }
                                            gm_b0_1 t88 = gm_f_push_nvjv3ds((void *)NULL, cx, NULL, t83, &(*(gm_tl8q535sl1cmf *)(((uint8_t *)&gm_l59) + 8)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                    }
gm_lb7:;
                                }
                            }
gm_lb5:;
                            void * t89 = gm_l0;
                            gm_f_drain_leoibma((void *)&gm_l60, (void *)NULL, cx, NULL, t89);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t90 = (uint8_t)!((((uint8_t *)&gm_l60))[0] != 0);
                            if (t90) {
                            } else {
                                gm_t08olq97rscn3 t91 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l60) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 40, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 48, 0);
                                ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 8), t91);
                                goto gm_fdone;
                            }
                            uint64_t t92 = gm_l5;
                            void * t93 = gm_l0;
                            uint64_t t94 = GM_LD(uint64_t, ((((uint8_t *)t93) + 3544) + 8));
                            uint8_t t95 = ((t92 == t94));
                            if (t95) {
                                goto gm_lb2;
                            }
                        }
gm_lb4:;
                    }
                }
gm_lb2:;
                gm_trqfvmjtt4sij t96;
                gm_f_list_uvfu1k1((void *)&t96, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l7 = t96;
                void * t97 = gm_l0;
                void * t98 = GM_LD(void *, ((uint8_t *)t97));
                void * t99 = GM_LD(void *, ((uint8_t *)t98));
                gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)t99) + 1704));
                gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&t100));
                gm_l8 = t101;
            }
            {
                gm_l9 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t102 = gm_l9;
                        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint8_t t104 = (t102 < t103);
                        if (!t104) {
                            goto gm_lb8;
                        }
                        {
                            {
                                uint64_t t105 = gm_l9;
                                void * t106 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t108 = gm_l9;
                                gm_tq7qjpkmqmc5s t109 = GM_LD(gm_tq7qjpkmqmc5s, (((uint8_t *)t106) + (uintptr_t)t108 * 104));
                                GM_ST(uint64_t, ((uint8_t *)&gm_l61 + 0), t105);
                                GM_ST(gm_tq7qjpkmqmc5s, ((uint8_t *)&gm_l61 + 8), t109);
                            }
                            {
                                {
                                    uint64_t t110 = GM_LD(uint64_t, ((uint8_t *)&gm_l61));
                                    gm_l10 = t110;
                                    {
                                        memmove(((uint8_t *)&F.l11), (((uint8_t *)&gm_l61) + 8), 104);
                                    }
                                    void * t111 = gm_l0;
                                    uint64_t t112 = gm_l10;
                                    gm_b16_8 t113 = gm_f_global_tag_gs7s3p6((void *)NULL, cx, NULL, t111, t112);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l12 = t113;
                                    void * t114 = gm_l0;
                                    gm_b16_8 t115 = gm_l12;
                                    gm_tnpifv20irnph t116;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t116 + 0), t115);
                                    gm_b16_8 t117 = gm_f_format_0o96lei((void *)NULL, cx, NULL, t116);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t118 = GM_LD(gm_b16_8, ((uint8_t *)&t117));
                                    GM_ST(gm_b16_8, (((uint8_t *)t114) + 3640), t118);
                                    void * t119 = gm_l0;
                                    void * t120 = (void *)(((uint8_t *)t119) + 8);
                                    gm_t88rcucg1b7uk t121 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l11) + 24));
                                    uint64_t t122 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t120, t121);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l13 = t122;
                                    void * t123 = gm_l0;
                                    void * t124 = (void *)(((uint8_t *)t123) + 8);
                                    gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l11) + 24));
                                    uint64_t t126 = gm_f_align_uu2harl((void *)NULL, cx, NULL, t124, t125);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t127 = (uint8_t)(((((uint8_t *)&F.l11) + 80))[8] != 0);
                                    if (t127) {
                                        uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 80));
                                        gm_l62 = t128;
                                    } else {
                                        gm_l62 = ((uint64_t)1ULL);
                                    }
                                    uint64_t t129 = gm_l62;
                                    uint64_t t130 = (t126 > t129 ? t126 : t129);
                                    uint64_t t131 = (t130 > ((uint64_t)1ULL) ? t130 : ((uint64_t)1ULL));
                                    gm_l14 = t131;
                                    {
                                        gm_b16_8 t132;
                                        GM_ST(void *, (uint8_t *)&t132, (void *)(gm_scc54gv4a7k04));
                                        GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(5));
                                        gm_th2lqbo77pvsc t133;
                                        GM_ST(uint8_t, (uint8_t *)&t133 + 17, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t133 + 18, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t133 + 20, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t133), t132);
                                        ((uint8_t *)&t133)[16] = 1;
                                        gm_th2lqbo77pvsc t134 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l11) + 56));
                                        uint8_t t135 = (gm_eq0ogca82g1f(((uint8_t *)&t134), ((uint8_t *)&t133)));
                                        if (t135) {
                                            void * t136 = (void *)((uint8_t *)&F.l7);
                                            gm_b16_8 t137 = gm_l12;
                                            gm_tnpifv20irnph t138;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t138 + 0), t137);
                                            gm_b0_1 t139 = gm_f_write_80k6mh9((void *)NULL, cx, NULL, t136, t138);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb10;
                                        }
                                    }
                                    {
                                        {
                                            uint8_t t140 = (uint8_t)(((((uint8_t *)&F.l11) + 56))[16] != 0);
                                            if (!t140) {
                                                goto gm_lb14;
                                            }
                                            gm_b16_8 t141 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 56));
                                            gm_l15 = t141;
                                            uint8_t t142 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 48));
                                            if (t142) {
                                                gm_b16_8 t143;
                                                GM_ST(void *, (uint8_t *)&t143, (void *)(gm_slpqve1dqssq0));
                                                GM_ST(uintptr_t, (uint8_t *)&t143 + 8, (uintptr_t)(7));
                                                gm_l16 = t143;
                                            } else {
                                                gm_b16_8 t144;
                                                GM_ST(void *, (uint8_t *)&t144, (void *)(gm_sr4qbrk6tlgaa));
                                                GM_ST(uintptr_t, (uint8_t *)&t144 + 8, (uintptr_t)(0));
                                                gm_l16 = t144;
                                            }
                                            void * t145 = (void *)((uint8_t *)&F.l7);
                                            gm_b16_8 t146 = gm_l16;
                                            gm_b16_8 t147 = gm_l12;
                                            gm_b16_8 t148 = gm_l15;
                                            gm_b16_8 t149 = gm_f_c_string_n7h27b3((void *)NULL, cx, NULL, t148);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_tfeab279c16rr t150;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t150 + 0), t146);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t150 + 16), t147);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t150 + 32), t149);
                                            gm_b0_1 t151 = gm_f_write_e5h23ca((void *)NULL, cx, NULL, t145, &t150);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb10;
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    uint8_t t152 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 48));
                                    if (t152) {
                                        gm_b16_8 t153;
                                        GM_ST(void *, (uint8_t *)&t153, (void *)(gm_slpqve1dqssq0));
                                        GM_ST(uintptr_t, (uint8_t *)&t153 + 8, (uintptr_t)(7));
                                        gm_l17 = t153;
                                    } else {
                                        gm_b16_8 t154;
                                        GM_ST(void *, (uint8_t *)&t154, (void *)(gm_sr4qbrk6tlgaa));
                                        GM_ST(uintptr_t, (uint8_t *)&t154 + 8, (uintptr_t)(0));
                                        gm_l17 = t154;
                                    }
                                    {
                                        void * t155 = (void *)((uint8_t *)&F.l7);
                                        gm_b16_8 t156 = gm_l17;
                                        gm_b16_8 t157 = gm_l12;
                                        uint64_t t158 = gm_l13;
                                        uint64_t t159 = (t158 > ((uint64_t)1ULL) ? t158 : ((uint64_t)1ULL));
                                        uint64_t t160 = gm_l14;
                                        gm_teqsi7sd08g9f t161;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t161 + 0), t156);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t161 + 16), t157);
                                        GM_ST(uint64_t, ((uint8_t *)&t161 + 32), t159);
                                        GM_ST(uint64_t, ((uint8_t *)&t161 + 40), t160);
                                        gm_b0_1 t162 = gm_f_write_lket48d((void *)NULL, cx, NULL, t155, &t161);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    {
                                        gm_trqfvmjtt4sij t163;
                                        gm_f_list_uvfu1k1((void *)&t163, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l18 = t163;
                                    }
                                    uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 48));
                                    if (t164) {
                                        void * t165 = (void *)((uint8_t *)&F.l18);
                                        gm_l19 = t165;
                                    } else {
                                        void * t166 = (void *)((uint8_t *)&F.l3);
                                        gm_l19 = t166;
                                    }
                                    {
                                        {
                                            uint8_t t167 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l11) + 96)) != 0);
                                            if (!t167) {
                                                goto gm_lb16;
                                            }
                                            void * t168 = GM_LD(void *, (((uint8_t *)&F.l11) + 96));
                                            gm_l20 = t168;
                                            {
                                                gm_trqfvmjtt4sij t169;
                                                gm_f_list_uvfu1k1((void *)&t169, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                F.l21 = t169;
                                            }
                                            gm_l23 = ((uint64_t)0ULL);
                                            uint64_t t170 = gm_l13;
                                            gm_l22 = t170;
                                            {
                                                for (;;) {
                                                    uint64_t t171 = gm_l23;
                                                    uint64_t t172 = gm_l22;
                                                    uint8_t t173 = (t171 < t172);
                                                    if (!t173) {
                                                        goto gm_lb17;
                                                    }
                                                    {
                                                        {
                                                            {
                                                                void * t174 = (void *)((uint8_t *)&F.l21);
                                                                gm_b0_1 t175 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t174, ((uint8_t)0ULL));
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                goto gm_lb20;
                                                            }
gm_lb21:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 266, 13);
                                                        }
gm_lb20:;
                                                    }
gm_lb19:;
                                                    uint64_t t176 = gm_l23;
                                                    uint64_t t177 = (uint64_t)((uint64_t)t176 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l23 = t177;
                                                }
                                            }
gm_lb17:;
                                            {
                                                gm_trqfvmjtt4sij t178;
                                                gm_f_list_opmir2c((void *)&t178, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                F.l24 = t178;
                                            }
                                            {
                                                void * t179 = gm_l0;
                                                void * t180 = gm_l20;
                                                gm_t88rcucg1b7uk t181 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l11) + 24));
                                                gm_b16_8 t182 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                                                void * t183 = (void *)((uint8_t *)&F.l24);
                                                gm_t6evimt84lndq t184 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t180));
                                                gm_f_value_bytes_qm8egmj((void *)&gm_l63, (void *)NULL, cx, NULL, t179, &t184, t181, t182, ((uint64_t)0ULL), t183);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            uint8_t t185 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                                            if (t185) {
                                            } else {
                                                gm_t08olq97rscn3 t186 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l63) + 8));
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 40, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 48, 0);
                                                ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out))[0] = 1;
                                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 8), t186);
                                                goto gm_fdone;
                                            }
                                            uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&F.l21) + 8));
                                            uint8_t t188 = (t187 > ((uint64_t)0ULL));
                                            if (t188) {
                                                void * t189 = gm_l0;
                                                gm_b16_8 t190 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                                                gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                                                gm_b16_8 t192 = gm_f_static_bytes_u0uvco3((void *)NULL, cx, NULL, t189, t191);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l25 = t192;
                                                void * t193 = gm_l19;
                                                gm_b16_8 t194 = gm_l12;
                                                gm_b16_8 t195 = gm_l25;
                                                uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)&F.l21) + 8));
                                                gm_tftksr4op114e t197;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t197 + 0), t194);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t197 + 16), t195);
                                                GM_ST(uint64_t, ((uint8_t *)&t197 + 32), t196);
                                                gm_b0_1 t198 = gm_f_write_dhp21l9((void *)NULL, cx, NULL, t193, &t197);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            gm_b16_8 t199 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                                            gm_l26 = t199;
                                            gm_l27 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t200 = gm_l27;
                                                    uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                    uint8_t t202 = (t200 < t201);
                                                    if (!t202) {
                                                        goto gm_lb22;
                                                    }
                                                    {
                                                        void * t203 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                                        uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                        uint64_t t205 = gm_l27;
                                                        {
                                                            {
                                                                {
                                                                    memmove(((uint8_t *)&F.l28), (((uint8_t *)t203) + (uintptr_t)t205 * 40), 40);
                                                                }
                                                                {
                                                                    void * t206 = gm_l19;
                                                                    gm_b16_8 t207 = GM_LD(gm_b16_8, (((uint8_t *)&F.l28) + 8));
                                                                    uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 24));
                                                                    gm_b16_8 t209 = gm_l12;
                                                                    uint64_t t210 = GM_LD(uint64_t, ((uint8_t *)&F.l28));
                                                                    gm_thddbqb6snabm t211;
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t211 + 0), t207);
                                                                    GM_ST(uint64_t, ((uint8_t *)&t211 + 16), t208);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t211 + 24), t209);
                                                                    GM_ST(uint64_t, ((uint8_t *)&t211 + 40), t210);
                                                                    gm_b0_1 t212 = gm_f_write_vlrefbu((void *)NULL, cx, NULL, t206, &t211);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                goto gm_lb25;
                                                            }
gm_lb26:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 273, 13);
                                                        }
gm_lb25:;
                                                    }
gm_lb24:;
                                                    uint64_t t213 = gm_l27;
                                                    uint64_t t214 = (uint64_t)((uint64_t)t213 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l27 = t214;
                                                }
                                            }
gm_lb22:;
                                            goto gm_lb15;
                                        }
gm_lb16:;
                                    }
gm_lb15:;
                                    uint8_t t215 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 48));
                                    if (t215) {
                                        {
                                            void * t216 = (void *)((uint8_t *)&F.l7);
                                            gm_b16_8 t217 = gm_l12;
                                            gm_b16_8 t218 = gm_l12;
                                            gm_b16_8 t219 = gm_l12;
                                            gm_b16_8 t220 = gm_l12;
                                            gm_b16_8 t221 = gm_l12;
                                            gm_b16_8 t222 = gm_l12;
                                            gm_b16_8 t223 = gm_l12;
                                            gm_th2d9c7aju8hp t224;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 0), t217);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 16), t218);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 32), t219);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 48), t220);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 64), t221);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 80), t222);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 96), t223);
                                            gm_b0_1 t225 = gm_f_write_qbs7gku((void *)NULL, cx, NULL, t216, &t224);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        {
                                            void * t226 = gm_l0;
                                            void * t227 = (void *)(((uint8_t *)t226) + 1984);
                                            gm_b16_8 t228 = gm_l12;
                                            gm_b16_8 t229 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                                            gm_t6j6smj7qoctu t230;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t230 + 0), t228);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t230 + 16), t229);
                                            gm_b0_1 t231 = gm_f_write_ufh35j8((void *)NULL, cx, NULL, t227, &t230);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                    }
                                    goto gm_lb11;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 242, 5);
                            }
gm_lb11:;
                        }
gm_lb10:;
                        uint64_t t232 = gm_l9;
                        uint64_t t233 = (uint64_t)((uint64_t)t232 + (uint64_t)((uint64_t)1ULL));
                        gm_l9 = t233;
                    }
                }
gm_lb8:;
            }
            {
                {
                    for (;;) {
                        uint64_t t234 = gm_l5;
                        void * t235 = gm_l0;
                        uint64_t t236 = GM_LD(uint64_t, ((((uint8_t *)t235) + 3544) + 8));
                        uint8_t t237 = (t234 < t236);
                        if (!t237) {
                            goto gm_lb27;
                        }
                        {
                            {
                                void * t238 = gm_l0;
                                void * t239 = GM_LD(void *, (((uint8_t *)t238) + 3544));
                                uint64_t t240 = GM_LD(uint64_t, ((((uint8_t *)t238) + 3544) + 8));
                                uint64_t t241 = gm_l5;
                                if ((uintptr_t)t241 >= (uintptr_t)(t240)) gm_trap_index((uintptr_t)t241, t240, gm_srcuro7l7pd15c2, 284, 15);
                                memmove(((uint8_t *)&gm_l29), (((uint8_t *)t239) + (uintptr_t)t241 * 32), 32);
                            }
                            uint64_t t242 = gm_l5;
                            uint64_t r243; bool o244 = __builtin_add_overflow(t242, ((uint64_t)1ULL), &r243);
                            if (o244) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 285, 9);
                            uint64_t t245 = r243;
                            gm_l5 = t245;
                            {
                                void * t246 = (void *)((uint8_t *)&F.l4);
                                void * t247 = gm_l0;
                                gm_to3r6jqo24gs1 t248 = GM_LD(gm_to3r6jqo24gs1, ((uint8_t *)&gm_l29));
                                gm_f_eval_static_cell_vj65jm2((void *)&gm_l64, (void *)NULL, cx, NULL, t247, &t248);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t249 = (uint8_t)!((((uint8_t *)&gm_l64))[0] != 0);
                                if (t249) {
                                } else {
                                    gm_t08olq97rscn3 t250 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l64) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 40, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 48, 0);
                                    ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 8), t250);
                                    goto gm_fdone;
                                }
                                gm_b0_1 t251 = gm_f_push_nvjv3ds((void *)NULL, cx, NULL, t246, &(*(gm_tl8q535sl1cmf *)(((uint8_t *)&gm_l64) + 8)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
gm_lb29:;
                    }
                }
gm_lb27:;
                void * t252 = gm_l0;
                gm_f_drain_leoibma((void *)&gm_l65, (void *)NULL, cx, NULL, t252);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t253 = (uint8_t)!((((uint8_t *)&gm_l65))[0] != 0);
                if (t253) {
                } else {
                    gm_t08olq97rscn3 t254 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l65) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out))[0] = 1;
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 8), t254);
                    goto gm_fdone;
                }
                uint64_t t255 = gm_l5;
                void * t256 = gm_l0;
                uint64_t t257 = GM_LD(uint64_t, ((((uint8_t *)t256) + 3544) + 8));
                uint8_t t258 = (!(t255 == t257));
                if (t258) {
                    gm_tl874t2atnlh3 t259 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                    gm_b16_8 t260;
                    GM_ST(void *, (uint8_t *)&t260, (void *)(gm_s2uimijqjekbd));
                    GM_ST(uintptr_t, (uint8_t *)&t260 + 8, (uintptr_t)(66));
                    gm_t08olq97rscn3 t261;
                    gm_f_unsupported_531q51r((void *)&t261, (void *)NULL, cx, NULL, t259, t260);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out))[0] = 1;
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 8), t261);
                    goto gm_fdone;
                }
                void * t262 = gm_l0;
                uint64_t t263 = GM_LD(uint64_t, ((((uint8_t *)t262) + 8) + 8));
                gm_l30 = t263;
                gm_t4c7ipjj9s3fp t264;
                gm_f_hash_map_lljdp3h((void *)&t264, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l31 = t264;
                gm_trqfvmjtt4sij t265;
                gm_f_list_s83jn2q((void *)&t265, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld63_1;
                }
                F.l32 = t265;
                gm_trqfvmjtt4sij t266;
                gm_f_list_uvfu1k1((void *)&t266, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld63_1;
                }
                F.l33 = t266;
                gm_l35 = ((uint64_t)0ULL);
                uint64_t t267 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                gm_l34 = t267;
                {
                    for (;;) {
                        uint64_t t268 = gm_l35;
                        uint64_t t269 = gm_l34;
                        uint8_t t270 = (t268 < t269);
                        if (!t270) {
                            goto gm_lb30;
                        }
                        {
                            {
                                {
                                    uint64_t t271 = gm_l35;
                                    gm_l36 = t271;
                                    void * t272 = (void *)((uint8_t *)&F.l31);
                                    void * t273 = GM_LD(void *, ((uint8_t *)&F.l4));
                                    uint64_t t274 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                    uint64_t t275 = gm_l36;
                                    if ((uintptr_t)t275 >= (uintptr_t)(t274)) gm_trap_index((uintptr_t)t275, t274, gm_srcuro7l7pd15c2, 298, 25);
                                    gm_b16_8 t276 = GM_LD(gm_b16_8, (((uint8_t *)t273) + (uintptr_t)t275 * 104));
                                    uint64_t t277 = gm_l36;
                                    gm_b0_1 t278 = gm_f_put_qoojoqv((void *)NULL, cx, NULL, t272, t276, t277);
                                    if (gm_unw.kind) {
                                        goto gm_ld63_1;
                                    }
                                    void * t279 = (void *)((uint8_t *)&F.l32);
                                    void * t280 = GM_LD(void *, ((uint8_t *)&F.l4));
                                    uint64_t t281 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                    uint64_t t282 = gm_l36;
                                    if ((uintptr_t)t282 >= (uintptr_t)(t281)) gm_trap_index((uintptr_t)t282, t281, gm_srcuro7l7pd15c2, 299, 44);
                                    uint64_t t283 = GM_LD(uint64_t, (((((uint8_t *)t280) + (uintptr_t)t282 * 104) + 24) + 8));
                                    uint64_t t284 = (uint64_t)t283;
                                    void * t285 = GM_LD(void *, ((uint8_t *)&F.l4));
                                    uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                    uint64_t t287 = gm_l36;
                                    if ((uintptr_t)t287 >= (uintptr_t)(t286)) gm_trap_index((uintptr_t)t287, t286, gm_srcuro7l7pd15c2, 299, 69);
                                    gm_b16_8 t288 = GM_LD(gm_b16_8, ((((uint8_t *)t285) + (uintptr_t)t287 * 104) + 64));
                                    uint64_t t289 = gm_l30;
                                    uint8_t t290 = gm_f_relocs_static_ok_hk7ipev(t284, t288, t289);
                                    gm_b0_1 t291 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t279, t290);
                                    if (gm_unw.kind) {
                                        goto gm_ld63_1;
                                    }
                                    void * t292 = (void *)((uint8_t *)&F.l33);
                                    gm_b0_1 t293 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t292, ((uint8_t)0ULL));
                                    if (gm_unw.kind) {
                                        goto gm_ld63_1;
                                    }
                                    goto gm_lb33;
                                }
gm_lb34:;
                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 297, 5);
                            }
gm_lb33:;
                        }
gm_lb32:;
                        uint64_t t294 = gm_l35;
                        uint64_t t295 = (uint64_t)((uint64_t)t294 + (uint64_t)((uint64_t)1ULL));
                        gm_l35 = t295;
                    }
                }
gm_lb30:;
            }
            {
                gm_trqfvmjtt4sij t296;
                gm_f_list_5dhgg4i((void *)&t296, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld63_1;
                }
                F.l37 = t296;
                gm_l39 = ((uint64_t)0ULL);
                uint64_t t297 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                gm_l38 = t297;
                {
                    for (;;) {
                        uint64_t t298 = gm_l39;
                        uint64_t t299 = gm_l38;
                        uint8_t t300 = (t298 < t299);
                        if (!t300) {
                            goto gm_lb35;
                        }
                        {
                            {
                                {
                                    uint64_t t301 = gm_l39;
                                    gm_l40 = t301;
                                    {
                                        {
                                            void * t302 = GM_LD(void *, ((uint8_t *)&F.l32));
                                            uint64_t t303 = GM_LD(uint64_t, (((uint8_t *)&F.l32) + 8));
                                            uint64_t t304 = gm_l40;
                                            if ((uintptr_t)t304 >= (uintptr_t)(t303)) gm_trap_index((uintptr_t)t304, t303, gm_srcuro7l7pd15c2, 304, 12);
                                            uint8_t t305 = GM_LD(uint8_t, (((uint8_t *)t302) + (uintptr_t)t304 * 1));
                                            if (!t305) {
                                                goto gm_lb41;
                                            }
                                            void * t306 = GM_LD(void *, ((uint8_t *)&F.l33));
                                            uint64_t t307 = GM_LD(uint64_t, (((uint8_t *)&F.l33) + 8));
                                            uint64_t t308 = gm_l40;
                                            if ((uintptr_t)t308 >= (uintptr_t)(t307)) gm_trap_index((uintptr_t)t308, t307, gm_srcuro7l7pd15c2, 304, 28);
                                            uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)t306) + (uintptr_t)t308 * 1));
                                            uint8_t t310 = ((t309 == ((uint8_t)0ULL)));
                                            if (!t310) {
                                                goto gm_lb41;
                                            }
                                            uint64_t t311 = gm_l40;
                                            gm_b16_8 t312 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                                            gm_b16_8 t313 = GM_LD(gm_b16_8, ((uint8_t *)&t312));
                                            void * t314 = (void *)((uint8_t *)&F.l31);
                                            gm_b16_8 t315 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                            gm_b16_8 t316 = GM_LD(gm_b16_8, ((uint8_t *)&F.l33));
                                            void * t317 = (void *)((uint8_t *)&F.l37);
                                            gm_b0_1 t318 = gm_f_order_cell_8gskdsr((void *)NULL, cx, NULL, t311, t313, t314, t315, t316, t317);
                                            if (gm_unw.kind) {
                                                goto gm_ld63_1;
                                            }
                                            goto gm_lb40;
                                        }
gm_lb41:;
                                    }
gm_lb40:;
                                    goto gm_lb38;
                                }
gm_lb39:;
                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 303, 5);
                            }
gm_lb38:;
                        }
gm_lb37:;
                        uint64_t t319 = gm_l39;
                        uint64_t t320 = (uint64_t)((uint64_t)t319 + (uint64_t)((uint64_t)1ULL));
                        gm_l39 = t320;
                    }
                }
gm_lb35:;
                gm_t4c7ipjj9s3fp t321;
                gm_f_hash_map_pmtva9d((void *)&t321, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld63_1;
                }
                F.l41 = t321;
                gm_l43 = ((uint64_t)0ULL);
                uint64_t t322 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                gm_l42 = t322;
                {
                    for (;;) {
                        uint64_t t323 = gm_l43;
                        uint64_t t324 = gm_l42;
                        uint8_t t325 = (t323 < t324);
                        if (!t325) {
                            goto gm_lb42;
                        }
                        {
                            {
                                {
                                    uint64_t t326 = gm_l43;
                                    gm_l44 = t326;
                                    void * t327 = GM_LD(void *, ((uint8_t *)&F.l4));
                                    uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                    uint64_t t329 = gm_l44;
                                    if ((uintptr_t)t329 >= (uintptr_t)(t328)) gm_trap_index((uintptr_t)t329, t328, gm_srcuro7l7pd15c2, 311, 16);
                                    void * t330 = (void *)(((uint8_t *)t327) + (uintptr_t)t329 * 104);
                                    gm_l45 = t330;
                                    void * t331 = (void *)((uint8_t *)&F.l41);
                                    void * t332 = gm_l45;
                                    gm_b16_8 t333 = GM_LD(gm_b16_8, ((uint8_t *)t332));
                                    void * t334 = GM_LD(void *, ((uint8_t *)&F.l32));
                                    uint64_t t335 = GM_LD(uint64_t, (((uint8_t *)&F.l32) + 8));
                                    uint64_t t336 = gm_l44;
                                    if ((uintptr_t)t336 >= (uintptr_t)(t335)) gm_trap_index((uintptr_t)t336, t335, gm_srcuro7l7pd15c2, 312, 54);
                                    uint8_t t337 = GM_LD(uint8_t, (((uint8_t *)t334) + (uintptr_t)t336 * 1));
                                    uint8_t t338 = (uint8_t)!t337;
                                    void * t339 = gm_l45;
                                    uint64_t t340 = GM_LD(uint64_t, ((((uint8_t *)t339) + 24) + 8));
                                    uint64_t t341 = (uint64_t)t340;
                                    void * t342 = gm_l45;
                                    gm_b16_8 t343 = GM_LD(gm_b16_8, (((uint8_t *)t342) + 64));
                                    gm_b16_8 t344 = GM_LD(gm_b16_8, ((uint8_t *)&t343));
                                    gm_tnq0k0jb30imm t345;
                                    GM_ST(uint8_t, (uint8_t *)&t345 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t345 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t345 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t345 + 0), t338);
                                    GM_ST(uint64_t, ((uint8_t *)&t345 + 8), t341);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t345 + 16), t344);
                                    gm_b0_1 t346 = gm_f_put_os4166r((void *)NULL, cx, NULL, t331, t333, &t345);
                                    if (gm_unw.kind) {
                                        goto gm_ld63_2;
                                    }
                                    void * t347 = GM_LD(void *, ((uint8_t *)&F.l32));
                                    uint64_t t348 = GM_LD(uint64_t, (((uint8_t *)&F.l32) + 8));
                                    uint64_t t349 = gm_l44;
                                    if ((uintptr_t)t349 >= (uintptr_t)(t348)) gm_trap_index((uintptr_t)t349, t348, gm_srcuro7l7pd15c2, 313, 16);
                                    uint8_t t350 = GM_LD(uint8_t, (((uint8_t *)t347) + (uintptr_t)t349 * 1));
                                    uint8_t t351 = (uint8_t)!t350;
                                    if (t351) {
                                        void * t352 = gm_l0;
                                        void * t353 = (void *)((uint8_t *)&F.l2);
                                        void * t354 = (void *)((uint8_t *)&F.l3);
                                        void * t355 = gm_l45;
                                        gm_b16_8 t356 = GM_LD(gm_b16_8, ((uint8_t *)t355));
                                        void * t357 = gm_l45;
                                        uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)t357) + 16));
                                        void * t359 = gm_l45;
                                        gm_b16_8 t360 = GM_LD(gm_b16_8, (((uint8_t *)t359) + 24));
                                        gm_b16_8 t361 = GM_LD(gm_b16_8, ((uint8_t *)&t360));
                                        void * t362 = gm_l45;
                                        gm_b16_8 t363 = GM_LD(gm_b16_8, (((uint8_t *)t362) + 64));
                                        gm_b16_8 t364 = GM_LD(gm_b16_8, ((uint8_t *)&t363));
                                        gm_b0_1 t365 = gm_f_emit_mut_const_gotpisg((void *)NULL, cx, NULL, t352, t353, t354, t356, t358, t361, t364);
                                        if (gm_unw.kind) {
                                            goto gm_ld63_2;
                                        }
                                    }
                                    goto gm_lb45;
                                }
gm_lb46:;
                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 310, 5);
                            }
gm_lb45:;
                        }
gm_lb44:;
                        uint64_t t366 = gm_l43;
                        uint64_t t367 = (uint64_t)((uint64_t)t366 + (uint64_t)((uint64_t)1ULL));
                        gm_l43 = t367;
                    }
                }
gm_lb42:;
            }
            {
                gm_b16_8 t368 = GM_LD(gm_b16_8, ((uint8_t *)&F.l37));
                gm_l46 = t368;
                gm_l47 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t369 = gm_l47;
                        uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                        uint8_t t371 = (t369 < t370);
                        if (!t371) {
                            goto gm_lb47;
                        }
                        {
                            void * t372 = GM_LD(void *, ((uint8_t *)&gm_l46));
                            uint64_t t373 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                            uint64_t t374 = gm_l47;
                            {
                                {
                                    uint64_t t375 = GM_LD(uint64_t, (((uint8_t *)t372) + (uintptr_t)t374 * 8));
                                    gm_l48 = t375;
                                    void * t376 = GM_LD(void *, ((uint8_t *)&F.l4));
                                    uint64_t t377 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                    uint64_t t378 = gm_l48;
                                    if ((uintptr_t)t378 >= (uintptr_t)(t377)) gm_trap_index((uintptr_t)t378, t377, gm_srcuro7l7pd15c2, 316, 16);
                                    void * t379 = (void *)(((uint8_t *)t376) + (uintptr_t)t378 * 104);
                                    gm_l49 = t379;
                                    void * t380 = (void *)((uint8_t *)&F.l1);
                                    void * t381 = (void *)((uint8_t *)&F.l2);
                                    void * t382 = gm_l49;
                                    gm_b16_8 t383 = GM_LD(gm_b16_8, ((uint8_t *)t382));
                                    void * t384 = gm_l49;
                                    uint64_t t385 = GM_LD(uint64_t, (((uint8_t *)t384) + 16));
                                    void * t386 = gm_l49;
                                    gm_b16_8 t387 = GM_LD(gm_b16_8, (((uint8_t *)t386) + 24));
                                    gm_b16_8 t388 = GM_LD(gm_b16_8, ((uint8_t *)&t387));
                                    void * t389 = gm_l49;
                                    gm_b16_8 t390 = GM_LD(gm_b16_8, (((uint8_t *)t389) + 64));
                                    gm_b16_8 t391 = GM_LD(gm_b16_8, ((uint8_t *)&t390));
                                    void * t392 = (void *)((uint8_t *)&F.l41);
                                    uint64_t t393 = gm_l30;
                                    gm_b0_1 t394 = gm_f_emit_static_const_9m70d5v((void *)NULL, cx, NULL, t380, t381, t383, t385, t388, t391, t392, t393);
                                    if (gm_unw.kind) {
                                        goto gm_ld63_2;
                                    }
                                    goto gm_lb50;
                                }
gm_lb51:;
                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 315, 5);
                            }
gm_lb50:;
                        }
gm_lb49:;
                        uint64_t t395 = gm_l47;
                        uint64_t t396 = (uint64_t)((uint64_t)t395 + (uint64_t)((uint64_t)1ULL));
                        gm_l47 = t396;
                    }
                }
gm_lb47:;
                void * t397 = (void *)((uint8_t *)&F.l2);
                gm_b16_8 t398 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                gm_b16_8 t399 = GM_LD(gm_b16_8, ((uint8_t *)&t398));
                gm_b0_1 t400 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t397, t399);
                if (gm_unw.kind) {
                    goto gm_ld63_2;
                }
                void * t401 = gm_l0;
                gm_b16_8 t402 = GM_LD(gm_b16_8, (((uint8_t *)t401) + 2552));
                gm_l50 = t402;
                gm_l51 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t403 = gm_l51;
                        uint64_t t404 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                        uint8_t t405 = (t403 < t404);
                        if (!t405) {
                            goto gm_lb52;
                        }
                        {
                            void * t406 = GM_LD(void *, ((uint8_t *)&gm_l50));
                            uint64_t t407 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                            uint64_t t408 = gm_l51;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l52), (((uint8_t *)t406) + (uintptr_t)t408 * 104), 104);
                                    }
                                    void * t409 = gm_l0;
                                    void * t410 = (void *)(((uint8_t *)t409) + 8);
                                    gm_t88rcucg1b7uk t411 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l52));
                                    uint64_t t412 = gm_f_align_uu2harl((void *)NULL, cx, NULL, t410, t411);
                                    if (gm_unw.kind) {
                                        goto gm_ld63_2;
                                    }
                                    uint64_t t413 = (t412 > ((uint64_t)1ULL) ? t412 : ((uint64_t)1ULL));
                                    gm_l53 = t413;
                                    {
                                        gm_trqfvmjtt4sij t414;
                                        gm_f_list_opmir2c((void *)&t414, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_ld63_2;
                                        }
                                        F.l54 = t414;
                                    }
                                    gm_b16_8 t415 = GM_LD(gm_b16_8, (((uint8_t *)&F.l52) + 48));
                                    gm_l55 = t415;
                                    gm_l56 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t416 = gm_l56;
                                            uint64_t t417 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                            uint8_t t418 = (t416 < t417);
                                            if (!t418) {
                                                goto gm_lb57;
                                            }
                                            {
                                                void * t419 = GM_LD(void *, ((uint8_t *)&gm_l55));
                                                uint64_t t420 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                uint64_t t421 = gm_l56;
                                                {
                                                    {
                                                        {
                                                            memmove(((uint8_t *)&gm_l57), (((uint8_t *)t419) + (uintptr_t)t421 * 24), 24);
                                                        }
                                                        {
                                                            void * t422 = (void *)((uint8_t *)&F.l54);
                                                            uint64_t t423 = GM_LD(uint64_t, ((uint8_t *)&gm_l57));
                                                            void * t424 = gm_l0;
                                                            gm_b16_8 t425 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l57) + 8));
                                                            gm_b16_8 t426 = gm_f_static_bytes_u0uvco3((void *)NULL, cx, NULL, t424, t425);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld63_2;
                                                            }
                                                            gm_tolo0a0gi7j55 t427;
                                                            GM_ST(uint8_t, (uint8_t *)&t427 + 33, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t427 + 34, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t427 + 36, 0);
                                                            GM_ST(uint64_t, ((uint8_t *)&t427 + 0), t423);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t427 + 8), t426);
                                                            GM_ST(uint64_t, ((uint8_t *)&t427 + 24), ((uint64_t)0ULL));
                                                            GM_ST(uint8_t, ((uint8_t *)&t427 + 32), ((uint8_t)1));
                                                            gm_b0_1 t428 = gm_f_push_vgtfcjf((void *)NULL, cx, NULL, t422, &t427);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld63_2;
                                                            }
                                                        }
                                                        goto gm_lb60;
                                                    }
gm_lb61:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 324, 9);
                                                }
gm_lb60:;
                                            }
gm_lb59:;
                                            uint64_t t429 = gm_l56;
                                            uint64_t t430 = (uint64_t)((uint64_t)t429 + (uint64_t)((uint64_t)1ULL));
                                            gm_l56 = t430;
                                        }
                                    }
gm_lb57:;
                                    uint64_t t431 = GM_LD(uint64_t, ((((uint8_t *)&F.l52) + 8) + 8));
                                    uint64_t t432 = (uint64_t)t431;
                                    gm_b16_8 t433 = GM_LD(gm_b16_8, ((uint8_t *)&F.l54));
                                    uint64_t t434 = gm_l30;
                                    uint8_t t435 = gm_f_relocs_static_ok_hk7ipev(t432, t433, t434);
                                    if (t435) {
                                        void * t436 = (void *)((uint8_t *)&F.l1);
                                        void * t437 = (void *)((uint8_t *)&F.l2);
                                        gm_b16_8 t438 = GM_LD(gm_b16_8, (((uint8_t *)&F.l52) + 88));
                                        uint64_t t439 = gm_l53;
                                        gm_b16_8 t440 = GM_LD(gm_b16_8, (((uint8_t *)&F.l52) + 8));
                                        gm_b16_8 t441 = GM_LD(gm_b16_8, ((uint8_t *)&t440));
                                        gm_b16_8 t442 = GM_LD(gm_b16_8, ((uint8_t *)&F.l54));
                                        gm_b16_8 t443 = GM_LD(gm_b16_8, ((uint8_t *)&t442));
                                        void * t444 = (void *)((uint8_t *)&F.l41);
                                        uint64_t t445 = gm_l30;
                                        gm_b0_1 t446 = gm_f_emit_static_const_9m70d5v((void *)NULL, cx, NULL, t436, t437, t438, t439, t441, t443, t444, t445);
                                        if (gm_unw.kind) {
                                            goto gm_ld63_2;
                                        }
                                    } else {
                                        void * t447 = gm_l0;
                                        void * t448 = (void *)((uint8_t *)&F.l2);
                                        void * t449 = (void *)((uint8_t *)&F.l3);
                                        gm_b16_8 t450 = GM_LD(gm_b16_8, (((uint8_t *)&F.l52) + 88));
                                        uint64_t t451 = gm_l53;
                                        gm_b16_8 t452 = GM_LD(gm_b16_8, (((uint8_t *)&F.l52) + 8));
                                        gm_b16_8 t453 = GM_LD(gm_b16_8, ((uint8_t *)&t452));
                                        gm_b16_8 t454 = GM_LD(gm_b16_8, ((uint8_t *)&F.l54));
                                        gm_b16_8 t455 = GM_LD(gm_b16_8, ((uint8_t *)&t454));
                                        gm_b0_1 t456 = gm_f_emit_mut_const_gotpisg((void *)NULL, cx, NULL, t447, t448, t449, t450, t451, t453, t455);
                                        if (gm_unw.kind) {
                                            goto gm_ld63_2;
                                        }
                                    }
                                    goto gm_lb55;
                                }
gm_lb56:;
                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 321, 5);
                            }
gm_lb55:;
                        }
gm_lb54:;
                        uint64_t t457 = gm_l51;
                        uint64_t t458 = (uint64_t)((uint64_t)t457 + (uint64_t)((uint64_t)1ULL));
                        gm_l51 = t458;
                    }
                }
gm_lb52:;
            }
            {
                void * t459 = (void *)((uint8_t *)&F.l3);
                gm_b16_8 t460;
                GM_ST(void *, (uint8_t *)&t460, (void *)(gm_sikpqtja8pqpv));
                GM_ST(uintptr_t, (uint8_t *)&t460 + 8, (uintptr_t)(2));
                gm_b0_1 t461 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t459, t460);
                if (gm_unw.kind) {
                    goto gm_ld63_2;
                }
                gm_b16_8 t462 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                gm_b16_8 t463 = GM_LD(gm_b16_8, ((uint8_t *)&t462));
                gm_b16_8 t464 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
                gm_b16_8 t465 = GM_LD(gm_b16_8, ((uint8_t *)&t464));
                gm_b16_8 t466 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                gm_b16_8 t467 = GM_LD(gm_b16_8, ((uint8_t *)&t466));
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l58 + 0), t463);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l58 + 16), t465);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l58 + 32), t467);
            }
        }
        {
            void * t468 = (void *)((uint8_t *)&F.l41);
            gm_f_deinit_km9l340(t468);
        }
        {
            void * t469 = (void *)((uint8_t *)&F.l31);
            gm_f_deinit_nvuvq05(t469);
        }
        goto gm_ls470;
gm_ld63_2:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t471 = (void *)((uint8_t *)&F.l41);
            gm_f_deinit_km9l340(t471);
            gm_unw = gm_saved;
        }
gm_ld63_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t472 = (void *)((uint8_t *)&F.l31);
            gm_f_deinit_nvuvq05(t472);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls470:;
gm_lb1:;
    }
    {
        gm_tfeab279c16rr t473 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)&gm_l58));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out))[0] = 0;
        GM_ST(gm_tfeab279c16rr, ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 8), t473);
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
__attribute__((aligned(4))) void gm_f_gen_consts_6ibghrc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_gen_consts_6ibghrc F;
    void * gm_l0; /* g */
    uint64_t gm_l5; /* i */
    gm_to3r6jqo24gs1 gm_l6; /* sc */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* gi */
    gm_b16_8 gm_l12; /* t */
    uint64_t gm_l13; /* size */
    uint64_t gm_l14; /* al */
    gm_b16_8 gm_l15; /* link */
    gm_b16_8 gm_l16; /* tls */
    gm_b16_8 gm_l17; /* tls */
    void * gm_l19; /* target */
    void * gm_l20; /* cell */
    uint64_t gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    gm_b16_8 gm_l25; /* sb */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_to3r6jqo24gs1 gm_l29; /* sc */
    uint64_t gm_l30; /* ptr_bytes */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint64_t gm_l36; /* k */
    uint64_t gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    uint64_t gm_l40; /* k */
    uint64_t gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint64_t gm_l44; /* k */
    void * gm_l45; /* ec */
    gm_b16_8 gm_l46; /* <tmp> */
    uint64_t gm_l47; /* <tmp> */
    uint64_t gm_l48; /* k */
    void * gm_l49; /* ec */
    gm_b16_8 gm_l50; /* <tmp> */
    uint64_t gm_l51; /* <tmp> */
    uint64_t gm_l53; /* al */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    gm_tf1bjg81u0glv gm_l57; /* r */
    GM_STACK_CHECK(&F, 5672u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tfeab279c16rr gm_l58;
    gm_thurhjcd6q4tj gm_l59;
    gm_tqgtd5gtgj65s gm_l60;
    gm_t964gsbl2irde gm_l61;
    uint64_t gm_l62;
    gm_tqgtd5gtgj65s gm_l63;
    gm_thurhjcd6q4tj gm_l64;
    gm_tqgtd5gtgj65s gm_l65;
    {
        {
            {
                gm_trqfvmjtt4sij t64;
                gm_f_list_uvfu1k1_sso7d0d((void *)&t64, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l1 = t64;
                gm_trqfvmjtt4sij t65;
                gm_f_list_uvfu1k1_sso7d0d((void *)&t65, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t65;
                gm_trqfvmjtt4sij t66;
                gm_f_list_uvfu1k1_sso7d0d((void *)&t66, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l3 = t66;
                void * t67 = (void *)((uint8_t *)&F.l3);
                gm_b16_8 t68;
                GM_ST(void *, (uint8_t *)&t68, (void *)(gm_s31vj4bjbj0gj));
                GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(35));
                gm_b0_1 t69 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t67, t68);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_trqfvmjtt4sij t70;
                gm_f_list_kpclbhb_sso7d0d((void *)&t70, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l4 = t70;
                gm_l5 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        if (!((uint8_t)1)) {
                            goto gm_lb2;
                        }
                        {
                            {
                                for (;;) {
                                    uint64_t t71 = gm_l5;
                                    void * t72 = gm_l0;
                                    uint64_t t73 = GM_LD(uint64_t, ((((uint8_t *)t72) + 3544) + 8));
                                    uint8_t t74 = (t71 < t73);
                                    if (!t74) {
                                        goto gm_lb5;
                                    }
                                    {
                                        {
                                            void * t75 = gm_l0;
                                            void * t76 = GM_LD(void *, (((uint8_t *)t75) + 3544));
                                            uint64_t t77 = GM_LD(uint64_t, ((((uint8_t *)t75) + 3544) + 8));
                                            uint64_t t78 = gm_l5;
                                            if ((uintptr_t)t78 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t78, t77, gm_srcuro7l7pd15c2, 233, 19);
                                            memmove(((uint8_t *)&gm_l6), (((uint8_t *)t76) + (uintptr_t)t78 * 32), 32);
                                        }
                                        uint64_t t79 = gm_l5;
                                        uint64_t r80; bool o81 = __builtin_add_overflow(t79, ((uint64_t)1ULL), &r80);
                                        if (o81) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 234, 13);
                                        uint64_t t82 = r80;
                                        gm_l5 = t82;
                                        {
                                            void * t83 = (void *)((uint8_t *)&F.l4);
                                            void * t84 = gm_l0;
                                            gm_to3r6jqo24gs1 t85 = GM_LD(gm_to3r6jqo24gs1, ((uint8_t *)&gm_l6));
                                            gm_f_eval_static_cell_vj65jm2_sso7d0d((void *)&gm_l59, (void *)NULL, cx, NULL, t84, &t85);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t86 = (uint8_t)!((((uint8_t *)&gm_l59))[0] != 0);
                                            if (t86) {
                                            } else {
                                                gm_t08olq97rscn3 t87 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l59) + 8));
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 40, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 48, 0);
                                                ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out))[0] = 1;
                                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 8), t87);
                                                goto gm_fdone;
                                            }
                                            gm_b0_1 t88 = gm_f_push_nvjv3ds_sso7d0d((void *)NULL, cx, NULL, t83, &(*(gm_tl8q535sl1cmf *)(((uint8_t *)&gm_l59) + 8)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                    }
gm_lb7:;
                                }
                            }
gm_lb5:;
                            void * t89 = gm_l0;
                            gm_f_drain_leoibma_sso7d0d((void *)&gm_l60, (void *)NULL, cx, NULL, t89);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t90 = (uint8_t)!((((uint8_t *)&gm_l60))[0] != 0);
                            if (t90) {
                            } else {
                                gm_t08olq97rscn3 t91 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l60) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 40, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 48, 0);
                                ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 8), t91);
                                goto gm_fdone;
                            }
                            uint64_t t92 = gm_l5;
                            void * t93 = gm_l0;
                            uint64_t t94 = GM_LD(uint64_t, ((((uint8_t *)t93) + 3544) + 8));
                            uint8_t t95 = ((t92 == t94));
                            if (t95) {
                                goto gm_lb2;
                            }
                        }
gm_lb4:;
                    }
                }
gm_lb2:;
                gm_trqfvmjtt4sij t96;
                gm_f_list_uvfu1k1_sso7d0d((void *)&t96, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l7 = t96;
                void * t97 = gm_l0;
                void * t98 = GM_LD(void *, ((uint8_t *)t97));
                void * t99 = GM_LD(void *, ((uint8_t *)t98));
                gm_b16_8 t100 = GM_LD(gm_b16_8, (((uint8_t *)t99) + 1704));
                gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&t100));
                gm_l8 = t101;
            }
            {
                gm_l9 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t102 = gm_l9;
                        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint8_t t104 = (t102 < t103);
                        if (!t104) {
                            goto gm_lb8;
                        }
                        {
                            {
                                uint64_t t105 = gm_l9;
                                void * t106 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                uint64_t t108 = gm_l9;
                                gm_tq7qjpkmqmc5s t109 = GM_LD(gm_tq7qjpkmqmc5s, (((uint8_t *)t106) + (uintptr_t)t108 * 104));
                                GM_ST(uint64_t, ((uint8_t *)&gm_l61 + 0), t105);
                                GM_ST(gm_tq7qjpkmqmc5s, ((uint8_t *)&gm_l61 + 8), t109);
                            }
                            {
                                {
                                    uint64_t t110 = GM_LD(uint64_t, ((uint8_t *)&gm_l61));
                                    gm_l10 = t110;
                                    {
                                        memmove(((uint8_t *)&F.l11), (((uint8_t *)&gm_l61) + 8), 104);
                                    }
                                    void * t111 = gm_l0;
                                    uint64_t t112 = gm_l10;
                                    gm_b16_8 t113 = gm_f_global_tag_gs7s3p6_sso7d0d((void *)NULL, cx, NULL, t111, t112);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l12 = t113;
                                    void * t114 = gm_l0;
                                    gm_b16_8 t115 = gm_l12;
                                    gm_tnpifv20irnph t116;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t116 + 0), t115);
                                    gm_b16_8 t117 = gm_f_format_0o96lei_sso7d0d((void *)NULL, cx, NULL, t116);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t118 = GM_LD(gm_b16_8, ((uint8_t *)&t117));
                                    GM_ST(gm_b16_8, (((uint8_t *)t114) + 3640), t118);
                                    void * t119 = gm_l0;
                                    void * t120 = (void *)(((uint8_t *)t119) + 8);
                                    gm_t88rcucg1b7uk t121 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l11) + 24));
                                    uint64_t t122 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t120, t121);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l13 = t122;
                                    void * t123 = gm_l0;
                                    void * t124 = (void *)(((uint8_t *)t123) + 8);
                                    gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l11) + 24));
                                    uint64_t t126 = gm_f_align_uu2harl_sso7d0d((void *)NULL, cx, NULL, t124, t125);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t127 = (uint8_t)(((((uint8_t *)&F.l11) + 80))[8] != 0);
                                    if (t127) {
                                        uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 80));
                                        gm_l62 = t128;
                                    } else {
                                        gm_l62 = ((uint64_t)1ULL);
                                    }
                                    uint64_t t129 = gm_l62;
                                    uint64_t t130 = (t126 > t129 ? t126 : t129);
                                    uint64_t t131 = (t130 > ((uint64_t)1ULL) ? t130 : ((uint64_t)1ULL));
                                    gm_l14 = t131;
                                    {
                                        gm_b16_8 t132;
                                        GM_ST(void *, (uint8_t *)&t132, (void *)(gm_scc54gv4a7k04));
                                        GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(5));
                                        gm_th2lqbo77pvsc t133;
                                        GM_ST(uint8_t, (uint8_t *)&t133 + 17, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t133 + 18, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t133 + 20, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t133), t132);
                                        ((uint8_t *)&t133)[16] = 1;
                                        gm_th2lqbo77pvsc t134 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l11) + 56));
                                        uint8_t t135 = (gm_eq0ogca82g1f(((uint8_t *)&t134), ((uint8_t *)&t133)));
                                        if (t135) {
                                            void * t136 = (void *)((uint8_t *)&F.l7);
                                            gm_b16_8 t137 = gm_l12;
                                            gm_tnpifv20irnph t138;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t138 + 0), t137);
                                            gm_b0_1 t139 = gm_f_write_80k6mh9_sso7d0d((void *)NULL, cx, NULL, t136, t138);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb10;
                                        }
                                    }
                                    {
                                        {
                                            uint8_t t140 = (uint8_t)(((((uint8_t *)&F.l11) + 56))[16] != 0);
                                            if (!t140) {
                                                goto gm_lb14;
                                            }
                                            gm_b16_8 t141 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 56));
                                            gm_l15 = t141;
                                            uint8_t t142 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 48));
                                            if (t142) {
                                                gm_b16_8 t143;
                                                GM_ST(void *, (uint8_t *)&t143, (void *)(gm_slpqve1dqssq0));
                                                GM_ST(uintptr_t, (uint8_t *)&t143 + 8, (uintptr_t)(7));
                                                gm_l16 = t143;
                                            } else {
                                                gm_b16_8 t144;
                                                GM_ST(void *, (uint8_t *)&t144, (void *)(gm_sr4qbrk6tlgaa));
                                                GM_ST(uintptr_t, (uint8_t *)&t144 + 8, (uintptr_t)(0));
                                                gm_l16 = t144;
                                            }
                                            void * t145 = (void *)((uint8_t *)&F.l7);
                                            gm_b16_8 t146 = gm_l16;
                                            gm_b16_8 t147 = gm_l12;
                                            gm_b16_8 t148 = gm_l15;
                                            gm_b16_8 t149 = gm_f_c_string_n7h27b3_sso7d0d((void *)NULL, cx, NULL, t148);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_tfeab279c16rr t150;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t150 + 0), t146);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t150 + 16), t147);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t150 + 32), t149);
                                            gm_b0_1 t151 = gm_f_write_e5h23ca_sso7d0d((void *)NULL, cx, NULL, t145, &t150);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb10;
                                        }
gm_lb14:;
                                    }
gm_lb13:;
                                    uint8_t t152 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 48));
                                    if (t152) {
                                        gm_b16_8 t153;
                                        GM_ST(void *, (uint8_t *)&t153, (void *)(gm_slpqve1dqssq0));
                                        GM_ST(uintptr_t, (uint8_t *)&t153 + 8, (uintptr_t)(7));
                                        gm_l17 = t153;
                                    } else {
                                        gm_b16_8 t154;
                                        GM_ST(void *, (uint8_t *)&t154, (void *)(gm_sr4qbrk6tlgaa));
                                        GM_ST(uintptr_t, (uint8_t *)&t154 + 8, (uintptr_t)(0));
                                        gm_l17 = t154;
                                    }
                                    {
                                        void * t155 = (void *)((uint8_t *)&F.l7);
                                        gm_b16_8 t156 = gm_l17;
                                        gm_b16_8 t157 = gm_l12;
                                        uint64_t t158 = gm_l13;
                                        uint64_t t159 = (t158 > ((uint64_t)1ULL) ? t158 : ((uint64_t)1ULL));
                                        uint64_t t160 = gm_l14;
                                        gm_teqsi7sd08g9f t161;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t161 + 0), t156);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t161 + 16), t157);
                                        GM_ST(uint64_t, ((uint8_t *)&t161 + 32), t159);
                                        GM_ST(uint64_t, ((uint8_t *)&t161 + 40), t160);
                                        gm_b0_1 t162 = gm_f_write_lket48d_sso7d0d((void *)NULL, cx, NULL, t155, &t161);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    {
                                        gm_trqfvmjtt4sij t163;
                                        gm_f_list_uvfu1k1_sso7d0d((void *)&t163, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l18 = t163;
                                    }
                                    uint8_t t164 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 48));
                                    if (t164) {
                                        void * t165 = (void *)((uint8_t *)&F.l18);
                                        gm_l19 = t165;
                                    } else {
                                        void * t166 = (void *)((uint8_t *)&F.l3);
                                        gm_l19 = t166;
                                    }
                                    {
                                        {
                                            uint8_t t167 = (uint8_t)(GM_LD(void *, (((uint8_t *)&F.l11) + 96)) != 0);
                                            if (!t167) {
                                                goto gm_lb16;
                                            }
                                            void * t168 = GM_LD(void *, (((uint8_t *)&F.l11) + 96));
                                            gm_l20 = t168;
                                            {
                                                gm_trqfvmjtt4sij t169;
                                                gm_f_list_uvfu1k1_sso7d0d((void *)&t169, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                F.l21 = t169;
                                            }
                                            gm_l23 = ((uint64_t)0ULL);
                                            uint64_t t170 = gm_l13;
                                            gm_l22 = t170;
                                            {
                                                for (;;) {
                                                    uint64_t t171 = gm_l23;
                                                    uint64_t t172 = gm_l22;
                                                    uint8_t t173 = (t171 < t172);
                                                    if (!t173) {
                                                        goto gm_lb17;
                                                    }
                                                    {
                                                        {
                                                            {
                                                                void * t174 = (void *)((uint8_t *)&F.l21);
                                                                gm_b0_1 t175 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t174, ((uint8_t)0ULL));
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                goto gm_lb20;
                                                            }
gm_lb21:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 266, 13);
                                                        }
gm_lb20:;
                                                    }
gm_lb19:;
                                                    uint64_t t176 = gm_l23;
                                                    uint64_t t177 = (uint64_t)((uint64_t)t176 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l23 = t177;
                                                }
                                            }
gm_lb17:;
                                            {
                                                gm_trqfvmjtt4sij t178;
                                                gm_f_list_opmir2c_sso7d0d((void *)&t178, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                F.l24 = t178;
                                            }
                                            {
                                                void * t179 = gm_l0;
                                                void * t180 = gm_l20;
                                                gm_t88rcucg1b7uk t181 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l11) + 24));
                                                gm_b16_8 t182 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                                                void * t183 = (void *)((uint8_t *)&F.l24);
                                                gm_t6evimt84lndq t184 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t180));
                                                gm_f_value_bytes_qm8egmj_sso7d0d((void *)&gm_l63, (void *)NULL, cx, NULL, t179, &t184, t181, t182, ((uint64_t)0ULL), t183);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            uint8_t t185 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                                            if (t185) {
                                            } else {
                                                gm_t08olq97rscn3 t186 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l63) + 8));
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 40, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 48, 0);
                                                ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out))[0] = 1;
                                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 8), t186);
                                                goto gm_fdone;
                                            }
                                            uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&F.l21) + 8));
                                            uint8_t t188 = (t187 > ((uint64_t)0ULL));
                                            if (t188) {
                                                void * t189 = gm_l0;
                                                gm_b16_8 t190 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                                                gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                                                gm_b16_8 t192 = gm_f_static_bytes_u0uvco3_sso7d0d((void *)NULL, cx, NULL, t189, t191);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l25 = t192;
                                                void * t193 = gm_l19;
                                                gm_b16_8 t194 = gm_l12;
                                                gm_b16_8 t195 = gm_l25;
                                                uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)&F.l21) + 8));
                                                gm_tftksr4op114e t197;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t197 + 0), t194);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t197 + 16), t195);
                                                GM_ST(uint64_t, ((uint8_t *)&t197 + 32), t196);
                                                gm_b0_1 t198 = gm_f_write_dhp21l9_sso7d0d((void *)NULL, cx, NULL, t193, &t197);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            gm_b16_8 t199 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                                            gm_l26 = t199;
                                            gm_l27 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t200 = gm_l27;
                                                    uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                    uint8_t t202 = (t200 < t201);
                                                    if (!t202) {
                                                        goto gm_lb22;
                                                    }
                                                    {
                                                        void * t203 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                                        uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                        uint64_t t205 = gm_l27;
                                                        {
                                                            {
                                                                {
                                                                    memmove(((uint8_t *)&F.l28), (((uint8_t *)t203) + (uintptr_t)t205 * 40), 40);
                                                                }
                                                                {
                                                                    void * t206 = gm_l19;
                                                                    gm_b16_8 t207 = GM_LD(gm_b16_8, (((uint8_t *)&F.l28) + 8));
                                                                    uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)&F.l28) + 24));
                                                                    gm_b16_8 t209 = gm_l12;
                                                                    uint64_t t210 = GM_LD(uint64_t, ((uint8_t *)&F.l28));
                                                                    gm_thddbqb6snabm t211;
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t211 + 0), t207);
                                                                    GM_ST(uint64_t, ((uint8_t *)&t211 + 16), t208);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t211 + 24), t209);
                                                                    GM_ST(uint64_t, ((uint8_t *)&t211 + 40), t210);
                                                                    gm_b0_1 t212 = gm_f_write_vlrefbu_sso7d0d((void *)NULL, cx, NULL, t206, &t211);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                goto gm_lb25;
                                                            }
gm_lb26:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 273, 13);
                                                        }
gm_lb25:;
                                                    }
gm_lb24:;
                                                    uint64_t t213 = gm_l27;
                                                    uint64_t t214 = (uint64_t)((uint64_t)t213 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l27 = t214;
                                                }
                                            }
gm_lb22:;
                                            goto gm_lb15;
                                        }
gm_lb16:;
                                    }
gm_lb15:;
                                    uint8_t t215 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 48));
                                    if (t215) {
                                        {
                                            void * t216 = (void *)((uint8_t *)&F.l7);
                                            gm_b16_8 t217 = gm_l12;
                                            gm_b16_8 t218 = gm_l12;
                                            gm_b16_8 t219 = gm_l12;
                                            gm_b16_8 t220 = gm_l12;
                                            gm_b16_8 t221 = gm_l12;
                                            gm_b16_8 t222 = gm_l12;
                                            gm_b16_8 t223 = gm_l12;
                                            gm_th2d9c7aju8hp t224;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 0), t217);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 16), t218);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 32), t219);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 48), t220);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 64), t221);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 80), t222);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t224 + 96), t223);
                                            gm_b0_1 t225 = gm_f_write_qbs7gku_sso7d0d((void *)NULL, cx, NULL, t216, &t224);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        {
                                            void * t226 = gm_l0;
                                            void * t227 = (void *)(((uint8_t *)t226) + 1984);
                                            gm_b16_8 t228 = gm_l12;
                                            gm_b16_8 t229 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                                            gm_t6j6smj7qoctu t230;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t230 + 0), t228);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t230 + 16), t229);
                                            gm_b0_1 t231 = gm_f_write_ufh35j8_sso7d0d((void *)NULL, cx, NULL, t227, &t230);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                    }
                                    goto gm_lb11;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 242, 5);
                            }
gm_lb11:;
                        }
gm_lb10:;
                        uint64_t t232 = gm_l9;
                        uint64_t t233 = (uint64_t)((uint64_t)t232 + (uint64_t)((uint64_t)1ULL));
                        gm_l9 = t233;
                    }
                }
gm_lb8:;
            }
            {
                {
                    for (;;) {
                        uint64_t t234 = gm_l5;
                        void * t235 = gm_l0;
                        uint64_t t236 = GM_LD(uint64_t, ((((uint8_t *)t235) + 3544) + 8));
                        uint8_t t237 = (t234 < t236);
                        if (!t237) {
                            goto gm_lb27;
                        }
                        {
                            {
                                void * t238 = gm_l0;
                                void * t239 = GM_LD(void *, (((uint8_t *)t238) + 3544));
                                uint64_t t240 = GM_LD(uint64_t, ((((uint8_t *)t238) + 3544) + 8));
                                uint64_t t241 = gm_l5;
                                if ((uintptr_t)t241 >= (uintptr_t)(t240)) gm_trap_index((uintptr_t)t241, t240, gm_srcuro7l7pd15c2, 284, 15);
                                memmove(((uint8_t *)&gm_l29), (((uint8_t *)t239) + (uintptr_t)t241 * 32), 32);
                            }
                            uint64_t t242 = gm_l5;
                            uint64_t r243; bool o244 = __builtin_add_overflow(t242, ((uint64_t)1ULL), &r243);
                            if (o244) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 285, 9);
                            uint64_t t245 = r243;
                            gm_l5 = t245;
                            {
                                void * t246 = (void *)((uint8_t *)&F.l4);
                                void * t247 = gm_l0;
                                gm_to3r6jqo24gs1 t248 = GM_LD(gm_to3r6jqo24gs1, ((uint8_t *)&gm_l29));
                                gm_f_eval_static_cell_vj65jm2_sso7d0d((void *)&gm_l64, (void *)NULL, cx, NULL, t247, &t248);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t249 = (uint8_t)!((((uint8_t *)&gm_l64))[0] != 0);
                                if (t249) {
                                } else {
                                    gm_t08olq97rscn3 t250 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l64) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 40, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 48, 0);
                                    ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 8), t250);
                                    goto gm_fdone;
                                }
                                gm_b0_1 t251 = gm_f_push_nvjv3ds_sso7d0d((void *)NULL, cx, NULL, t246, &(*(gm_tl8q535sl1cmf *)(((uint8_t *)&gm_l64) + 8)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
gm_lb29:;
                    }
                }
gm_lb27:;
                void * t252 = gm_l0;
                gm_f_drain_leoibma_sso7d0d((void *)&gm_l65, (void *)NULL, cx, NULL, t252);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t253 = (uint8_t)!((((uint8_t *)&gm_l65))[0] != 0);
                if (t253) {
                } else {
                    gm_t08olq97rscn3 t254 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l65) + 8));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out))[0] = 1;
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 8), t254);
                    goto gm_fdone;
                }
                uint64_t t255 = gm_l5;
                void * t256 = gm_l0;
                uint64_t t257 = GM_LD(uint64_t, ((((uint8_t *)t256) + 3544) + 8));
                uint8_t t258 = (!(t255 == t257));
                if (t258) {
                    gm_tl874t2atnlh3 t259 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                    gm_b16_8 t260;
                    GM_ST(void *, (uint8_t *)&t260, (void *)(gm_s2uimijqjekbd));
                    GM_ST(uintptr_t, (uint8_t *)&t260 + 8, (uintptr_t)(66));
                    gm_t08olq97rscn3 t261;
                    gm_f_unsupported_531q51r_sso7d0d((void *)&t261, (void *)NULL, cx, NULL, t259, t260);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 40, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 48, 0);
                    ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out))[0] = 1;
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 8), t261);
                    goto gm_fdone;
                }
                void * t262 = gm_l0;
                uint64_t t263 = GM_LD(uint64_t, ((((uint8_t *)t262) + 8) + 8));
                gm_l30 = t263;
                gm_t4c7ipjj9s3fp t264;
                gm_f_hash_map_lljdp3h_sso7d0d((void *)&t264, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l31 = t264;
                gm_trqfvmjtt4sij t265;
                gm_f_list_s83jn2q_sso7d0d((void *)&t265, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld63_1;
                }
                F.l32 = t265;
                gm_trqfvmjtt4sij t266;
                gm_f_list_uvfu1k1_sso7d0d((void *)&t266, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld63_1;
                }
                F.l33 = t266;
                gm_l35 = ((uint64_t)0ULL);
                uint64_t t267 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                gm_l34 = t267;
                {
                    for (;;) {
                        uint64_t t268 = gm_l35;
                        uint64_t t269 = gm_l34;
                        uint8_t t270 = (t268 < t269);
                        if (!t270) {
                            goto gm_lb30;
                        }
                        {
                            {
                                {
                                    uint64_t t271 = gm_l35;
                                    gm_l36 = t271;
                                    void * t272 = (void *)((uint8_t *)&F.l31);
                                    void * t273 = GM_LD(void *, ((uint8_t *)&F.l4));
                                    uint64_t t274 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                    uint64_t t275 = gm_l36;
                                    if ((uintptr_t)t275 >= (uintptr_t)(t274)) gm_trap_index((uintptr_t)t275, t274, gm_srcuro7l7pd15c2, 298, 25);
                                    gm_b16_8 t276 = GM_LD(gm_b16_8, (((uint8_t *)t273) + (uintptr_t)t275 * 104));
                                    uint64_t t277 = gm_l36;
                                    gm_b0_1 t278 = gm_f_put_qoojoqv_sso7d0d((void *)NULL, cx, NULL, t272, t276, t277);
                                    if (gm_unw.kind) {
                                        goto gm_ld63_1;
                                    }
                                    void * t279 = (void *)((uint8_t *)&F.l32);
                                    void * t280 = GM_LD(void *, ((uint8_t *)&F.l4));
                                    uint64_t t281 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                    uint64_t t282 = gm_l36;
                                    if ((uintptr_t)t282 >= (uintptr_t)(t281)) gm_trap_index((uintptr_t)t282, t281, gm_srcuro7l7pd15c2, 299, 44);
                                    uint64_t t283 = GM_LD(uint64_t, (((((uint8_t *)t280) + (uintptr_t)t282 * 104) + 24) + 8));
                                    uint64_t t284 = (uint64_t)t283;
                                    void * t285 = GM_LD(void *, ((uint8_t *)&F.l4));
                                    uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                    uint64_t t287 = gm_l36;
                                    if ((uintptr_t)t287 >= (uintptr_t)(t286)) gm_trap_index((uintptr_t)t287, t286, gm_srcuro7l7pd15c2, 299, 69);
                                    gm_b16_8 t288 = GM_LD(gm_b16_8, ((((uint8_t *)t285) + (uintptr_t)t287 * 104) + 64));
                                    uint64_t t289 = gm_l30;
                                    uint8_t t290 = gm_f_relocs_static_ok_hk7ipev(t284, t288, t289);
                                    gm_b0_1 t291 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t279, t290);
                                    if (gm_unw.kind) {
                                        goto gm_ld63_1;
                                    }
                                    void * t292 = (void *)((uint8_t *)&F.l33);
                                    gm_b0_1 t293 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t292, ((uint8_t)0ULL));
                                    if (gm_unw.kind) {
                                        goto gm_ld63_1;
                                    }
                                    goto gm_lb33;
                                }
gm_lb34:;
                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 297, 5);
                            }
gm_lb33:;
                        }
gm_lb32:;
                        uint64_t t294 = gm_l35;
                        uint64_t t295 = (uint64_t)((uint64_t)t294 + (uint64_t)((uint64_t)1ULL));
                        gm_l35 = t295;
                    }
                }
gm_lb30:;
            }
            {
                gm_trqfvmjtt4sij t296;
                gm_f_list_5dhgg4i_sso7d0d((void *)&t296, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld63_1;
                }
                F.l37 = t296;
                gm_l39 = ((uint64_t)0ULL);
                uint64_t t297 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                gm_l38 = t297;
                {
                    for (;;) {
                        uint64_t t298 = gm_l39;
                        uint64_t t299 = gm_l38;
                        uint8_t t300 = (t298 < t299);
                        if (!t300) {
                            goto gm_lb35;
                        }
                        {
                            {
                                {
                                    uint64_t t301 = gm_l39;
                                    gm_l40 = t301;
                                    {
                                        {
                                            void * t302 = GM_LD(void *, ((uint8_t *)&F.l32));
                                            uint64_t t303 = GM_LD(uint64_t, (((uint8_t *)&F.l32) + 8));
                                            uint64_t t304 = gm_l40;
                                            if ((uintptr_t)t304 >= (uintptr_t)(t303)) gm_trap_index((uintptr_t)t304, t303, gm_srcuro7l7pd15c2, 304, 12);
                                            uint8_t t305 = GM_LD(uint8_t, (((uint8_t *)t302) + (uintptr_t)t304 * 1));
                                            if (!t305) {
                                                goto gm_lb41;
                                            }
                                            void * t306 = GM_LD(void *, ((uint8_t *)&F.l33));
                                            uint64_t t307 = GM_LD(uint64_t, (((uint8_t *)&F.l33) + 8));
                                            uint64_t t308 = gm_l40;
                                            if ((uintptr_t)t308 >= (uintptr_t)(t307)) gm_trap_index((uintptr_t)t308, t307, gm_srcuro7l7pd15c2, 304, 28);
                                            uint8_t t309 = GM_LD(uint8_t, (((uint8_t *)t306) + (uintptr_t)t308 * 1));
                                            uint8_t t310 = ((t309 == ((uint8_t)0ULL)));
                                            if (!t310) {
                                                goto gm_lb41;
                                            }
                                            uint64_t t311 = gm_l40;
                                            gm_b16_8 t312 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                                            gm_b16_8 t313 = GM_LD(gm_b16_8, ((uint8_t *)&t312));
                                            void * t314 = (void *)((uint8_t *)&F.l31);
                                            gm_b16_8 t315 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
                                            gm_b16_8 t316 = GM_LD(gm_b16_8, ((uint8_t *)&F.l33));
                                            void * t317 = (void *)((uint8_t *)&F.l37);
                                            gm_b0_1 t318 = gm_f_order_cell_8gskdsr_sso7d0d((void *)NULL, cx, NULL, t311, t313, t314, t315, t316, t317);
                                            if (gm_unw.kind) {
                                                goto gm_ld63_1;
                                            }
                                            goto gm_lb40;
                                        }
gm_lb41:;
                                    }
gm_lb40:;
                                    goto gm_lb38;
                                }
gm_lb39:;
                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 303, 5);
                            }
gm_lb38:;
                        }
gm_lb37:;
                        uint64_t t319 = gm_l39;
                        uint64_t t320 = (uint64_t)((uint64_t)t319 + (uint64_t)((uint64_t)1ULL));
                        gm_l39 = t320;
                    }
                }
gm_lb35:;
                gm_t4c7ipjj9s3fp t321;
                gm_f_hash_map_pmtva9d_sso7d0d((void *)&t321, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld63_1;
                }
                F.l41 = t321;
                gm_l43 = ((uint64_t)0ULL);
                uint64_t t322 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                gm_l42 = t322;
                {
                    for (;;) {
                        uint64_t t323 = gm_l43;
                        uint64_t t324 = gm_l42;
                        uint8_t t325 = (t323 < t324);
                        if (!t325) {
                            goto gm_lb42;
                        }
                        {
                            {
                                {
                                    uint64_t t326 = gm_l43;
                                    gm_l44 = t326;
                                    void * t327 = GM_LD(void *, ((uint8_t *)&F.l4));
                                    uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                    uint64_t t329 = gm_l44;
                                    if ((uintptr_t)t329 >= (uintptr_t)(t328)) gm_trap_index((uintptr_t)t329, t328, gm_srcuro7l7pd15c2, 311, 16);
                                    void * t330 = (void *)(((uint8_t *)t327) + (uintptr_t)t329 * 104);
                                    gm_l45 = t330;
                                    void * t331 = (void *)((uint8_t *)&F.l41);
                                    void * t332 = gm_l45;
                                    gm_b16_8 t333 = GM_LD(gm_b16_8, ((uint8_t *)t332));
                                    void * t334 = GM_LD(void *, ((uint8_t *)&F.l32));
                                    uint64_t t335 = GM_LD(uint64_t, (((uint8_t *)&F.l32) + 8));
                                    uint64_t t336 = gm_l44;
                                    if ((uintptr_t)t336 >= (uintptr_t)(t335)) gm_trap_index((uintptr_t)t336, t335, gm_srcuro7l7pd15c2, 312, 54);
                                    uint8_t t337 = GM_LD(uint8_t, (((uint8_t *)t334) + (uintptr_t)t336 * 1));
                                    uint8_t t338 = (uint8_t)!t337;
                                    void * t339 = gm_l45;
                                    uint64_t t340 = GM_LD(uint64_t, ((((uint8_t *)t339) + 24) + 8));
                                    uint64_t t341 = (uint64_t)t340;
                                    void * t342 = gm_l45;
                                    gm_b16_8 t343 = GM_LD(gm_b16_8, (((uint8_t *)t342) + 64));
                                    gm_b16_8 t344 = GM_LD(gm_b16_8, ((uint8_t *)&t343));
                                    gm_tnq0k0jb30imm t345;
                                    GM_ST(uint8_t, (uint8_t *)&t345 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t345 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t345 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t345 + 0), t338);
                                    GM_ST(uint64_t, ((uint8_t *)&t345 + 8), t341);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t345 + 16), t344);
                                    gm_b0_1 t346 = gm_f_put_os4166r_sso7d0d((void *)NULL, cx, NULL, t331, t333, &t345);
                                    if (gm_unw.kind) {
                                        goto gm_ld63_2;
                                    }
                                    void * t347 = GM_LD(void *, ((uint8_t *)&F.l32));
                                    uint64_t t348 = GM_LD(uint64_t, (((uint8_t *)&F.l32) + 8));
                                    uint64_t t349 = gm_l44;
                                    if ((uintptr_t)t349 >= (uintptr_t)(t348)) gm_trap_index((uintptr_t)t349, t348, gm_srcuro7l7pd15c2, 313, 16);
                                    uint8_t t350 = GM_LD(uint8_t, (((uint8_t *)t347) + (uintptr_t)t349 * 1));
                                    uint8_t t351 = (uint8_t)!t350;
                                    if (t351) {
                                        void * t352 = gm_l0;
                                        void * t353 = (void *)((uint8_t *)&F.l2);
                                        void * t354 = (void *)((uint8_t *)&F.l3);
                                        void * t355 = gm_l45;
                                        gm_b16_8 t356 = GM_LD(gm_b16_8, ((uint8_t *)t355));
                                        void * t357 = gm_l45;
                                        uint64_t t358 = GM_LD(uint64_t, (((uint8_t *)t357) + 16));
                                        void * t359 = gm_l45;
                                        gm_b16_8 t360 = GM_LD(gm_b16_8, (((uint8_t *)t359) + 24));
                                        gm_b16_8 t361 = GM_LD(gm_b16_8, ((uint8_t *)&t360));
                                        void * t362 = gm_l45;
                                        gm_b16_8 t363 = GM_LD(gm_b16_8, (((uint8_t *)t362) + 64));
                                        gm_b16_8 t364 = GM_LD(gm_b16_8, ((uint8_t *)&t363));
                                        gm_b0_1 t365 = gm_f_emit_mut_const_gotpisg_sso7d0d((void *)NULL, cx, NULL, t352, t353, t354, t356, t358, t361, t364);
                                        if (gm_unw.kind) {
                                            goto gm_ld63_2;
                                        }
                                    }
                                    goto gm_lb45;
                                }
gm_lb46:;
                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 310, 5);
                            }
gm_lb45:;
                        }
gm_lb44:;
                        uint64_t t366 = gm_l43;
                        uint64_t t367 = (uint64_t)((uint64_t)t366 + (uint64_t)((uint64_t)1ULL));
                        gm_l43 = t367;
                    }
                }
gm_lb42:;
            }
            {
                gm_b16_8 t368 = GM_LD(gm_b16_8, ((uint8_t *)&F.l37));
                gm_l46 = t368;
                gm_l47 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t369 = gm_l47;
                        uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                        uint8_t t371 = (t369 < t370);
                        if (!t371) {
                            goto gm_lb47;
                        }
                        {
                            void * t372 = GM_LD(void *, ((uint8_t *)&gm_l46));
                            uint64_t t373 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                            uint64_t t374 = gm_l47;
                            {
                                {
                                    uint64_t t375 = GM_LD(uint64_t, (((uint8_t *)t372) + (uintptr_t)t374 * 8));
                                    gm_l48 = t375;
                                    void * t376 = GM_LD(void *, ((uint8_t *)&F.l4));
                                    uint64_t t377 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                    uint64_t t378 = gm_l48;
                                    if ((uintptr_t)t378 >= (uintptr_t)(t377)) gm_trap_index((uintptr_t)t378, t377, gm_srcuro7l7pd15c2, 316, 16);
                                    void * t379 = (void *)(((uint8_t *)t376) + (uintptr_t)t378 * 104);
                                    gm_l49 = t379;
                                    void * t380 = (void *)((uint8_t *)&F.l1);
                                    void * t381 = (void *)((uint8_t *)&F.l2);
                                    void * t382 = gm_l49;
                                    gm_b16_8 t383 = GM_LD(gm_b16_8, ((uint8_t *)t382));
                                    void * t384 = gm_l49;
                                    uint64_t t385 = GM_LD(uint64_t, (((uint8_t *)t384) + 16));
                                    void * t386 = gm_l49;
                                    gm_b16_8 t387 = GM_LD(gm_b16_8, (((uint8_t *)t386) + 24));
                                    gm_b16_8 t388 = GM_LD(gm_b16_8, ((uint8_t *)&t387));
                                    void * t389 = gm_l49;
                                    gm_b16_8 t390 = GM_LD(gm_b16_8, (((uint8_t *)t389) + 64));
                                    gm_b16_8 t391 = GM_LD(gm_b16_8, ((uint8_t *)&t390));
                                    void * t392 = (void *)((uint8_t *)&F.l41);
                                    uint64_t t393 = gm_l30;
                                    gm_b0_1 t394 = gm_f_emit_static_const_9m70d5v_sso7d0d((void *)NULL, cx, NULL, t380, t381, t383, t385, t388, t391, t392, t393);
                                    if (gm_unw.kind) {
                                        goto gm_ld63_2;
                                    }
                                    goto gm_lb50;
                                }
gm_lb51:;
                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 315, 5);
                            }
gm_lb50:;
                        }
gm_lb49:;
                        uint64_t t395 = gm_l47;
                        uint64_t t396 = (uint64_t)((uint64_t)t395 + (uint64_t)((uint64_t)1ULL));
                        gm_l47 = t396;
                    }
                }
gm_lb47:;
                void * t397 = (void *)((uint8_t *)&F.l2);
                gm_b16_8 t398 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                gm_b16_8 t399 = GM_LD(gm_b16_8, ((uint8_t *)&t398));
                gm_b0_1 t400 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t397, t399);
                if (gm_unw.kind) {
                    goto gm_ld63_2;
                }
                void * t401 = gm_l0;
                gm_b16_8 t402 = GM_LD(gm_b16_8, (((uint8_t *)t401) + 2552));
                gm_l50 = t402;
                gm_l51 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t403 = gm_l51;
                        uint64_t t404 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                        uint8_t t405 = (t403 < t404);
                        if (!t405) {
                            goto gm_lb52;
                        }
                        {
                            void * t406 = GM_LD(void *, ((uint8_t *)&gm_l50));
                            uint64_t t407 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                            uint64_t t408 = gm_l51;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l52), (((uint8_t *)t406) + (uintptr_t)t408 * 104), 104);
                                    }
                                    void * t409 = gm_l0;
                                    void * t410 = (void *)(((uint8_t *)t409) + 8);
                                    gm_t88rcucg1b7uk t411 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l52));
                                    uint64_t t412 = gm_f_align_uu2harl_sso7d0d((void *)NULL, cx, NULL, t410, t411);
                                    if (gm_unw.kind) {
                                        goto gm_ld63_2;
                                    }
                                    uint64_t t413 = (t412 > ((uint64_t)1ULL) ? t412 : ((uint64_t)1ULL));
                                    gm_l53 = t413;
                                    {
                                        gm_trqfvmjtt4sij t414;
                                        gm_f_list_opmir2c_sso7d0d((void *)&t414, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_ld63_2;
                                        }
                                        F.l54 = t414;
                                    }
                                    gm_b16_8 t415 = GM_LD(gm_b16_8, (((uint8_t *)&F.l52) + 48));
                                    gm_l55 = t415;
                                    gm_l56 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t416 = gm_l56;
                                            uint64_t t417 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                            uint8_t t418 = (t416 < t417);
                                            if (!t418) {
                                                goto gm_lb57;
                                            }
                                            {
                                                void * t419 = GM_LD(void *, ((uint8_t *)&gm_l55));
                                                uint64_t t420 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                uint64_t t421 = gm_l56;
                                                {
                                                    {
                                                        {
                                                            memmove(((uint8_t *)&gm_l57), (((uint8_t *)t419) + (uintptr_t)t421 * 24), 24);
                                                        }
                                                        {
                                                            void * t422 = (void *)((uint8_t *)&F.l54);
                                                            uint64_t t423 = GM_LD(uint64_t, ((uint8_t *)&gm_l57));
                                                            void * t424 = gm_l0;
                                                            gm_b16_8 t425 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l57) + 8));
                                                            gm_b16_8 t426 = gm_f_static_bytes_u0uvco3_sso7d0d((void *)NULL, cx, NULL, t424, t425);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld63_2;
                                                            }
                                                            gm_tolo0a0gi7j55 t427;
                                                            GM_ST(uint8_t, (uint8_t *)&t427 + 33, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t427 + 34, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t427 + 36, 0);
                                                            GM_ST(uint64_t, ((uint8_t *)&t427 + 0), t423);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t427 + 8), t426);
                                                            GM_ST(uint64_t, ((uint8_t *)&t427 + 24), ((uint64_t)0ULL));
                                                            GM_ST(uint8_t, ((uint8_t *)&t427 + 32), ((uint8_t)1));
                                                            gm_b0_1 t428 = gm_f_push_vgtfcjf_sso7d0d((void *)NULL, cx, NULL, t422, &t427);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld63_2;
                                                            }
                                                        }
                                                        goto gm_lb60;
                                                    }
gm_lb61:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 324, 9);
                                                }
gm_lb60:;
                                            }
gm_lb59:;
                                            uint64_t t429 = gm_l56;
                                            uint64_t t430 = (uint64_t)((uint64_t)t429 + (uint64_t)((uint64_t)1ULL));
                                            gm_l56 = t430;
                                        }
                                    }
gm_lb57:;
                                    uint64_t t431 = GM_LD(uint64_t, ((((uint8_t *)&F.l52) + 8) + 8));
                                    uint64_t t432 = (uint64_t)t431;
                                    gm_b16_8 t433 = GM_LD(gm_b16_8, ((uint8_t *)&F.l54));
                                    uint64_t t434 = gm_l30;
                                    uint8_t t435 = gm_f_relocs_static_ok_hk7ipev(t432, t433, t434);
                                    if (t435) {
                                        void * t436 = (void *)((uint8_t *)&F.l1);
                                        void * t437 = (void *)((uint8_t *)&F.l2);
                                        gm_b16_8 t438 = GM_LD(gm_b16_8, (((uint8_t *)&F.l52) + 88));
                                        uint64_t t439 = gm_l53;
                                        gm_b16_8 t440 = GM_LD(gm_b16_8, (((uint8_t *)&F.l52) + 8));
                                        gm_b16_8 t441 = GM_LD(gm_b16_8, ((uint8_t *)&t440));
                                        gm_b16_8 t442 = GM_LD(gm_b16_8, ((uint8_t *)&F.l54));
                                        gm_b16_8 t443 = GM_LD(gm_b16_8, ((uint8_t *)&t442));
                                        void * t444 = (void *)((uint8_t *)&F.l41);
                                        uint64_t t445 = gm_l30;
                                        gm_b0_1 t446 = gm_f_emit_static_const_9m70d5v_sso7d0d((void *)NULL, cx, NULL, t436, t437, t438, t439, t441, t443, t444, t445);
                                        if (gm_unw.kind) {
                                            goto gm_ld63_2;
                                        }
                                    } else {
                                        void * t447 = gm_l0;
                                        void * t448 = (void *)((uint8_t *)&F.l2);
                                        void * t449 = (void *)((uint8_t *)&F.l3);
                                        gm_b16_8 t450 = GM_LD(gm_b16_8, (((uint8_t *)&F.l52) + 88));
                                        uint64_t t451 = gm_l53;
                                        gm_b16_8 t452 = GM_LD(gm_b16_8, (((uint8_t *)&F.l52) + 8));
                                        gm_b16_8 t453 = GM_LD(gm_b16_8, ((uint8_t *)&t452));
                                        gm_b16_8 t454 = GM_LD(gm_b16_8, ((uint8_t *)&F.l54));
                                        gm_b16_8 t455 = GM_LD(gm_b16_8, ((uint8_t *)&t454));
                                        gm_b0_1 t456 = gm_f_emit_mut_const_gotpisg_sso7d0d((void *)NULL, cx, NULL, t447, t448, t449, t450, t451, t453, t455);
                                        if (gm_unw.kind) {
                                            goto gm_ld63_2;
                                        }
                                    }
                                    goto gm_lb55;
                                }
gm_lb56:;
                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 321, 5);
                            }
gm_lb55:;
                        }
gm_lb54:;
                        uint64_t t457 = gm_l51;
                        uint64_t t458 = (uint64_t)((uint64_t)t457 + (uint64_t)((uint64_t)1ULL));
                        gm_l51 = t458;
                    }
                }
gm_lb52:;
            }
            {
                void * t459 = (void *)((uint8_t *)&F.l3);
                gm_b16_8 t460;
                GM_ST(void *, (uint8_t *)&t460, (void *)(gm_sikpqtja8pqpv));
                GM_ST(uintptr_t, (uint8_t *)&t460 + 8, (uintptr_t)(2));
                gm_b0_1 t461 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t459, t460);
                if (gm_unw.kind) {
                    goto gm_ld63_2;
                }
                gm_b16_8 t462 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
                gm_b16_8 t463 = GM_LD(gm_b16_8, ((uint8_t *)&t462));
                gm_b16_8 t464 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
                gm_b16_8 t465 = GM_LD(gm_b16_8, ((uint8_t *)&t464));
                gm_b16_8 t466 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                gm_b16_8 t467 = GM_LD(gm_b16_8, ((uint8_t *)&t466));
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l58 + 0), t463);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l58 + 16), t465);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l58 + 32), t467);
            }
        }
        {
            void * t468 = (void *)((uint8_t *)&F.l41);
            gm_f_deinit_km9l340(t468);
        }
        {
            void * t469 = (void *)((uint8_t *)&F.l31);
            gm_f_deinit_nvuvq05(t469);
        }
        goto gm_ls470;
gm_ld63_2:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t471 = (void *)((uint8_t *)&F.l41);
            gm_f_deinit_km9l340(t471);
            gm_unw = gm_saved;
        }
gm_ld63_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t472 = (void *)((uint8_t *)&F.l31);
            gm_f_deinit_nvuvq05(t472);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls470:;
gm_lb1:;
    }
    {
        gm_tfeab279c16rr t473 = GM_LD(gm_tfeab279c16rr, ((uint8_t *)&gm_l58));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out))[0] = 0;
        GM_ST(gm_tfeab279c16rr, ((uint8_t *)&(*(gm_tebui0ra1048a *)gm_out) + 8), t473);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_order_cell_8gskdsr(void *env, gm_node *cx, gm_node *inst, uint64_t a0, gm_b16_8 a1, void * a2, gm_b16_8 a3, gm_b16_8 a4, void * a5) {
    struct gm_fr_order_cell_8gskdsr F;
    uint64_t gm_l0; /* k */
    gm_b16_8 gm_l1; /* cells */
    void * gm_l2; /* name_to_idx */
    gm_b16_8 gm_l3; /* eligible */
    gm_b16_8 gm_l4; /* state */
    void * gm_l5; /* order */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l9; /* dep */
    GM_STACK_CHECK(&F, 582u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l10;
    gm_tf5srh4mp4b3i gm_l11;
    void * t11 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint64_t t13 = gm_l0;
    if ((uintptr_t)t13 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t13, t12, gm_srcuro7l7pd15c2, 205, 8);
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t11) + (uintptr_t)t13 * 1));
    uint8_t t15 = (!(t14 == ((uint8_t)0ULL)));
    if (t15) {
        gm_l10 = ((uint8_t)1);
    } else {
        void * t16 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t18 = gm_l0;
        if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srcuro7l7pd15c2, 205, 33);
        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)t18 * 1));
        uint8_t t20 = (uint8_t)!t19;
        gm_l10 = t20;
    }
    uint8_t t21 = gm_l10;
    if (t21) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint64_t t24 = gm_l0;
    if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srcuro7l7pd15c2, 206, 5);
    GM_ST(uint8_t, (((uint8_t *)t22) + (uintptr_t)t24 * 1), ((uint8_t)1ULL));
    void * t25 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t27 = gm_l0;
    if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_srcuro7l7pd15c2, 207, 14);
    gm_b16_8 t28 = GM_LD(gm_b16_8, ((((uint8_t *)t25) + (uintptr_t)t27 * 104) + 64));
    gm_l6 = t28;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t29 = gm_l7;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t31 = (t29 < t30);
            if (!t31) {
                goto gm_lb1;
            }
            {
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t34 = gm_l7;
                {
                    {
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)t32) + (uintptr_t)t34 * 40), 40);
                        {
                            {
                                void * t35 = gm_l2;
                                gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 8));
                                gm_tf5srh4mp4b3i t37 = gm_f_get_espvf96(t35, t36);
                                gm_l11 = t37;
                                uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                                if (!t38) {
                                    goto gm_lb7;
                                }
                                uint64_t t39 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
                                gm_l9 = t39;
                                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t42 = gm_l9;
                                if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srcuro7l7pd15c2, 209, 16);
                                uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)t40) + (uintptr_t)t42 * 1));
                                uint8_t t44 = ((t43 == ((uint8_t)1ULL)));
                                if (t44) {
                                    void * t45 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                    uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                    uint64_t t47 = gm_l0;
                                    if ((uintptr_t)t47 >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)t47, t46, gm_srcuro7l7pd15c2, 210, 17);
                                    GM_ST(uint8_t, (((uint8_t *)t45) + (uintptr_t)t47 * 1), ((uint8_t)0));
                                } else {
                                    {
                                        {
                                            void * t48 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint64_t t50 = gm_l9;
                                            if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_srcuro7l7pd15c2, 211, 23);
                                            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)t48) + (uintptr_t)t50 * 1));
                                            uint8_t t52 = ((t51 == ((uint8_t)0ULL)));
                                            if (!t52) {
                                                goto gm_lb9;
                                            }
                                            void * t53 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                            uint64_t t55 = gm_l9;
                                            if ((uintptr_t)t55 >= (uintptr_t)(t54)) gm_trap_index((uintptr_t)t55, t54, gm_srcuro7l7pd15c2, 211, 43);
                                            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t53) + (uintptr_t)t55 * 1));
                                            if (!t56) {
                                                goto gm_lb9;
                                            }
                                            uint64_t t57 = gm_l9;
                                            gm_b16_8 t58 = gm_l1;
                                            void * t59 = gm_l2;
                                            gm_b16_8 t60 = gm_l3;
                                            gm_b16_8 t61 = gm_l4;
                                            void * t62 = gm_l5;
                                            gm_b0_1 t63 = gm_f_order_cell_8gskdsr((void *)NULL, cx, NULL, t57, t58, t59, t60, t61, t62);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 207, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t64 = gm_l7;
            uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t65;
        }
    }
gm_lb1:;
    void * t66 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint64_t t68 = gm_l0;
    if ((uintptr_t)t68 >= (uintptr_t)(t67)) gm_trap_index((uintptr_t)t68, t67, gm_srcuro7l7pd15c2, 216, 5);
    GM_ST(uint8_t, (((uint8_t *)t66) + (uintptr_t)t68 * 1), ((uint8_t)2ULL));
    void * t69 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t71 = gm_l0;
    if ((uintptr_t)t71 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t71, t70, gm_srcuro7l7pd15c2, 217, 8);
    uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)t69) + (uintptr_t)t71 * 1));
    if (t72) {
        void * t73 = gm_l5;
        uint64_t t74 = gm_l0;
        gm_b0_1 t75 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t73, t74);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_order_cell_8gskdsr_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, gm_b16_8 a1, void * a2, gm_b16_8 a3, gm_b16_8 a4, void * a5) {
    struct gm_fr_order_cell_8gskdsr F;
    uint64_t gm_l0; /* k */
    gm_b16_8 gm_l1; /* cells */
    void * gm_l2; /* name_to_idx */
    gm_b16_8 gm_l3; /* eligible */
    gm_b16_8 gm_l4; /* state */
    void * gm_l5; /* order */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l9; /* dep */
    GM_STACK_CHECK(&F, 582u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l10;
    gm_tf5srh4mp4b3i gm_l11;
    void * t11 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint64_t t13 = gm_l0;
    if ((uintptr_t)t13 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t13, t12, gm_srcuro7l7pd15c2, 205, 8);
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t11) + (uintptr_t)t13 * 1));
    uint8_t t15 = (!(t14 == ((uint8_t)0ULL)));
    if (t15) {
        gm_l10 = ((uint8_t)1);
    } else {
        void * t16 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t18 = gm_l0;
        if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srcuro7l7pd15c2, 205, 33);
        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)t18 * 1));
        uint8_t t20 = (uint8_t)!t19;
        gm_l10 = t20;
    }
    uint8_t t21 = gm_l10;
    if (t21) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint64_t t24 = gm_l0;
    if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srcuro7l7pd15c2, 206, 5);
    GM_ST(uint8_t, (((uint8_t *)t22) + (uintptr_t)t24 * 1), ((uint8_t)1ULL));
    void * t25 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t27 = gm_l0;
    if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_srcuro7l7pd15c2, 207, 14);
    gm_b16_8 t28 = GM_LD(gm_b16_8, ((((uint8_t *)t25) + (uintptr_t)t27 * 104) + 64));
    gm_l6 = t28;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t29 = gm_l7;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t31 = (t29 < t30);
            if (!t31) {
                goto gm_lb1;
            }
            {
                void * t32 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t34 = gm_l7;
                {
                    {
                        memmove(((uint8_t *)&F.l8), (((uint8_t *)t32) + (uintptr_t)t34 * 40), 40);
                        {
                            {
                                void * t35 = gm_l2;
                                gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)&F.l8) + 8));
                                gm_tf5srh4mp4b3i t37 = gm_f_get_espvf96(t35, t36);
                                gm_l11 = t37;
                                uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                                if (!t38) {
                                    goto gm_lb7;
                                }
                                uint64_t t39 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
                                gm_l9 = t39;
                                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t42 = gm_l9;
                                if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srcuro7l7pd15c2, 209, 16);
                                uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)t40) + (uintptr_t)t42 * 1));
                                uint8_t t44 = ((t43 == ((uint8_t)1ULL)));
                                if (t44) {
                                    void * t45 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                    uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                    uint64_t t47 = gm_l0;
                                    if ((uintptr_t)t47 >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)t47, t46, gm_srcuro7l7pd15c2, 210, 17);
                                    GM_ST(uint8_t, (((uint8_t *)t45) + (uintptr_t)t47 * 1), ((uint8_t)0));
                                } else {
                                    {
                                        {
                                            void * t48 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                            uint64_t t50 = gm_l9;
                                            if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_srcuro7l7pd15c2, 211, 23);
                                            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)t48) + (uintptr_t)t50 * 1));
                                            uint8_t t52 = ((t51 == ((uint8_t)0ULL)));
                                            if (!t52) {
                                                goto gm_lb9;
                                            }
                                            void * t53 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                            uint64_t t55 = gm_l9;
                                            if ((uintptr_t)t55 >= (uintptr_t)(t54)) gm_trap_index((uintptr_t)t55, t54, gm_srcuro7l7pd15c2, 211, 43);
                                            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t53) + (uintptr_t)t55 * 1));
                                            if (!t56) {
                                                goto gm_lb9;
                                            }
                                            uint64_t t57 = gm_l9;
                                            gm_b16_8 t58 = gm_l1;
                                            void * t59 = gm_l2;
                                            gm_b16_8 t60 = gm_l3;
                                            gm_b16_8 t61 = gm_l4;
                                            void * t62 = gm_l5;
                                            gm_b0_1 t63 = gm_f_order_cell_8gskdsr_sso7d0d((void *)NULL, cx, NULL, t57, t58, t59, t60, t61, t62);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb8;
                                        }
gm_lb9:;
                                    }
gm_lb8:;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 207, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t64 = gm_l7;
            uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t65;
        }
    }
gm_lb1:;
    void * t66 = GM_LD(void *, ((uint8_t *)&gm_l4));
    uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    uint64_t t68 = gm_l0;
    if ((uintptr_t)t68 >= (uintptr_t)(t67)) gm_trap_index((uintptr_t)t68, t67, gm_srcuro7l7pd15c2, 216, 5);
    GM_ST(uint8_t, (((uint8_t *)t66) + (uintptr_t)t68 * 1), ((uint8_t)2ULL));
    void * t69 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t71 = gm_l0;
    if ((uintptr_t)t71 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t71, t70, gm_srcuro7l7pd15c2, 217, 8);
    uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)t69) + (uintptr_t)t71 * 1));
    if (t72) {
        void * t73 = gm_l5;
        uint64_t t74 = gm_l0;
        gm_b0_1 t75 = gm_f_push_ucgmlo2_sso7d0d((void *)NULL, cx, NULL, t73, t74);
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
__attribute__((aligned(4))) void gm_f_place_reloc_blfij5d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, uint64_t a3) {
    struct gm_fr_place_reloc_blfij5d F;
    void * gm_l0; /* g */
    gm_tkaapcii86udk gm_l1; /* pl */
    gm_t88rcucg1b7uk gm_l2; /* pointee */
    uint64_t gm_l3; /* off */
    gm_t88rcucg1b7uk gm_l4; /* t */
    void * gm_l5; /* a */
    gm_t88rcucg1b7uk gm_l6; /* root */
    uint64_t gm_l7; /* addend */
    gm_t88rcucg1b7uk gm_l8; /* cur */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    uint64_t gm_l12; /* len */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    gm_b16_8 gm_l14; /* elems */
    uint32_t gm_l15; /* id */
    GM_STACK_CHECK(&F, 1255u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tkn42u7na3t81 gm_l17;
    gm_t88rcucg1b7uk gm_l18;
    gm_t88rcucg1b7uk gm_l19;
    gm_tlehlk3mrhb8h gm_l20;
    gm_b16_8 gm_l21;
    gm_b16_8 gm_l22;
    {
        {
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)a1));
            gm_tkn42u7na3t81 t20 = gm_f_cell_type_0jgf3ue(t18, t19);
            gm_l17 = t20;
            uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l17))[4] != 0);
            if (!t21) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l17));
            gm_l4 = t22;
            gm_t88rcucg1b7uk t23 = gm_l4;
            gm_l6 = t23;
            goto gm_lb1;
        }
gm_lb2:;
        uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
        uint8_t t25 = ((t24 == ((uint64_t)0ULL)));
        if (t25) {
            gm_t88rcucg1b7uk t26 = gm_l2;
            gm_l18 = t26;
        } else {
            {
                {
                    uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
                    uint8_t t28 = ((t27 == ((uint64_t)1ULL)));
                    if (!t28) {
                        goto gm_lb4;
                    }
                    void * t29 = GM_LD(void *, ((uint8_t *)a1));
                    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
                    uint8_t t31 = (uint8_t)(t30 == ((uint8_t)3ULL));
                    if (!t31) {
                        goto gm_lb4;
                    }
                    void * t32 = GM_LD(void *, (((uint8_t *)t29) + 16));
                    gm_l5 = t32;
                    void * t33 = gm_l0;
                    void * t34 = GM_LD(void *, ((uint8_t *)t33));
                    void * t35 = GM_LD(void *, ((uint8_t *)t34));
                    void * t36 = (void *)(((uint8_t *)t35) + 8);
                    void * t37 = gm_l5;
                    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t37) + 8));
                    uint64_t t39 = (uint64_t)t38;
                    gm_t88rcucg1b7uk t40 = gm_l2;
                    gm_t88rcucg1b7uk t41 = gm_f_array_th8sdi3((void *)NULL, cx, NULL, t36, t39, t40);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t41;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_tl874t2atnlh3 t42 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                    gm_b16_8 t43;
                    GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sqrl3kgomorsv));
                    GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(38));
                    gm_t08olq97rscn3 t44;
                    gm_f_unsupported_531q51r((void *)&t44, (void *)NULL, cx, NULL, t42, t43);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 40, 0);
                    ((uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out))[0] = 1;
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 8), t44);
                    goto gm_fdone;
                }
                gm_l19 = GM_ZERO(gm_t88rcucg1b7uk);
            }
gm_lb3:;
            gm_t88rcucg1b7uk t45 = gm_l19;
            gm_l18 = t45;
        }
        gm_t88rcucg1b7uk t46 = gm_l18;
        gm_l6 = t46;
    }
gm_lb1:;
    gm_l7 = ((uint64_t)0ULL);
    gm_t88rcucg1b7uk t47 = gm_l6;
    gm_l8 = t47;
    gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_l9 = t48;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t49 = gm_l10;
            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t51 = (t49 < t50);
            if (!t51) {
                goto gm_lb5;
            }
            {
                void * t52 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t54 = gm_l10;
                {
                    {
                        uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)t52) + (uintptr_t)t54 * 8));
                        gm_l11 = t55;
                        void * t56 = gm_l0;
                        void * t57 = (void *)(((uint8_t *)t56) + 8);
                        gm_t88rcucg1b7uk t58 = gm_l8;
                        gm_f_kind_ghvav22((void *)&gm_l20, t57, GM_CONV(gm_csguankko4lmhd, t58));
                        {
                            {
                                uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                uint8_t t60 = (uint8_t)(t59 == ((uint8_t)11ULL));
                                if (!t60) {
                                    goto gm_lb11;
                                }
                                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                gm_l12 = t61;
                                gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l20) + 8) + 8));
                                gm_l13 = t62;
                                uint64_t t63 = gm_l7;
                                uint64_t t64 = gm_l11;
                                void * t65 = gm_l0;
                                void * t66 = (void *)(((uint8_t *)t65) + 8);
                                gm_t88rcucg1b7uk t67 = gm_l13;
                                uint64_t t68 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t66, t67);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t r69; bool o70 = __builtin_mul_overflow(t64, t68, &r69);
                                if (o70) gm_trap("integer overflow in `*`", gm_srcuro7l7pd15c2, 467, 27);
                                uint64_t t71 = r69;
                                uint64_t r72; bool o73 = __builtin_add_overflow(t63, t71, &r72);
                                if (o73) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 467, 17);
                                uint64_t t74 = r72;
                                gm_l7 = t74;
                                uint64_t t75 = gm_l11;
                                uint64_t t76 = gm_l12;
                                uint8_t t77 = (t75 < t76);
                                if (t77) {
                                    gm_t88rcucg1b7uk t78 = gm_l13;
                                    gm_l8 = t78;
                                }
                                goto gm_lb10;
                            }
gm_lb11:;
                            {
                                uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                uint8_t t80 = (uint8_t)(t79 == ((uint8_t)12ULL));
                                if (!t80) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t81 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l20) + 8));
                                gm_l14 = t81;
                                uint64_t t82 = gm_l7;
                                void * t83 = gm_l0;
                                void * t84 = (void *)(((uint8_t *)t83) + 8);
                                gm_t88rcucg1b7uk t85 = gm_l8;
                                gm_b16_8 t86 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t84, t85);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l21 = t86;
                                void * t87 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                uint64_t t89 = gm_l11;
                                uint64_t t90 = (uint64_t)t89;
                                if ((uintptr_t)t90 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t90, t88, gm_srcuro7l7pd15c2, 471, 27);
                                uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)t87) + (uintptr_t)t90 * 8));
                                uint64_t r92; bool o93 = __builtin_add_overflow(t82, t91, &r92);
                                if (o93) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 471, 17);
                                uint64_t t94 = r92;
                                gm_l7 = t94;
                                void * t95 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                uint64_t t97 = gm_l11;
                                uint64_t t98 = (uint64_t)t97;
                                if ((uintptr_t)t98 >= (uintptr_t)(t96)) gm_trap_index((uintptr_t)t98, t96, gm_srcuro7l7pd15c2, 472, 23);
                                gm_t88rcucg1b7uk t99 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t95) + (uintptr_t)t98 * 4));
                                gm_l8 = t99;
                                goto gm_lb10;
                            }
gm_lb12:;
                            {
                                uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                uint8_t t101 = (uint8_t)(t100 == ((uint8_t)17ULL));
                                if (!t101) {
                                    goto gm_lb13;
                                }
                                uint32_t t102 = GM_LD(uint32_t, (((uint8_t *)&gm_l20) + 8));
                                gm_l15 = t102;
                                {
                                    {
                                        void * t103 = gm_l0;
                                        void * t104 = GM_LD(void *, ((uint8_t *)t103));
                                        uint32_t t105 = gm_l15;
                                        void * t106 = gm_f_adt_r1a98jq(t104, t105);
                                        uint8_t t107 = GM_LD(uint8_t, ((((uint8_t *)t106) + 24) + 0));
                                        uint8_t t108 = (uint8_t)(t107 == ((uint8_t)0ULL));
                                        if (!t108) {
                                            goto gm_lb15;
                                        }
                                        memmove(((uint8_t *)&F.l16), ((((uint8_t *)t106) + 24) + 8), 48);
                                        uint64_t t109 = gm_l7;
                                        void * t110 = gm_l0;
                                        void * t111 = (void *)(((uint8_t *)t110) + 8);
                                        gm_t88rcucg1b7uk t112 = gm_l8;
                                        gm_b16_8 t113 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t111, t112);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l22 = t113;
                                        void * t114 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                        uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                        uint64_t t116 = gm_l11;
                                        uint64_t t117 = (uint64_t)t116;
                                        if ((uintptr_t)t117 >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)t117, t115, gm_srcuro7l7pd15c2, 476, 27);
                                        uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)t114) + (uintptr_t)t117 * 8));
                                        uint64_t r119; bool o120 = __builtin_add_overflow(t109, t118, &r119);
                                        if (o120) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 476, 17);
                                        uint64_t t121 = r119;
                                        gm_l7 = t121;
                                        void * t122 = GM_LD(void *, ((uint8_t *)&F.l16));
                                        uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                        uint64_t t124 = gm_l11;
                                        uint64_t t125 = (uint64_t)t124;
                                        if ((uintptr_t)t125 >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)t125, t123, gm_srcuro7l7pd15c2, 477, 23);
                                        gm_t88rcucg1b7uk t126 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t122) + (uintptr_t)t125 * 40) + 16));
                                        gm_l8 = t126;
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    {
                                        gm_tl874t2atnlh3 t127 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                        gm_b16_8 t128;
                                        GM_ST(void *, (uint8_t *)&t128, (void *)(gm_sqrl3kgomorsv));
                                        GM_ST(uintptr_t, (uint8_t *)&t128 + 8, (uintptr_t)(38));
                                        gm_t08olq97rscn3 t129;
                                        gm_f_unsupported_531q51r((void *)&t129, (void *)NULL, cx, NULL, t127, t128);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 40, 0);
                                        ((uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out))[0] = 1;
                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 8), t129);
                                        goto gm_fdone;
                                    }
                                }
gm_lb14:;
                                goto gm_lb10;
                            }
gm_lb13:;
                            {
                                gm_tl874t2atnlh3 t130 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                gm_b16_8 t131;
                                GM_ST(void *, (uint8_t *)&t131, (void *)(gm_sqrl3kgomorsv));
                                GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(38));
                                gm_t08olq97rscn3 t132;
                                gm_f_unsupported_531q51r((void *)&t132, (void *)NULL, cx, NULL, t130, t131);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 40, 0);
                                ((uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 8), t132);
                                goto gm_fdone;
                            }
gm_lb16:;
                            gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 465, 9);
                        }
gm_lb10:;
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 464, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t133 = gm_l10;
            uint64_t t134 = (uint64_t)((uint64_t)t133 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t134;
        }
    }
gm_lb5:;
    {
        uint64_t t135 = gm_l3;
        void * t136 = gm_l0;
        void * t137 = GM_LD(void *, ((uint8_t *)a1));
        gm_t88rcucg1b7uk t138 = gm_l6;
        void * t139 = gm_l0;
        gm_b16_8 t140 = GM_LD(gm_b16_8, (((uint8_t *)t139) + 3640));
        uint64_t t141 = gm_l3;
        gm_t3877pk7lv748 t142;
        GM_ST(gm_b16_8, ((uint8_t *)&t142 + 0), t140);
        GM_ST(uint64_t, ((uint8_t *)&t142 + 16), t141);
        gm_b16_8 t143 = gm_f_format_317bju7((void *)NULL, cx, NULL, &t142);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&t143));
        gm_b16_8 t145 = gm_f_cell_storage_1rtp280((void *)NULL, cx, NULL, t136, t137, t138, t144);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t146 = gm_l7;
        gm_tolo0a0gi7j55 t147;
        GM_ST(uint8_t, (uint8_t *)&t147 + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&t147 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t147 + 36, 0);
        GM_ST(uint64_t, ((uint8_t *)&t147 + 0), t135);
        GM_ST(gm_b16_8, ((uint8_t *)&t147 + 8), t145);
        GM_ST(uint64_t, ((uint8_t *)&t147 + 24), t146);
        GM_ST(uint8_t, ((uint8_t *)&t147 + 32), ((uint8_t)1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out))[0] = 0;
        GM_ST(gm_tolo0a0gi7j55, ((uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 8), t147);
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
__attribute__((aligned(4))) void gm_f_place_reloc_blfij5d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, uint64_t a3) {
    struct gm_fr_place_reloc_blfij5d F;
    void * gm_l0; /* g */
    gm_tkaapcii86udk gm_l1; /* pl */
    gm_t88rcucg1b7uk gm_l2; /* pointee */
    uint64_t gm_l3; /* off */
    gm_t88rcucg1b7uk gm_l4; /* t */
    void * gm_l5; /* a */
    gm_t88rcucg1b7uk gm_l6; /* root */
    uint64_t gm_l7; /* addend */
    gm_t88rcucg1b7uk gm_l8; /* cur */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* i */
    uint64_t gm_l12; /* len */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    gm_b16_8 gm_l14; /* elems */
    uint32_t gm_l15; /* id */
    GM_STACK_CHECK(&F, 1255u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tkn42u7na3t81 gm_l17;
    gm_t88rcucg1b7uk gm_l18;
    gm_t88rcucg1b7uk gm_l19;
    gm_tlehlk3mrhb8h gm_l20;
    gm_b16_8 gm_l21;
    gm_b16_8 gm_l22;
    {
        {
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, ((uint8_t *)a1));
            gm_tkn42u7na3t81 t20 = gm_f_cell_type_0jgf3ue(t18, t19);
            gm_l17 = t20;
            uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l17))[4] != 0);
            if (!t21) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t22 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l17));
            gm_l4 = t22;
            gm_t88rcucg1b7uk t23 = gm_l4;
            gm_l6 = t23;
            goto gm_lb1;
        }
gm_lb2:;
        uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
        uint8_t t25 = ((t24 == ((uint64_t)0ULL)));
        if (t25) {
            gm_t88rcucg1b7uk t26 = gm_l2;
            gm_l18 = t26;
        } else {
            {
                {
                    uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)a1) + 8) + 8));
                    uint8_t t28 = ((t27 == ((uint64_t)1ULL)));
                    if (!t28) {
                        goto gm_lb4;
                    }
                    void * t29 = GM_LD(void *, ((uint8_t *)a1));
                    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
                    uint8_t t31 = (uint8_t)(t30 == ((uint8_t)3ULL));
                    if (!t31) {
                        goto gm_lb4;
                    }
                    void * t32 = GM_LD(void *, (((uint8_t *)t29) + 16));
                    gm_l5 = t32;
                    void * t33 = gm_l0;
                    void * t34 = GM_LD(void *, ((uint8_t *)t33));
                    void * t35 = GM_LD(void *, ((uint8_t *)t34));
                    void * t36 = (void *)(((uint8_t *)t35) + 8);
                    void * t37 = gm_l5;
                    uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t37) + 8));
                    uint64_t t39 = (uint64_t)t38;
                    gm_t88rcucg1b7uk t40 = gm_l2;
                    gm_t88rcucg1b7uk t41 = gm_f_array_th8sdi3_sso7d0d((void *)NULL, cx, NULL, t36, t39, t40);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l19 = t41;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_tl874t2atnlh3 t42 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                    gm_b16_8 t43;
                    GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sqrl3kgomorsv));
                    GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(38));
                    gm_t08olq97rscn3 t44;
                    gm_f_unsupported_531q51r_sso7d0d((void *)&t44, (void *)NULL, cx, NULL, t42, t43);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 40, 0);
                    ((uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out))[0] = 1;
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 8), t44);
                    goto gm_fdone;
                }
                gm_l19 = GM_ZERO(gm_t88rcucg1b7uk);
            }
gm_lb3:;
            gm_t88rcucg1b7uk t45 = gm_l19;
            gm_l18 = t45;
        }
        gm_t88rcucg1b7uk t46 = gm_l18;
        gm_l6 = t46;
    }
gm_lb1:;
    gm_l7 = ((uint64_t)0ULL);
    gm_t88rcucg1b7uk t47 = gm_l6;
    gm_l8 = t47;
    gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_l9 = t48;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t49 = gm_l10;
            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t51 = (t49 < t50);
            if (!t51) {
                goto gm_lb5;
            }
            {
                void * t52 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t54 = gm_l10;
                {
                    {
                        uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)t52) + (uintptr_t)t54 * 8));
                        gm_l11 = t55;
                        void * t56 = gm_l0;
                        void * t57 = (void *)(((uint8_t *)t56) + 8);
                        gm_t88rcucg1b7uk t58 = gm_l8;
                        gm_f_kind_ghvav22((void *)&gm_l20, t57, GM_CONV(gm_csguankko4lmhd, t58));
                        {
                            {
                                uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                uint8_t t60 = (uint8_t)(t59 == ((uint8_t)11ULL));
                                if (!t60) {
                                    goto gm_lb11;
                                }
                                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                gm_l12 = t61;
                                gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l20) + 8) + 8));
                                gm_l13 = t62;
                                uint64_t t63 = gm_l7;
                                uint64_t t64 = gm_l11;
                                void * t65 = gm_l0;
                                void * t66 = (void *)(((uint8_t *)t65) + 8);
                                gm_t88rcucg1b7uk t67 = gm_l13;
                                uint64_t t68 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t66, t67);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t r69; bool o70 = __builtin_mul_overflow(t64, t68, &r69);
                                if (o70) gm_trap("integer overflow in `*`", gm_srcuro7l7pd15c2, 467, 27);
                                uint64_t t71 = r69;
                                uint64_t r72; bool o73 = __builtin_add_overflow(t63, t71, &r72);
                                if (o73) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 467, 17);
                                uint64_t t74 = r72;
                                gm_l7 = t74;
                                uint64_t t75 = gm_l11;
                                uint64_t t76 = gm_l12;
                                uint8_t t77 = (t75 < t76);
                                if (t77) {
                                    gm_t88rcucg1b7uk t78 = gm_l13;
                                    gm_l8 = t78;
                                }
                                goto gm_lb10;
                            }
gm_lb11:;
                            {
                                uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                uint8_t t80 = (uint8_t)(t79 == ((uint8_t)12ULL));
                                if (!t80) {
                                    goto gm_lb12;
                                }
                                gm_b16_8 t81 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l20) + 8));
                                gm_l14 = t81;
                                uint64_t t82 = gm_l7;
                                void * t83 = gm_l0;
                                void * t84 = (void *)(((uint8_t *)t83) + 8);
                                gm_t88rcucg1b7uk t85 = gm_l8;
                                gm_b16_8 t86 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t84, t85);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l21 = t86;
                                void * t87 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                uint64_t t89 = gm_l11;
                                uint64_t t90 = (uint64_t)t89;
                                if ((uintptr_t)t90 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t90, t88, gm_srcuro7l7pd15c2, 471, 27);
                                uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)t87) + (uintptr_t)t90 * 8));
                                uint64_t r92; bool o93 = __builtin_add_overflow(t82, t91, &r92);
                                if (o93) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 471, 17);
                                uint64_t t94 = r92;
                                gm_l7 = t94;
                                void * t95 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                uint64_t t97 = gm_l11;
                                uint64_t t98 = (uint64_t)t97;
                                if ((uintptr_t)t98 >= (uintptr_t)(t96)) gm_trap_index((uintptr_t)t98, t96, gm_srcuro7l7pd15c2, 472, 23);
                                gm_t88rcucg1b7uk t99 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t95) + (uintptr_t)t98 * 4));
                                gm_l8 = t99;
                                goto gm_lb10;
                            }
gm_lb12:;
                            {
                                uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 0));
                                uint8_t t101 = (uint8_t)(t100 == ((uint8_t)17ULL));
                                if (!t101) {
                                    goto gm_lb13;
                                }
                                uint32_t t102 = GM_LD(uint32_t, (((uint8_t *)&gm_l20) + 8));
                                gm_l15 = t102;
                                {
                                    {
                                        void * t103 = gm_l0;
                                        void * t104 = GM_LD(void *, ((uint8_t *)t103));
                                        uint32_t t105 = gm_l15;
                                        void * t106 = gm_f_adt_r1a98jq(t104, t105);
                                        uint8_t t107 = GM_LD(uint8_t, ((((uint8_t *)t106) + 24) + 0));
                                        uint8_t t108 = (uint8_t)(t107 == ((uint8_t)0ULL));
                                        if (!t108) {
                                            goto gm_lb15;
                                        }
                                        memmove(((uint8_t *)&F.l16), ((((uint8_t *)t106) + 24) + 8), 48);
                                        uint64_t t109 = gm_l7;
                                        void * t110 = gm_l0;
                                        void * t111 = (void *)(((uint8_t *)t110) + 8);
                                        gm_t88rcucg1b7uk t112 = gm_l8;
                                        gm_b16_8 t113 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t111, t112);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l22 = t113;
                                        void * t114 = GM_LD(void *, ((uint8_t *)&gm_l22));
                                        uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                        uint64_t t116 = gm_l11;
                                        uint64_t t117 = (uint64_t)t116;
                                        if ((uintptr_t)t117 >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)t117, t115, gm_srcuro7l7pd15c2, 476, 27);
                                        uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)t114) + (uintptr_t)t117 * 8));
                                        uint64_t r119; bool o120 = __builtin_add_overflow(t109, t118, &r119);
                                        if (o120) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 476, 17);
                                        uint64_t t121 = r119;
                                        gm_l7 = t121;
                                        void * t122 = GM_LD(void *, ((uint8_t *)&F.l16));
                                        uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                        uint64_t t124 = gm_l11;
                                        uint64_t t125 = (uint64_t)t124;
                                        if ((uintptr_t)t125 >= (uintptr_t)(t123)) gm_trap_index((uintptr_t)t125, t123, gm_srcuro7l7pd15c2, 477, 23);
                                        gm_t88rcucg1b7uk t126 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t122) + (uintptr_t)t125 * 40) + 16));
                                        gm_l8 = t126;
                                        goto gm_lb14;
                                    }
gm_lb15:;
                                    {
                                        gm_tl874t2atnlh3 t127 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                        gm_b16_8 t128;
                                        GM_ST(void *, (uint8_t *)&t128, (void *)(gm_sqrl3kgomorsv));
                                        GM_ST(uintptr_t, (uint8_t *)&t128 + 8, (uintptr_t)(38));
                                        gm_t08olq97rscn3 t129;
                                        gm_f_unsupported_531q51r_sso7d0d((void *)&t129, (void *)NULL, cx, NULL, t127, t128);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 40, 0);
                                        ((uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out))[0] = 1;
                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 8), t129);
                                        goto gm_fdone;
                                    }
                                }
gm_lb14:;
                                goto gm_lb10;
                            }
gm_lb13:;
                            {
                                gm_tl874t2atnlh3 t130 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                gm_b16_8 t131;
                                GM_ST(void *, (uint8_t *)&t131, (void *)(gm_sqrl3kgomorsv));
                                GM_ST(uintptr_t, (uint8_t *)&t131 + 8, (uintptr_t)(38));
                                gm_t08olq97rscn3 t132;
                                gm_f_unsupported_531q51r_sso7d0d((void *)&t132, (void *)NULL, cx, NULL, t130, t131);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 40, 0);
                                ((uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 8), t132);
                                goto gm_fdone;
                            }
gm_lb16:;
                            gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 465, 9);
                        }
gm_lb10:;
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 464, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t133 = gm_l10;
            uint64_t t134 = (uint64_t)((uint64_t)t133 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t134;
        }
    }
gm_lb5:;
    {
        uint64_t t135 = gm_l3;
        void * t136 = gm_l0;
        void * t137 = GM_LD(void *, ((uint8_t *)a1));
        gm_t88rcucg1b7uk t138 = gm_l6;
        void * t139 = gm_l0;
        gm_b16_8 t140 = GM_LD(gm_b16_8, (((uint8_t *)t139) + 3640));
        uint64_t t141 = gm_l3;
        gm_t3877pk7lv748 t142;
        GM_ST(gm_b16_8, ((uint8_t *)&t142 + 0), t140);
        GM_ST(uint64_t, ((uint8_t *)&t142 + 16), t141);
        gm_b16_8 t143 = gm_f_format_317bju7_sso7d0d((void *)NULL, cx, NULL, &t142);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&t143));
        gm_b16_8 t145 = gm_f_cell_storage_1rtp280_sso7d0d((void *)NULL, cx, NULL, t136, t137, t138, t144);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t146 = gm_l7;
        gm_tolo0a0gi7j55 t147;
        GM_ST(uint8_t, (uint8_t *)&t147 + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&t147 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t147 + 36, 0);
        GM_ST(uint64_t, ((uint8_t *)&t147 + 0), t135);
        GM_ST(gm_b16_8, ((uint8_t *)&t147 + 8), t145);
        GM_ST(uint64_t, ((uint8_t *)&t147 + 24), t146);
        GM_ST(uint8_t, ((uint8_t *)&t147 + 32), ((uint8_t)1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out))[0] = 0;
        GM_ST(gm_tolo0a0gi7j55, ((uint8_t *)&(*(gm_t6gmaa61uhmt2 *)gm_out) + 8), t147);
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
__attribute__((aligned(4))) gm_b16_8 gm_f_reloc_const_expr_n0npv0j(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint64_t a2) {
    struct gm_fr_reloc_const_expr_n0npv0j F;
    void * gm_l1; /* layouts */
    uint64_t gm_l2; /* ptr_bytes */
    uint64_t gm_l3; /* n */
    gm_tnq0k0jb30imm gm_l4; /* lay */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    GM_STACK_CHECK(&F, 1276u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tk185lmqcc3fc gm_l9;
    uint8_t gm_l10;
    gm_trqfvmjtt4sij gm_l11;
    gm_t4d3fc8larde9 gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)a0) + 24));
    uint8_t t20 = ((t19 == ((uint64_t)0ULL)));
    if (t20) {
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
        gm_tnpifv20irnph t22;
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t21);
        gm_b16_8 t23 = gm_f_format_ucmo647((void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
        F.ret = t24;
        goto gm_fret;
    }
    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)a0) + 24));
    gm_l3 = t25;
    {
        {
            {
                void * t26 = gm_l1;
                gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
                gm_f_get_pj05jgr((void *)&gm_l9, t26, t27);
            }
            uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l9))[32] != 0);
            if (!t28) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l9), 32);
            }
            uint64_t t29 = gm_l3;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t31 = (t29 <= t30);
            if (!t31) {
                goto gm_lb2;
            }
            uint8_t t32 = GM_LD(uint8_t, ((uint8_t *)&gm_l4));
            if (t32) {
                gm_l10 = ((uint8_t)1);
            } else {
                uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)&gm_l4) + 16) + 8));
                uint8_t t34 = ((t33 == ((uint64_t)0ULL)));
                gm_l10 = t34;
            }
            uint8_t t35 = gm_l10;
            if (t35) {
                gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
                uint64_t t37 = gm_l3;
                gm_t3877pk7lv748 t38;
                GM_ST(gm_b16_8, ((uint8_t *)&t38 + 0), t36);
                GM_ST(uint64_t, ((uint8_t *)&t38 + 16), t37);
                gm_b16_8 t39 = gm_f_format_iud76sn((void *)NULL, cx, NULL, &t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
                F.ret = t40;
                goto gm_fret;
            }
            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)&gm_l4) + 16) + 8));
            uint64_t t43 = (uint64_t)t42;
            uint64_t t44 = gm_l2;
            uint64_t r45; bool o46 = __builtin_mul_overflow(t43, t44, &r45);
            if (o46) gm_trap("integer overflow in `*`", gm_srcuro7l7pd15c2, 136, 23);
            uint64_t t47 = r45;
            uint8_t t48 = ((t41 == t47));
            if (t48) {
                uint64_t t49 = gm_l3;
                uint64_t t50 = gm_l2;
                if (t50 == 0) gm_trap("division by zero", gm_srcuro7l7pd15c2, 137, 16);
                uint64_t t51 = (uint64_t)(t49 % t50);
                uint8_t t52 = ((t51 == ((uint64_t)0ULL)));
                if (t52) {
                    gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
                    uint64_t t54 = gm_l3;
                    uint64_t t55 = gm_l2;
                    if (t55 == 0) gm_trap("division by zero", gm_srcuro7l7pd15c2, 137, 90);
                    uint64_t t56 = (uint64_t)(t54 / t55);
                    gm_t3877pk7lv748 t57;
                    GM_ST(gm_b16_8, ((uint8_t *)&t57 + 0), t53);
                    GM_ST(uint64_t, ((uint8_t *)&t57 + 16), t56);
                    gm_b16_8 t58 = gm_f_format_iud76sn((void *)NULL, cx, NULL, &t57);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
                    F.ret = t59;
                    goto gm_fret;
                }
            } else {
                uint64_t t60 = gm_l3;
                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t62 = ((t60 == t61));
                if (t62) {
                    gm_b16_8 t63 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
                    gm_tnpifv20irnph t64;
                    GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t63);
                    gm_b16_8 t65 = gm_f_format_ls4vqjl((void *)NULL, cx, NULL, t64);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
                    F.ret = t66;
                    goto gm_fret;
                } else {
                    uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    gm_b16_8 t68 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 16));
                    uint64_t t69 = gm_l2;
                    gm_f_c_fields_f08m9d6((void *)&gm_l11, (void *)NULL, cx, NULL, t67, t68, t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
                    gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
                    gm_l5 = t71;
                    gm_l6 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t72 = gm_l6;
                            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint8_t t74 = (t72 < t73);
                            if (!t74) {
                                goto gm_lb3;
                            }
                            {
                                {
                                    uint64_t t75 = gm_l6;
                                    void * t76 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint64_t t78 = gm_l6;
                                    gm_t44l029marmgu t79 = GM_LD(gm_t44l029marmgu, (((uint8_t *)t76) + (uintptr_t)t78 * 64));
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l12 + 0), t75);
                                    GM_ST(gm_t44l029marmgu, ((uint8_t *)&gm_l12 + 8), t79);
                                }
                                {
                                    {
                                        uint64_t t80 = GM_LD(uint64_t, ((uint8_t *)&gm_l12));
                                        gm_l7 = t80;
                                        memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l12) + 8), 64);
                                        {
                                            {
                                                {
                                                    {
                                                        uint8_t t81 = (uint8_t)(((((uint8_t *)&F.l8) + 16))[40] != 0);
                                                        if (t81) {
                                                            goto gm_lb11;
                                                        }
                                                        gm_l13 = ((uint8_t)0);
                                                        goto gm_lb10;
                                                    }
gm_lb11:;
                                                    {
                                                        gm_l13 = ((uint8_t)1);
                                                        goto gm_lb10;
                                                    }
gm_lb12:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 142, 20);
                                                }
gm_lb10:;
                                                uint8_t t82 = gm_l13;
                                                if (!t82) {
                                                    goto gm_lb9;
                                                }
                                                uint64_t t83 = gm_l3;
                                                uint64_t t84 = GM_LD(uint64_t, ((uint8_t *)&F.l8));
                                                uint8_t t85 = ((t83 == t84));
                                                if (!t85) {
                                                    goto gm_lb9;
                                                }
                                                gm_b16_8 t86 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
                                                uint64_t t87 = gm_l7;
                                                gm_t3877pk7lv748 t88;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t86);
                                                GM_ST(uint64_t, ((uint8_t *)&t88 + 16), t87);
                                                gm_b16_8 t89 = gm_f_format_lssl9in((void *)NULL, cx, NULL, &t88);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
                                                F.ret = t90;
                                                goto gm_fret;
                                            }
gm_lb9:;
                                        }
gm_lb8:;
                                        {
                                            {
                                                {
                                                    {
                                                        uint8_t t91 = (uint8_t)(((((uint8_t *)&F.l8) + 16))[40] != 0);
                                                        if (t91) {
                                                            goto gm_lb16;
                                                        }
                                                        gm_l14 = ((uint8_t)1);
                                                        goto gm_lb15;
                                                    }
gm_lb16:;
                                                    {
                                                        gm_l14 = ((uint8_t)0);
                                                        goto gm_lb15;
                                                    }
gm_lb17:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 143, 20);
                                                }
gm_lb15:;
                                                uint8_t t92 = gm_l14;
                                                if (!t92) {
                                                    goto gm_lb14;
                                                }
                                                uint64_t t93 = gm_l3;
                                                uint64_t t94 = GM_LD(uint64_t, ((uint8_t *)&F.l8));
                                                uint8_t t95 = (t93 >= t94);
                                                if (!t95) {
                                                    goto gm_lb14;
                                                }
                                                uint64_t t96 = gm_l3;
                                                uint64_t t97 = GM_LD(uint64_t, ((uint8_t *)&F.l8));
                                                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
                                                uint64_t r99; bool o100 = __builtin_add_overflow(t97, t98, &r99);
                                                if (o100) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 143, 61);
                                                uint64_t t101 = r99;
                                                uint8_t t102 = (t96 < t101);
                                                if (!t102) {
                                                    goto gm_lb14;
                                                }
                                                gm_b16_8 t103 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
                                                uint64_t t104 = gm_l7;
                                                uint64_t t105 = gm_l3;
                                                uint64_t t106 = GM_LD(uint64_t, ((uint8_t *)&F.l8));
                                                uint64_t x109 = t105;
                                                uint64_t r107 = (uint64_t)(x109 - t106); bool o108 = r107 > x109;
                                                if (o108) gm_trap("integer overflow in `-`", gm_srcuro7l7pd15c2, 143, 142);
                                                uint64_t t110 = r107;
                                                gm_tgbgti82mf879 t111;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t111 + 0), t103);
                                                GM_ST(uint64_t, ((uint8_t *)&t111 + 16), t104);
                                                GM_ST(uint64_t, ((uint8_t *)&t111 + 24), t110);
                                                gm_b16_8 t112 = gm_f_format_vcn0135((void *)NULL, cx, NULL, &t111);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&t112));
                                                F.ret = t113;
                                                goto gm_fret;
                                            }
gm_lb14:;
                                        }
gm_lb13:;
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 141, 13);
                                }
gm_lb6:;
                            }
gm_lb5:;
                            uint64_t t114 = gm_l6;
                            uint64_t t115 = (uint64_t)((uint64_t)t114 + (uint64_t)((uint64_t)1ULL));
                            gm_l6 = t115;
                        }
                    }
gm_lb3:;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t116 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
    uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)a0) + 24));
    gm_t3877pk7lv748 t118;
    GM_ST(gm_b16_8, ((uint8_t *)&t118 + 0), t116);
    GM_ST(uint64_t, ((uint8_t *)&t118 + 16), t117);
    gm_b16_8 t119 = gm_f_format_r5l0fd3((void *)NULL, cx, NULL, &t118);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&t119));
    F.ret = t120;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_reloc_const_expr_n0npv0j_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint64_t a2) {
    struct gm_fr_reloc_const_expr_n0npv0j F;
    void * gm_l1; /* layouts */
    uint64_t gm_l2; /* ptr_bytes */
    uint64_t gm_l3; /* n */
    gm_tnq0k0jb30imm gm_l4; /* lay */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    GM_STACK_CHECK(&F, 1276u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tk185lmqcc3fc gm_l9;
    uint8_t gm_l10;
    gm_trqfvmjtt4sij gm_l11;
    gm_t4d3fc8larde9 gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)a0) + 24));
    uint8_t t20 = ((t19 == ((uint64_t)0ULL)));
    if (t20) {
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
        gm_tnpifv20irnph t22;
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 0), t21);
        gm_b16_8 t23 = gm_f_format_ucmo647_sso7d0d((void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
        F.ret = t24;
        goto gm_fret;
    }
    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)a0) + 24));
    gm_l3 = t25;
    {
        {
            {
                void * t26 = gm_l1;
                gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
                gm_f_get_pj05jgr((void *)&gm_l9, t26, t27);
            }
            uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l9))[32] != 0);
            if (!t28) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l4), ((uint8_t *)&gm_l9), 32);
            }
            uint64_t t29 = gm_l3;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t31 = (t29 <= t30);
            if (!t31) {
                goto gm_lb2;
            }
            uint8_t t32 = GM_LD(uint8_t, ((uint8_t *)&gm_l4));
            if (t32) {
                gm_l10 = ((uint8_t)1);
            } else {
                uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)&gm_l4) + 16) + 8));
                uint8_t t34 = ((t33 == ((uint64_t)0ULL)));
                gm_l10 = t34;
            }
            uint8_t t35 = gm_l10;
            if (t35) {
                gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
                uint64_t t37 = gm_l3;
                gm_t3877pk7lv748 t38;
                GM_ST(gm_b16_8, ((uint8_t *)&t38 + 0), t36);
                GM_ST(uint64_t, ((uint8_t *)&t38 + 16), t37);
                gm_b16_8 t39 = gm_f_format_iud76sn_sso7d0d((void *)NULL, cx, NULL, &t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
                F.ret = t40;
                goto gm_fret;
            }
            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint64_t t42 = GM_LD(uint64_t, ((((uint8_t *)&gm_l4) + 16) + 8));
            uint64_t t43 = (uint64_t)t42;
            uint64_t t44 = gm_l2;
            uint64_t r45; bool o46 = __builtin_mul_overflow(t43, t44, &r45);
            if (o46) gm_trap("integer overflow in `*`", gm_srcuro7l7pd15c2, 136, 23);
            uint64_t t47 = r45;
            uint8_t t48 = ((t41 == t47));
            if (t48) {
                uint64_t t49 = gm_l3;
                uint64_t t50 = gm_l2;
                if (t50 == 0) gm_trap("division by zero", gm_srcuro7l7pd15c2, 137, 16);
                uint64_t t51 = (uint64_t)(t49 % t50);
                uint8_t t52 = ((t51 == ((uint64_t)0ULL)));
                if (t52) {
                    gm_b16_8 t53 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
                    uint64_t t54 = gm_l3;
                    uint64_t t55 = gm_l2;
                    if (t55 == 0) gm_trap("division by zero", gm_srcuro7l7pd15c2, 137, 90);
                    uint64_t t56 = (uint64_t)(t54 / t55);
                    gm_t3877pk7lv748 t57;
                    GM_ST(gm_b16_8, ((uint8_t *)&t57 + 0), t53);
                    GM_ST(uint64_t, ((uint8_t *)&t57 + 16), t56);
                    gm_b16_8 t58 = gm_f_format_iud76sn_sso7d0d((void *)NULL, cx, NULL, &t57);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&t58));
                    F.ret = t59;
                    goto gm_fret;
                }
            } else {
                uint64_t t60 = gm_l3;
                uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t62 = ((t60 == t61));
                if (t62) {
                    gm_b16_8 t63 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
                    gm_tnpifv20irnph t64;
                    GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t63);
                    gm_b16_8 t65 = gm_f_format_ls4vqjl_sso7d0d((void *)NULL, cx, NULL, t64);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
                    F.ret = t66;
                    goto gm_fret;
                } else {
                    uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    gm_b16_8 t68 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 16));
                    uint64_t t69 = gm_l2;
                    gm_f_c_fields_f08m9d6_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t67, t68, t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l11));
                    gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&t70));
                    gm_l5 = t71;
                    gm_l6 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t72 = gm_l6;
                            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint8_t t74 = (t72 < t73);
                            if (!t74) {
                                goto gm_lb3;
                            }
                            {
                                {
                                    uint64_t t75 = gm_l6;
                                    void * t76 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                    uint64_t t78 = gm_l6;
                                    gm_t44l029marmgu t79 = GM_LD(gm_t44l029marmgu, (((uint8_t *)t76) + (uintptr_t)t78 * 64));
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l12 + 0), t75);
                                    GM_ST(gm_t44l029marmgu, ((uint8_t *)&gm_l12 + 8), t79);
                                }
                                {
                                    {
                                        uint64_t t80 = GM_LD(uint64_t, ((uint8_t *)&gm_l12));
                                        gm_l7 = t80;
                                        memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l12) + 8), 64);
                                        {
                                            {
                                                {
                                                    {
                                                        uint8_t t81 = (uint8_t)(((((uint8_t *)&F.l8) + 16))[40] != 0);
                                                        if (t81) {
                                                            goto gm_lb11;
                                                        }
                                                        gm_l13 = ((uint8_t)0);
                                                        goto gm_lb10;
                                                    }
gm_lb11:;
                                                    {
                                                        gm_l13 = ((uint8_t)1);
                                                        goto gm_lb10;
                                                    }
gm_lb12:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 142, 20);
                                                }
gm_lb10:;
                                                uint8_t t82 = gm_l13;
                                                if (!t82) {
                                                    goto gm_lb9;
                                                }
                                                uint64_t t83 = gm_l3;
                                                uint64_t t84 = GM_LD(uint64_t, ((uint8_t *)&F.l8));
                                                uint8_t t85 = ((t83 == t84));
                                                if (!t85) {
                                                    goto gm_lb9;
                                                }
                                                gm_b16_8 t86 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
                                                uint64_t t87 = gm_l7;
                                                gm_t3877pk7lv748 t88;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t88 + 0), t86);
                                                GM_ST(uint64_t, ((uint8_t *)&t88 + 16), t87);
                                                gm_b16_8 t89 = gm_f_format_lssl9in_sso7d0d((void *)NULL, cx, NULL, &t88);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&t89));
                                                F.ret = t90;
                                                goto gm_fret;
                                            }
gm_lb9:;
                                        }
gm_lb8:;
                                        {
                                            {
                                                {
                                                    {
                                                        uint8_t t91 = (uint8_t)(((((uint8_t *)&F.l8) + 16))[40] != 0);
                                                        if (t91) {
                                                            goto gm_lb16;
                                                        }
                                                        gm_l14 = ((uint8_t)1);
                                                        goto gm_lb15;
                                                    }
gm_lb16:;
                                                    {
                                                        gm_l14 = ((uint8_t)0);
                                                        goto gm_lb15;
                                                    }
gm_lb17:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 143, 20);
                                                }
gm_lb15:;
                                                uint8_t t92 = gm_l14;
                                                if (!t92) {
                                                    goto gm_lb14;
                                                }
                                                uint64_t t93 = gm_l3;
                                                uint64_t t94 = GM_LD(uint64_t, ((uint8_t *)&F.l8));
                                                uint8_t t95 = (t93 >= t94);
                                                if (!t95) {
                                                    goto gm_lb14;
                                                }
                                                uint64_t t96 = gm_l3;
                                                uint64_t t97 = GM_LD(uint64_t, ((uint8_t *)&F.l8));
                                                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
                                                uint64_t r99; bool o100 = __builtin_add_overflow(t97, t98, &r99);
                                                if (o100) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 143, 61);
                                                uint64_t t101 = r99;
                                                uint8_t t102 = (t96 < t101);
                                                if (!t102) {
                                                    goto gm_lb14;
                                                }
                                                gm_b16_8 t103 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
                                                uint64_t t104 = gm_l7;
                                                uint64_t t105 = gm_l3;
                                                uint64_t t106 = GM_LD(uint64_t, ((uint8_t *)&F.l8));
                                                uint64_t x109 = t105;
                                                uint64_t r107 = (uint64_t)(x109 - t106); bool o108 = r107 > x109;
                                                if (o108) gm_trap("integer overflow in `-`", gm_srcuro7l7pd15c2, 143, 142);
                                                uint64_t t110 = r107;
                                                gm_tgbgti82mf879 t111;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t111 + 0), t103);
                                                GM_ST(uint64_t, ((uint8_t *)&t111 + 16), t104);
                                                GM_ST(uint64_t, ((uint8_t *)&t111 + 24), t110);
                                                gm_b16_8 t112 = gm_f_format_vcn0135_sso7d0d((void *)NULL, cx, NULL, &t111);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&t112));
                                                F.ret = t113;
                                                goto gm_fret;
                                            }
gm_lb14:;
                                        }
gm_lb13:;
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 141, 13);
                                }
gm_lb6:;
                            }
gm_lb5:;
                            uint64_t t114 = gm_l6;
                            uint64_t t115 = (uint64_t)((uint64_t)t114 + (uint64_t)((uint64_t)1ULL));
                            gm_l6 = t115;
                        }
                    }
gm_lb3:;
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t116 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
    uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)a0) + 24));
    gm_t3877pk7lv748 t118;
    GM_ST(gm_b16_8, ((uint8_t *)&t118 + 0), t116);
    GM_ST(uint64_t, ((uint8_t *)&t118 + 16), t117);
    gm_b16_8 t119 = gm_f_format_r5l0fd3_sso7d0d((void *)NULL, cx, NULL, &t118);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&t119));
    F.ret = t120;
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
inline __attribute__((aligned(4))) uint8_t gm_f_relocs_static_ok_hk7ipev(uint64_t a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_relocs_static_ok_hk7ipev F;
    uint64_t gm_l0; /* bytes_len */
    gm_b16_8 gm_l1; /* relocs */
    uint64_t gm_l2; /* ptr_bytes */
    uint64_t gm_l3; /* prev_end */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 286u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    gm_b16_8 t7 = gm_l1;
    gm_closure t8 = ((gm_closure){GM_PTR_TAG(gm_f_fn_1a29m1r), NULL, cx});
    gm_f_sort_by_hsjpciu(t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = ((uint64_t)0ULL);
    gm_b16_8 t9 = gm_l1;
    gm_l4 = t9;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l5;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t15 = gm_l5;
                {
                    {
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t13) + (uintptr_t)t15 * 40), 40);
                        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 32));
                        uint8_t t17 = (uint8_t)!t16;
                        if (t17) {
                            gm_l9 = ((uint8_t)1);
                        } else {
                            uint64_t t18 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
                            uint64_t t19 = gm_l2;
                            if (t19 == 0) gm_trap("division by zero", gm_srcuro7l7pd15c2, 79, 30);
                            uint64_t t20 = (uint64_t)(t18 % t19);
                            uint8_t t21 = (!(t20 == ((uint64_t)0ULL)));
                            gm_l9 = t21;
                        }
                        uint8_t t22 = gm_l9;
                        if (t22) {
                            gm_l8 = ((uint8_t)1);
                        } else {
                            uint64_t t23 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
                            uint64_t t24 = gm_l3;
                            uint8_t t25 = (t23 < t24);
                            gm_l8 = t25;
                        }
                        uint8_t t26 = gm_l8;
                        if (t26) {
                            gm_l7 = ((uint8_t)1);
                        } else {
                            uint64_t t27 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
                            uint64_t t28 = gm_l2;
                            uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                            if (o30) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 79, 86);
                            uint64_t t31 = r29;
                            uint64_t t32 = gm_l0;
                            uint8_t t33 = (t31 > t32);
                            gm_l7 = t33;
                        }
                        uint8_t t34 = gm_l7;
                        if (t34) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        uint64_t t35 = GM_LD(uint64_t, ((uint8_t *)&F.l6));
                        uint64_t t36 = gm_l2;
                        uint64_t r37; bool o38 = __builtin_add_overflow(t35, t36, &r37);
                        if (o38) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 80, 20);
                        uint64_t t39 = r37;
                        gm_l3 = t39;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 78, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t40 = gm_l5;
            uint64_t t41 = (uint64_t)((uint64_t)t40 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t41;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)1);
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
inline __attribute__((aligned(4))) void gm_f_store_int_mfkaqk5(void * a0, gm_b16_8 a1, uint64_t a2, unsigned __int128 a3, uint64_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_store_int_mfkaqk5 F;
    void * gm_l0; /* g */
    gm_b16_8 gm_l1; /* out */
    uint64_t gm_l2; /* off */
    unsigned __int128 gm_l3; /* v */
    uint64_t gm_l4; /* n */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    uint64_t gm_l8; /* at */
    GM_STACK_CHECK_SHALLOW(&F, 299u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l6 = ((uint64_t)0ULL);
    uint64_t t7 = gm_l4;
    gm_l5 = t7;
    {
        for (;;) {
            uint64_t t8 = gm_l6;
            uint64_t t9 = gm_l5;
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t11 = gm_l6;
                        gm_l7 = t11;
                        void * t12 = gm_l0;
                        uint8_t t13 = GM_LD(uint8_t, (((((uint8_t *)t12) + 8) + 8) + 8));
                        if (t13) {
                            uint64_t t14 = gm_l7;
                            gm_l8 = t14;
                        } else {
                            uint64_t t15 = gm_l4;
                            uint64_t x18 = t15;
                            uint64_t r16 = (uint64_t)(x18 - ((uint64_t)1ULL)); bool o17 = r16 > x18;
                            if (o17) gm_trap("integer overflow in `-`", gm_srcuro7l7pd15c2, 494, 58);
                            uint64_t t19 = r16;
                            uint64_t t20 = gm_l7;
                            uint64_t x23 = t19;
                            uint64_t r21 = (uint64_t)(x23 - t20); bool o22 = r21 > x23;
                            if (o22) gm_trap("integer overflow in `-`", gm_srcuro7l7pd15c2, 494, 58);
                            uint64_t t24 = r21;
                            gm_l8 = t24;
                        }
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t27 = gm_l2;
                        uint64_t t28 = gm_l8;
                        uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                        if (o30) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 495, 14);
                        uint64_t t31 = r29;
                        uint64_t t32 = (uint64_t)t31;
                        if ((uintptr_t)t32 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t32, t26, gm_srcuro7l7pd15c2, 495, 9);
                        unsigned __int128 t33 = gm_l3;
                        uint64_t t34 = gm_l7;
                        uint64_t r35; bool o36 = __builtin_mul_overflow(((uint64_t)8ULL), t34, &r35);
                        if (o36) gm_trap("integer overflow in `*`", gm_srcuro7l7pd15c2, 495, 50);
                        uint64_t t37 = r35;
                        unsigned __int128 t38 = (unsigned __int128)t37;
                        unsigned __int128 n39 = (unsigned __int128)t38;
                        if (n39 >= 128) gm_trap_shift((uint64_t)n39, "u128", gm_srcuro7l7pd15c2, 495, 40);
                        unsigned __int128 t40 = (unsigned __int128)(t33 >> (int)n39);
                        uint8_t t41 = (uint8_t)t40;
                        GM_ST(uint8_t, (((uint8_t *)t25) + (uintptr_t)t32 * 1), t41);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 493, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t42 = gm_l6;
            uint64_t t43 = (uint64_t)((uint64_t)t42 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t43;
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
__attribute__((aligned(4))) void gm_f_value_bytes_qm8egmj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, uint64_t a4, void * a5) {
    struct gm_fr_value_bytes_qm8egmj F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* out */
    uint64_t gm_l4; /* off */
    void * gm_l5; /* relocs */
    unsigned __int128 gm_l6; /* bits */
    uint64_t gm_l7; /* n */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* k */
    uint64_t gm_l11; /* at */
    double gm_l12; /* x */
    uint8_t gm_l13; /* b */
    void * gm_l14; /* x */
    gm_t88rcucg1b7uk gm_l15; /* inner */
    void * gm_l16; /* x */
    gm_t88rcucg1b7uk gm_l17; /* ok */
    gm_b16_8 gm_l18; /* offs */
    void * gm_l19; /* x */
    gm_t88rcucg1b7uk gm_l20; /* err */
    gm_b16_8 gm_l21; /* offs */
    uint32_t gm_l22; /* index */
    void * gm_l23; /* payload */
    uint32_t gm_l24; /* id */
    gm_t88rcucg1b7uk gm_l25; /* tag_ty */
    gm_b16_8 gm_l26; /* variants */
    gm_b16_8 gm_l28; /* offs */
    __int128 gm_l29; /* tag */
    void * gm_l30; /* x */
    gm_t88rcucg1b7uk gm_l31; /* pt */
    void * gm_l32; /* a */
    gm_t88rcucg1b7uk gm_l33; /* elem */
    uint64_t gm_l34; /* esz */
    gm_b16_8 gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* k */
    gm_b16_8 gm_l39; /* elems */
    gm_b16_8 gm_l40; /* offs */
    gm_b16_8 gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    uint64_t gm_l43; /* k */
    uint32_t gm_l45; /* id */
    gm_t88rcucg1b7uk gm_l47; /* u */
    unsigned __int128 gm_l48; /* raw */
    gm_b16_8 gm_l49; /* offs */
    gm_b16_8 gm_l50; /* <tmp> */
    uint64_t gm_l51; /* <tmp> */
    uint64_t gm_l52; /* k */
    gm_tkaapcii86udk gm_l54; /* pl */
    gm_t88rcucg1b7uk gm_l55; /* p */
    gm_t88rcucg1b7uk gm_l56; /* p */
    gm_t88rcucg1b7uk gm_l57; /* inner */
    gm_t88rcucg1b7uk gm_l58; /* p */
    gm_t88rcucg1b7uk gm_l59; /* p */
    gm_t88rcucg1b7uk gm_l60; /* pointee */
    gm_tkaapcii86udk gm_l62; /* start */
    uint64_t gm_l63; /* len */
    gm_t88rcucg1b7uk gm_l64; /* elem */
    uint64_t gm_l65; /* p */
    uint32_t gm_l67; /* f */
    uint8_t gm_l68; /* tagged */
    gm_b16_8 gm_l69; /* target */
    GM_STACK_CHECK(&F, 7111u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tqgtd5gtgj65s gm_l70;
    gm_tqgtd5gtgj65s gm_l71;
    gm_tlehlk3mrhb8h gm_l72;
    uint8_t gm_l73;
    gm_tqgtd5gtgj65s gm_l74;
    gm_tlehlk3mrhb8h gm_l75;
    gm_tqgtd5gtgj65s gm_l76;
    gm_b16_8 gm_l77;
    gm_tqgtd5gtgj65s gm_l78;
    gm_tlehlk3mrhb8h gm_l79;
    gm_tqgtd5gtgj65s gm_l80;
    gm_tqgtd5gtgj65s gm_l81;
    gm_tlehlk3mrhb8h gm_l82;
    gm_tqgtd5gtgj65s gm_l83;
    gm_tqgtd5gtgj65s gm_l84;
    gm_tlehlk3mrhb8h gm_l85;
    gm_tqgtd5gtgj65s gm_l86;
    gm_ta24rd13gupia gm_l87;
    gm_tqgtd5gtgj65s gm_l88;
    gm_tqgtd5gtgj65s gm_l89;
    gm_tqgtd5gtgj65s gm_l90;
    gm_tlehlk3mrhb8h gm_l91;
    gm_thf8as07kj3uj gm_l92;
    gm_tqgtd5gtgj65s gm_l93;
    gm_thf8as07kj3uj gm_l94;
    gm_tqgtd5gtgj65s gm_l95;
    gm_tqgtd5gtgj65s gm_l96;
    gm_t3d480iurj7vi gm_l97;
    gm_thf8as07kj3uj gm_l98;
    gm_tqgtd5gtgj65s gm_l99;
    gm_tlehlk3mrhb8h gm_l100;
    gm_t88rcucg1b7uk gm_l101;
    gm_tlehlk3mrhb8h gm_l102;
    gm_t6gmaa61uhmt2 gm_l103;
    gm_tqgtd5gtgj65s gm_l104;
    gm_tlehlk3mrhb8h gm_l105;
    uint8_t gm_l106;
    gm_t6gmaa61uhmt2 gm_l107;
    uint8_t gm_l108;
    gm_tlehlk3mrhb8h gm_l109;
    uint8_t gm_l110;
    {
        {
            {
                {
                    uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t81 = (uint8_t)(t80 == ((uint8_t)0ULL));
                    if (!t81) {
                        goto gm_lb2;
                    }
                    unsigned __int128 t82 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
                    gm_l6 = t82;
                    void * t83 = gm_l0;
                    void * t84 = (void *)(((uint8_t *)t83) + 8);
                    gm_t88rcucg1b7uk t85 = gm_l2;
                    uint64_t t86 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t84, t85);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l7 = t86;
                    gm_l9 = ((uint64_t)0ULL);
                    uint64_t t87 = gm_l7;
                    gm_l8 = t87;
                    {
                        for (;;) {
                            uint64_t t88 = gm_l9;
                            uint64_t t89 = gm_l8;
                            uint8_t t90 = (t88 < t89);
                            if (!t90) {
                                goto gm_lb3;
                            }
                            {
                                {
                                    {
                                        uint64_t t91 = gm_l9;
                                        gm_l10 = t91;
                                        void * t92 = gm_l0;
                                        uint8_t t93 = GM_LD(uint8_t, (((((uint8_t *)t92) + 8) + 8) + 8));
                                        if (t93) {
                                            uint64_t t94 = gm_l10;
                                            gm_l11 = t94;
                                        } else {
                                            uint64_t t95 = gm_l7;
                                            uint64_t x98 = t95;
                                            uint64_t r96 = (uint64_t)(x98 - ((uint64_t)1ULL)); bool o97 = r96 > x98;
                                            if (o97) gm_trap("integer overflow in `-`", gm_srcuro7l7pd15c2, 343, 66);
                                            uint64_t t99 = r96;
                                            uint64_t t100 = gm_l10;
                                            uint64_t x103 = t99;
                                            uint64_t r101 = (uint64_t)(x103 - t100); bool o102 = r101 > x103;
                                            if (o102) gm_trap("integer overflow in `-`", gm_srcuro7l7pd15c2, 343, 66);
                                            uint64_t t104 = r101;
                                            gm_l11 = t104;
                                        }
                                        void * t105 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                        uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        uint64_t t107 = gm_l4;
                                        uint64_t t108 = gm_l11;
                                        uint64_t r109; bool o110 = __builtin_add_overflow(t107, t108, &r109);
                                        if (o110) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 344, 22);
                                        uint64_t t111 = r109;
                                        uint64_t t112 = (uint64_t)t111;
                                        if ((uintptr_t)t112 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t112, t106, gm_srcuro7l7pd15c2, 344, 17);
                                        unsigned __int128 t113 = gm_l6;
                                        uint64_t t114 = gm_l10;
                                        uint64_t r115; bool o116 = __builtin_mul_overflow(((uint64_t)8ULL), t114, &r115);
                                        if (o116) gm_trap("integer overflow in `*`", gm_srcuro7l7pd15c2, 344, 61);
                                        uint64_t t117 = r115;
                                        unsigned __int128 t118 = (unsigned __int128)t117;
                                        unsigned __int128 n119 = (unsigned __int128)t118;
                                        if (n119 >= 128) gm_trap_shift((uint64_t)n119, "u128", gm_srcuro7l7pd15c2, 344, 48);
                                        unsigned __int128 t120 = (unsigned __int128)(t113 >> (int)n119);
                                        uint8_t t121 = (uint8_t)t120;
                                        GM_ST(uint8_t, (((uint8_t *)t105) + (uintptr_t)t112 * 1), t121);
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 342, 13);
                                }
gm_lb6:;
                            }
gm_lb5:;
                            uint64_t t122 = gm_l9;
                            uint64_t t123 = (uint64_t)((uint64_t)t122 + (uint64_t)((uint64_t)1ULL));
                            gm_l9 = t123;
                        }
                    }
gm_lb3:;
                    memset(&gm_l70, 0, sizeof gm_l70);
                    ((uint8_t *)&gm_l70)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l70 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)1ULL));
                    if (!t125) {
                        goto gm_lb8;
                    }
                    double t126 = GM_LD(double, (((uint8_t *)&F.l1) + 16));
                    gm_l12 = t126;
                    {
                        void * t127 = gm_l0;
                        void * t128 = (void *)(((uint8_t *)t127) + 8);
                        gm_t88rcucg1b7uk t129 = gm_l2;
                        gm_f_kind_ghvav22((void *)&gm_l72, t128, GM_CONV(gm_csguankko4lmhd, t129));
                    }
                    {
                        {
                            uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)&gm_l72) + 0));
                            uint8_t t131 = (uint8_t)(t130 == ((uint8_t)3ULL));
                            if (!t131) {
                                goto gm_lb10;
                            }
                            uint16_t t132 = GM_LD(uint16_t, (((uint8_t *)&gm_l72) + 8));
                            uint8_t t133 = ((t132 == ((uint16_t)64ULL)));
                            if (!t133) {
                                goto gm_lb10;
                            }
                            void * t134 = gm_l0;
                            gm_b16_8 t135 = gm_l3;
                            uint64_t t136 = gm_l4;
                            double t137 = gm_l12;
                            uint64_t t138;
                            memset(&t138, 0, sizeof t138); memcpy(&t138, ((uint8_t *)&t137), sizeof t138 < 8 ? sizeof t138 : 8);
                            unsigned __int128 t139 = (unsigned __int128)t138;
                            gm_f_store_int_mfkaqk5(t134, t135, t136, t139, ((uint64_t)8ULL));
                            memset(&gm_l71, 0, sizeof gm_l71);
                            ((uint8_t *)&gm_l71)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l71 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb9;
                        }
gm_lb10:;
                        {
                            uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&gm_l72) + 0));
                            uint8_t t141 = (uint8_t)(t140 == ((uint8_t)3ULL));
                            if (!t141) {
                                goto gm_lb11;
                            }
                            uint16_t t142 = GM_LD(uint16_t, (((uint8_t *)&gm_l72) + 8));
                            uint8_t t143 = ((t142 == ((uint16_t)32ULL)));
                            if (!t143) {
                                goto gm_lb11;
                            }
                            void * t144 = gm_l0;
                            gm_b16_8 t145 = gm_l3;
                            uint64_t t146 = gm_l4;
                            double t147 = gm_l12;
                            float t148 = (float)((double)t147);
                            uint32_t t149;
                            memset(&t149, 0, sizeof t149); memcpy(&t149, ((uint8_t *)&t148), sizeof t149 < 4 ? sizeof t149 : 4);
                            unsigned __int128 t150 = (unsigned __int128)t149;
                            gm_f_store_int_mfkaqk5(t144, t145, t146, t150, ((uint64_t)4ULL));
                            memset(&gm_l71, 0, sizeof gm_l71);
                            ((uint8_t *)&gm_l71)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l71 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb9;
                        }
gm_lb11:;
                        {
                            {
                                gm_tl874t2atnlh3 t151 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                gm_b16_8 t152;
                                GM_ST(void *, (uint8_t *)&t152, (void *)(gm_skff6pclobvnu));
                                GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(39));
                                gm_t08olq97rscn3 t153;
                                gm_f_unsupported_531q51r((void *)&t153, (void *)NULL, cx, NULL, t151, t152);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&gm_l71 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l71 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l71 + 4, 0);
                                ((uint8_t *)&gm_l71)[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&gm_l71 + 8), t153);
                            }
                            goto gm_lb9;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 348, 13);
                    }
gm_lb9:;
                    {
                        memmove(((uint8_t *)&gm_l70), ((uint8_t *)&gm_l71), 40);
                    }
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t155 = (uint8_t)(t154 == ((uint8_t)2ULL));
                    if (!t155) {
                        goto gm_lb13;
                    }
                    uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
                    gm_l13 = t156;
                    void * t157 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t159 = gm_l4;
                    uint64_t t160 = (uint64_t)t159;
                    if ((uintptr_t)t160 >= (uintptr_t)(t158)) gm_trap_index((uintptr_t)t160, t158, gm_srcuro7l7pd15c2, 354, 23);
                    uint8_t t161 = gm_l13;
                    if (t161) {
                        gm_l73 = ((uint8_t)1ULL);
                    } else {
                        gm_l73 = ((uint8_t)0ULL);
                    }
                    uint8_t t162 = gm_l73;
                    GM_ST(uint8_t, (((uint8_t *)t157) + (uintptr_t)t160 * 1), t162);
                    memset(&gm_l70, 0, sizeof gm_l70);
                    ((uint8_t *)&gm_l70)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l70 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb13:;
                {
                    uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t164 = (uint8_t)(t163 == ((uint8_t)6ULL));
                    if (!t164) {
                        goto gm_lb14;
                    }
                    memset(&gm_l70, 0, sizeof gm_l70);
                    ((uint8_t *)&gm_l70)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l70 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    uint8_t t165 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t166 = (uint8_t)(t165 == ((uint8_t)7ULL));
                    if (!t166) {
                        goto gm_lb15;
                    }
                    void * t167 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l14 = t167;
                    {
                        {
                            {
                                void * t168 = gm_l0;
                                void * t169 = (void *)(((uint8_t *)t168) + 8);
                                gm_t88rcucg1b7uk t170 = gm_l2;
                                gm_f_kind_ghvav22((void *)&gm_l75, t169, GM_CONV(gm_csguankko4lmhd, t170));
                            }
                            uint8_t t171 = GM_LD(uint8_t, (((uint8_t *)&gm_l75) + 0));
                            uint8_t t172 = (uint8_t)(t171 == ((uint8_t)13ULL));
                            if (!t172) {
                                goto gm_lb17;
                            }
                            gm_t88rcucg1b7uk t173 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l75) + 8));
                            gm_l15 = t173;
                            {
                                void * t174 = gm_l0;
                                void * t175 = gm_l14;
                                gm_t88rcucg1b7uk t176 = gm_l15;
                                gm_b16_8 t177 = gm_l3;
                                uint64_t t178 = gm_l4;
                                void * t179 = gm_l5;
                                gm_t6evimt84lndq t180 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t175));
                                gm_f_value_bytes_qm8egmj((void *)&gm_l76, (void *)NULL, cx, NULL, t174, &t180, t176, t177, t178, t179);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t181 = (uint8_t)!((((uint8_t *)&gm_l76))[0] != 0);
                            if (t181) {
                            } else {
                                gm_t08olq97rscn3 t182 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l76) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t182);
                                goto gm_fdone;
                            }
                            void * t183 = gm_l0;
                            void * t184 = GM_LD(void *, ((uint8_t *)t183));
                            void * t185 = GM_LD(void *, ((uint8_t *)t184));
                            gm_t88rcucg1b7uk t186 = gm_l15;
                            uint8_t t187 = gm_f_nullable_pointer_7qfmn6o(t185, GM_CONV(gm_csguankko4lmhd, t186));
                            uint8_t t188 = (uint8_t)!t187;
                            if (t188) {
                                void * t189 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t191 = gm_l4;
                                void * t192 = gm_l0;
                                void * t193 = (void *)(((uint8_t *)t192) + 8);
                                gm_t88rcucg1b7uk t194 = gm_l2;
                                gm_b16_8 t195 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t193, t194);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l77 = t195;
                                void * t196 = GM_LD(void *, ((uint8_t *)&gm_l77));
                                uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l77) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t197)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t197, gm_srcuro7l7pd15c2, 359, 67);
                                uint64_t t198 = GM_LD(uint64_t, (((uint8_t *)t196) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r199; bool o200 = __builtin_add_overflow(t191, t198, &r199);
                                if (o200) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 359, 61);
                                uint64_t t201 = r199;
                                uint64_t t202 = (uint64_t)t201;
                                if ((uintptr_t)t202 >= (uintptr_t)(t190)) gm_trap_index((uintptr_t)t202, t190, gm_srcuro7l7pd15c2, 359, 56);
                                GM_ST(uint8_t, (((uint8_t *)t189) + (uintptr_t)t202 * 1), ((uint8_t)1ULL));
                            }
                            {
                                memset(&gm_l74, 0, sizeof gm_l74);
                                ((uint8_t *)&gm_l74)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l74 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            gm_tl874t2atnlh3 t203 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            gm_b16_8 t204;
                            GM_ST(void *, (uint8_t *)&t204, (void *)(gm_sg1uf2uigo01q));
                            GM_ST(uintptr_t, (uint8_t *)&t204 + 8, (uintptr_t)(26));
                            gm_t08olq97rscn3 t205;
                            gm_f_unsupported_531q51r((void *)&t205, (void *)NULL, cx, NULL, t203, t204);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t205);
                            goto gm_fdone;
                        }
                        gm_l74 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb16:;
                    memmove(((uint8_t *)&gm_l70), ((uint8_t *)&gm_l74), 40);
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t206 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t207 = (uint8_t)(t206 == ((uint8_t)8ULL));
                    if (!t207) {
                        goto gm_lb18;
                    }
                    void * t208 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l16 = t208;
                    {
                        {
                            {
                                void * t209 = gm_l0;
                                void * t210 = (void *)(((uint8_t *)t209) + 8);
                                gm_t88rcucg1b7uk t211 = gm_l2;
                                gm_f_kind_ghvav22((void *)&gm_l79, t210, GM_CONV(gm_csguankko4lmhd, t211));
                            }
                            uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&gm_l79) + 0));
                            uint8_t t213 = (uint8_t)(t212 == ((uint8_t)14ULL));
                            if (!t213) {
                                goto gm_lb20;
                            }
                            gm_t88rcucg1b7uk t214 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l79) + 8) + 4));
                            gm_l17 = t214;
                            void * t215 = gm_l0;
                            void * t216 = (void *)(((uint8_t *)t215) + 8);
                            gm_t88rcucg1b7uk t217 = gm_l2;
                            gm_b16_8 t218 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t216, t217);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t218;
                            {
                                void * t219 = gm_l0;
                                void * t220 = gm_l16;
                                gm_t88rcucg1b7uk t221 = gm_l17;
                                gm_b16_8 t222 = gm_l3;
                                uint64_t t223 = gm_l4;
                                void * t224 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                uint64_t t225 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t225)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t225, gm_srcuro7l7pd15c2, 364, 50);
                                uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)t224) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r227; bool o228 = __builtin_add_overflow(t223, t226, &r227);
                                if (o228) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 364, 44);
                                uint64_t t229 = r227;
                                void * t230 = gm_l5;
                                gm_t6evimt84lndq t231 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t220));
                                gm_f_value_bytes_qm8egmj((void *)&gm_l80, (void *)NULL, cx, NULL, t219, &t231, t221, t222, t229, t230);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t232 = (uint8_t)!((((uint8_t *)&gm_l80))[0] != 0);
                            if (t232) {
                            } else {
                                gm_t08olq97rscn3 t233 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l80) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t233);
                                goto gm_fdone;
                            }
                            {
                                memset(&gm_l78, 0, sizeof gm_l78);
                                ((uint8_t *)&gm_l78)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l78 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                        {
                            gm_tl874t2atnlh3 t234 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            gm_b16_8 t235;
                            GM_ST(void *, (uint8_t *)&t235, (void *)(gm_sb8jvk2vbau9p));
                            GM_ST(uintptr_t, (uint8_t *)&t235 + 8, (uintptr_t)(24));
                            gm_t08olq97rscn3 t236;
                            gm_f_unsupported_531q51r((void *)&t236, (void *)NULL, cx, NULL, t234, t235);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t236);
                            goto gm_fdone;
                        }
                        gm_l78 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb19:;
                    memmove(((uint8_t *)&gm_l70), ((uint8_t *)&gm_l78), 40);
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    uint8_t t237 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t238 = (uint8_t)(t237 == ((uint8_t)9ULL));
                    if (!t238) {
                        goto gm_lb21;
                    }
                    void * t239 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l19 = t239;
                    {
                        {
                            {
                                void * t240 = gm_l0;
                                void * t241 = (void *)(((uint8_t *)t240) + 8);
                                gm_t88rcucg1b7uk t242 = gm_l2;
                                gm_f_kind_ghvav22((void *)&gm_l82, t241, GM_CONV(gm_csguankko4lmhd, t242));
                            }
                            uint8_t t243 = GM_LD(uint8_t, (((uint8_t *)&gm_l82) + 0));
                            uint8_t t244 = (uint8_t)(t243 == ((uint8_t)14ULL));
                            if (!t244) {
                                goto gm_lb23;
                            }
                            gm_t88rcucg1b7uk t245 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l82) + 8));
                            gm_l20 = t245;
                            void * t246 = gm_l0;
                            void * t247 = (void *)(((uint8_t *)t246) + 8);
                            gm_t88rcucg1b7uk t248 = gm_l2;
                            gm_b16_8 t249 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t247, t248);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l21 = t249;
                            void * t250 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t252 = gm_l4;
                            void * t253 = GM_LD(void *, ((uint8_t *)&gm_l21));
                            uint64_t t254 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t254)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t254, gm_srcuro7l7pd15c2, 369, 24);
                            uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)t253) + (uintptr_t)((uint64_t)0ULL) * 8));
                            uint64_t r256; bool o257 = __builtin_add_overflow(t252, t255, &r256);
                            if (o257) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 369, 18);
                            uint64_t t258 = r256;
                            uint64_t t259 = (uint64_t)t258;
                            if ((uintptr_t)t259 >= (uintptr_t)(t251)) gm_trap_index((uintptr_t)t259, t251, gm_srcuro7l7pd15c2, 369, 13);
                            GM_ST(uint8_t, (((uint8_t *)t250) + (uintptr_t)t259 * 1), ((uint8_t)1ULL));
                            {
                                void * t260 = gm_l0;
                                void * t261 = gm_l19;
                                gm_t88rcucg1b7uk t262 = gm_l20;
                                gm_b16_8 t263 = gm_l3;
                                uint64_t t264 = gm_l4;
                                void * t265 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t266)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t266, gm_srcuro7l7pd15c2, 370, 51);
                                uint64_t t267 = GM_LD(uint64_t, (((uint8_t *)t265) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r268; bool o269 = __builtin_add_overflow(t264, t267, &r268);
                                if (o269) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 370, 45);
                                uint64_t t270 = r268;
                                void * t271 = gm_l5;
                                gm_t6evimt84lndq t272 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t261));
                                gm_f_value_bytes_qm8egmj((void *)&gm_l83, (void *)NULL, cx, NULL, t260, &t272, t262, t263, t270, t271);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t273 = (uint8_t)!((((uint8_t *)&gm_l83))[0] != 0);
                            if (t273) {
                            } else {
                                gm_t08olq97rscn3 t274 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l83) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t274);
                                goto gm_fdone;
                            }
                            {
                                memset(&gm_l81, 0, sizeof gm_l81);
                                ((uint8_t *)&gm_l81)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l81 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb22;
                        }
gm_lb23:;
                        {
                            gm_tl874t2atnlh3 t275 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            gm_b16_8 t276;
                            GM_ST(void *, (uint8_t *)&t276, (void *)(gm_sb8jvk2vbau9p));
                            GM_ST(uintptr_t, (uint8_t *)&t276 + 8, (uintptr_t)(24));
                            gm_t08olq97rscn3 t277;
                            gm_f_unsupported_531q51r((void *)&t277, (void *)NULL, cx, NULL, t275, t276);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t277);
                            goto gm_fdone;
                        }
                        gm_l81 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb22:;
                    memmove(((uint8_t *)&gm_l70), ((uint8_t *)&gm_l81), 40);
                    goto gm_lb1;
                }
gm_lb21:;
            }
            {
                {
                    uint8_t t278 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t279 = (uint8_t)(t278 == ((uint8_t)10ULL));
                    if (!t279) {
                        goto gm_lb24;
                    }
                    uint32_t t280 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                    gm_l22 = t280;
                    void * t281 = GM_LD(void *, ((((uint8_t *)&F.l1) + 16) + 8));
                    gm_l23 = t281;
                    {
                        {
                            {
                                void * t282 = gm_l0;
                                void * t283 = (void *)(((uint8_t *)t282) + 8);
                                gm_t88rcucg1b7uk t284 = gm_l2;
                                gm_f_kind_ghvav22((void *)&gm_l85, t283, GM_CONV(gm_csguankko4lmhd, t284));
                            }
                            uint8_t t285 = GM_LD(uint8_t, (((uint8_t *)&gm_l85) + 0));
                            uint8_t t286 = (uint8_t)(t285 == ((uint8_t)17ULL));
                            if (!t286) {
                                goto gm_lb26;
                            }
                            uint32_t t287 = GM_LD(uint32_t, (((uint8_t *)&gm_l85) + 8));
                            gm_l24 = t287;
                            {
                                {
                                    void * t288 = gm_l0;
                                    void * t289 = GM_LD(void *, ((uint8_t *)t288));
                                    uint32_t t290 = gm_l24;
                                    void * t291 = gm_f_adt_r1a98jq(t289, t290);
                                    uint8_t t292 = GM_LD(uint8_t, ((((uint8_t *)t291) + 24) + 0));
                                    uint8_t t293 = (uint8_t)(t292 == ((uint8_t)1ULL));
                                    if (!t293) {
                                        goto gm_lb28;
                                    }
                                    gm_t88rcucg1b7uk t294 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t291) + 24) + 8));
                                    gm_l25 = t294;
                                    gm_b16_8 t295 = GM_LD(gm_b16_8, (((((uint8_t *)t291) + 24) + 8) + 8));
                                    gm_l26 = t295;
                                    {
                                        void * t296 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                        uint64_t t297 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                        uint32_t t298 = gm_l22;
                                        uint64_t t299 = (uint64_t)t298;
                                        if ((uintptr_t)t299 >= (uintptr_t)(t297)) gm_trap_index((uintptr_t)t299, t297, gm_srcuro7l7pd15c2, 375, 19);
                                        memmove(((uint8_t *)&F.l27), (((uint8_t *)t296) + (uintptr_t)t299 * 72), 72);
                                    }
                                    void * t300 = gm_l0;
                                    void * t301 = (void *)(((uint8_t *)t300) + 8);
                                    gm_t88rcucg1b7uk t302 = gm_l2;
                                    gm_b16_8 t303 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t301, t302);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l28 = t303;
                                    {
                                        gm_tbil905j7kv47 t304 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l27) + 24));
                                        gm_f_to_i128_o7ud1ue((void *)&gm_l87, &t304);
                                    }
                                    uint8_t t305 = (uint8_t)((((uint8_t *)&gm_l87))[16] != 0);
                                    if (t305) {
                                        __int128 t306 = GM_LD(__int128, ((uint8_t *)&gm_l87));
                                        gm_l29 = t306;
                                    } else {
                                        gm_l29 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                    }
                                    {
                                        void * t307 = gm_l0;
                                        __int128 t308 = gm_l29;
                                        if (!((__int128)(t308) >= ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) && ((__int128)(t308) < 0 || (unsigned __int128)(t308) <= (((unsigned __int128)18446744073709551615ULL << 64) | 18446744073709551615ULL)))) gm_trap("integer conversion out of range", gm_srcuro7l7pd15c2, 378, 41);
                                        unsigned __int128 t309 = (unsigned __int128)t308;
                                        gm_t88rcucg1b7uk t310 = gm_l25;
                                        gm_b16_8 t311 = gm_l3;
                                        uint64_t t312 = gm_l4;
                                        void * t313 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                        uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t314)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t314, gm_srcuro7l7pd15c2, 378, 76);
                                        uint64_t t315 = GM_LD(uint64_t, (((uint8_t *)t313) + (uintptr_t)((uint64_t)0ULL) * 8));
                                        uint64_t r316; bool o317 = __builtin_add_overflow(t312, t315, &r316);
                                        if (o317) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 378, 70);
                                        uint64_t t318 = r316;
                                        void * t319 = gm_l5;
                                        gm_t6evimt84lndq t320;
                                        GM_ST(uint8_t, (uint8_t *)&t320 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t320 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t320 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t320 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t320 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t320 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t320 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t320 + 16), t309);
                                        gm_f_value_bytes_qm8egmj((void *)&gm_l88, (void *)NULL, cx, NULL, t307, &t320, t310, t311, t318, t319);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t321 = (uint8_t)!((((uint8_t *)&gm_l88))[0] != 0);
                                    if (t321) {
                                    } else {
                                        gm_t08olq97rscn3 t322 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l88) + 8));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t322);
                                        goto gm_fdone;
                                    }
                                    {
                                        {
                                            uint8_t t323 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l23)) != 0);
                                            if (!t323) {
                                                goto gm_lb30;
                                            }
                                            void * t324 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                            gm_l30 = t324;
                                            uint8_t t325 = (uint8_t)(((((uint8_t *)&F.l27) + 16))[4] != 0);
                                            if (t325) {
                                                gm_t88rcucg1b7uk t326 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l27) + 16));
                                                gm_l31 = t326;
                                            } else {
                                                gm_tl874t2atnlh3 t327 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                                gm_b16_8 t328;
                                                GM_ST(void *, (uint8_t *)&t328, (void *)(gm_sa6mes8ijqmmk));
                                                GM_ST(uintptr_t, (uint8_t *)&t328 + 8, (uintptr_t)(29));
                                                gm_t08olq97rscn3 t329;
                                                gm_f_unsupported_531q51r((void *)&t329, (void *)NULL, cx, NULL, t327, t328);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t329);
                                                goto gm_fdone;
                                            }
                                            {
                                                void * t330 = gm_l0;
                                                void * t331 = gm_l30;
                                                gm_t88rcucg1b7uk t332 = gm_l31;
                                                gm_b16_8 t333 = gm_l3;
                                                uint64_t t334 = gm_l4;
                                                void * t335 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                                uint64_t t336 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t336)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t336, gm_srcuro7l7pd15c2, 381, 54);
                                                uint64_t t337 = GM_LD(uint64_t, (((uint8_t *)t335) + (uintptr_t)((uint64_t)1ULL) * 8));
                                                uint64_t r338; bool o339 = __builtin_add_overflow(t334, t337, &r338);
                                                if (o339) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 381, 48);
                                                uint64_t t340 = r338;
                                                void * t341 = gm_l5;
                                                gm_t6evimt84lndq t342 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t331));
                                                gm_f_value_bytes_qm8egmj((void *)&gm_l89, (void *)NULL, cx, NULL, t330, &t342, t332, t333, t340, t341);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            uint8_t t343 = (uint8_t)!((((uint8_t *)&gm_l89))[0] != 0);
                                            if (t343) {
                                            } else {
                                                gm_t08olq97rscn3 t344 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l89) + 8));
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t344);
                                                goto gm_fdone;
                                            }
                                            goto gm_lb29;
                                        }
gm_lb30:;
                                    }
gm_lb29:;
                                    {
                                        memset(&gm_l86, 0, sizeof gm_l86);
                                        ((uint8_t *)&gm_l86)[0] = 0;
                                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l86 + 8), GM_ZERO(gm_b0_1));
                                    }
                                    goto gm_lb27;
                                }
gm_lb28:;
                                {
                                    gm_tl874t2atnlh3 t345 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                    gm_b16_8 t346;
                                    GM_ST(void *, (uint8_t *)&t346, (void *)(gm_sa6mes8ijqmmk));
                                    GM_ST(uintptr_t, (uint8_t *)&t346 + 8, (uintptr_t)(29));
                                    gm_t08olq97rscn3 t347;
                                    gm_f_unsupported_531q51r((void *)&t347, (void *)NULL, cx, NULL, t345, t346);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t347);
                                    goto gm_fdone;
                                }
                                gm_l86 = GM_ZERO(gm_tqgtd5gtgj65s);
                            }
gm_lb27:;
                            {
                                memmove(((uint8_t *)&gm_l84), ((uint8_t *)&gm_l86), 40);
                            }
                            goto gm_lb25;
                        }
gm_lb26:;
                        {
                            gm_tl874t2atnlh3 t348 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            gm_b16_8 t349;
                            GM_ST(void *, (uint8_t *)&t349, (void *)(gm_sa6mes8ijqmmk));
                            GM_ST(uintptr_t, (uint8_t *)&t349 + 8, (uintptr_t)(29));
                            gm_t08olq97rscn3 t350;
                            gm_f_unsupported_531q51r((void *)&t350, (void *)NULL, cx, NULL, t348, t349);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t350);
                            goto gm_fdone;
                        }
                        gm_l84 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb25:;
                    memmove(((uint8_t *)&gm_l70), ((uint8_t *)&gm_l84), 40);
                    goto gm_lb1;
                }
gm_lb24:;
            }
            {
                {
                    {
                        uint8_t t351 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                        uint8_t t352 = (uint8_t)(t351 == ((uint8_t)3ULL));
                        if (!t352) {
                            goto gm_lb31;
                        }
                        void * t353 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                        gm_l32 = t353;
                        void * t354 = gm_l0;
                        void * t355 = (void *)(((uint8_t *)t354) + 8);
                        gm_t88rcucg1b7uk t356 = gm_l2;
                        gm_f_kind_ghvav22((void *)&gm_l91, t355, GM_CONV(gm_csguankko4lmhd, t356));
                        {
                            {
                                uint8_t t357 = GM_LD(uint8_t, (((uint8_t *)&gm_l91) + 0));
                                uint8_t t358 = (uint8_t)(t357 == ((uint8_t)11ULL));
                                if (!t358) {
                                    goto gm_lb33;
                                }
                                gm_t88rcucg1b7uk t359 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l91) + 8) + 8));
                                gm_l33 = t359;
                                void * t360 = gm_l0;
                                void * t361 = (void *)(((uint8_t *)t360) + 8);
                                gm_t88rcucg1b7uk t362 = gm_l33;
                                uint64_t t363 = gm_f_size_dmhtkib((void *)NULL, cx, NULL, t361, t362);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l34 = t363;
                                void * t364 = gm_l32;
                                gm_b16_8 t365 = GM_LD(gm_b16_8, ((uint8_t *)t364));
                                gm_b16_8 t366 = GM_LD(gm_b16_8, ((uint8_t *)&t365));
                                gm_l35 = t366;
                                gm_l36 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t367 = gm_l36;
                                        uint64_t t368 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                        uint8_t t369 = (t367 < t368);
                                        if (!t369) {
                                            goto gm_lb34;
                                        }
                                        {
                                            {
                                                uint64_t t370 = gm_l36;
                                                void * t371 = GM_LD(void *, ((uint8_t *)&gm_l35));
                                                uint64_t t372 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                                uint64_t t373 = gm_l36;
                                                gm_t6evimt84lndq t374 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t371) + (uintptr_t)t373 * 48));
                                                GM_ST(uint64_t, (uint8_t *)&gm_l92 + 8, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&gm_l92 + 0), t370);
                                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l92 + 16), t374);
                                            }
                                            {
                                                {
                                                    uint64_t t375 = GM_LD(uint64_t, ((uint8_t *)&gm_l92));
                                                    gm_l37 = t375;
                                                    {
                                                        memmove(((uint8_t *)&F.l38), (((uint8_t *)&gm_l92) + 16), 48);
                                                    }
                                                    {
                                                        void * t376 = gm_l0;
                                                        gm_t88rcucg1b7uk t377 = gm_l33;
                                                        gm_b16_8 t378 = gm_l3;
                                                        uint64_t t379 = gm_l4;
                                                        uint64_t t380 = gm_l37;
                                                        gm_t6evimt84lndq t381 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l38));
                                                        uint64_t t382 = (uint64_t)t380;
                                                        uint64_t t383 = gm_l34;
                                                        uint64_t r384; bool o385 = __builtin_mul_overflow(t382, t383, &r384);
                                                        if (o385) gm_trap("integer overflow in `*`", gm_srcuro7l7pd15c2, 388, 92);
                                                        uint64_t t386 = r384;
                                                        uint64_t r387; bool o388 = __builtin_add_overflow(t379, t386, &r387);
                                                        if (o388) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 388, 86);
                                                        uint64_t t389 = r387;
                                                        void * t390 = gm_l5;
                                                        gm_f_value_bytes_qm8egmj((void *)&gm_l93, (void *)NULL, cx, NULL, t376, &t381, t377, t378, t389, t390);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t391 = (uint8_t)!((((uint8_t *)&gm_l93))[0] != 0);
                                                    if (t391) {
                                                    } else {
                                                        gm_t08olq97rscn3 t392 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l93) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t392);
                                                        goto gm_fdone;
                                                    }
                                                    goto gm_lb37;
                                                }
gm_lb38:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 388, 21);
                                            }
gm_lb37:;
                                        }
gm_lb36:;
                                        uint64_t t393 = gm_l36;
                                        uint64_t t394 = (uint64_t)((uint64_t)t393 + (uint64_t)((uint64_t)1ULL));
                                        gm_l36 = t394;
                                    }
                                }
gm_lb34:;
                                memset(&gm_l90, 0, sizeof gm_l90);
                                ((uint8_t *)&gm_l90)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l90 + 8), GM_ZERO(gm_b0_1));
                                goto gm_lb32;
                            }
gm_lb33:;
                            {
                                uint8_t t395 = GM_LD(uint8_t, (((uint8_t *)&gm_l91) + 0));
                                uint8_t t396 = (uint8_t)(t395 == ((uint8_t)12ULL));
                                if (!t396) {
                                    goto gm_lb39;
                                }
                                gm_b16_8 t397 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l91) + 8));
                                gm_l39 = t397;
                                void * t398 = gm_l0;
                                void * t399 = (void *)(((uint8_t *)t398) + 8);
                                gm_t88rcucg1b7uk t400 = gm_l2;
                                gm_b16_8 t401 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t399, t400);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l40 = t401;
                                void * t402 = gm_l32;
                                gm_b16_8 t403 = GM_LD(gm_b16_8, ((uint8_t *)t402));
                                gm_b16_8 t404 = GM_LD(gm_b16_8, ((uint8_t *)&t403));
                                gm_l41 = t404;
                                gm_l42 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t405 = gm_l42;
                                        uint64_t t406 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                        uint8_t t407 = (t405 < t406);
                                        if (!t407) {
                                            goto gm_lb40;
                                        }
                                        {
                                            {
                                                uint64_t t408 = gm_l42;
                                                void * t409 = GM_LD(void *, ((uint8_t *)&gm_l41));
                                                uint64_t t410 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                uint64_t t411 = gm_l42;
                                                gm_t6evimt84lndq t412 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t409) + (uintptr_t)t411 * 48));
                                                GM_ST(uint64_t, (uint8_t *)&gm_l94 + 8, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&gm_l94 + 0), t408);
                                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l94 + 16), t412);
                                            }
                                            {
                                                {
                                                    uint64_t t413 = GM_LD(uint64_t, ((uint8_t *)&gm_l94));
                                                    gm_l43 = t413;
                                                    {
                                                        memmove(((uint8_t *)&F.l44), (((uint8_t *)&gm_l94) + 16), 48);
                                                    }
                                                    {
                                                        void * t414 = gm_l0;
                                                        void * t415 = GM_LD(void *, ((uint8_t *)&gm_l39));
                                                        uint64_t t416 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                                        uint64_t t417 = gm_l43;
                                                        if ((uintptr_t)t417 >= (uintptr_t)(t416)) gm_trap_index((uintptr_t)t417, t416, gm_srcuro7l7pd15c2, 392, 75);
                                                        gm_t88rcucg1b7uk t418 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t415) + (uintptr_t)t417 * 4));
                                                        gm_b16_8 t419 = gm_l3;
                                                        uint64_t t420 = gm_l4;
                                                        void * t421 = GM_LD(void *, ((uint8_t *)&gm_l40));
                                                        uint64_t t422 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                                        uint64_t t423 = gm_l43;
                                                        if ((uintptr_t)t423 >= (uintptr_t)(t422)) gm_trap_index((uintptr_t)t423, t422, gm_srcuro7l7pd15c2, 392, 96);
                                                        uint64_t t424 = GM_LD(uint64_t, (((uint8_t *)t421) + (uintptr_t)t423 * 8));
                                                        uint64_t r425; bool o426 = __builtin_add_overflow(t420, t424, &r425);
                                                        if (o426) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 392, 90);
                                                        uint64_t t427 = r425;
                                                        void * t428 = gm_l5;
                                                        gm_t6evimt84lndq t429 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l44));
                                                        gm_f_value_bytes_qm8egmj((void *)&gm_l95, (void *)NULL, cx, NULL, t414, &t429, t418, t419, t427, t428);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t430 = (uint8_t)!((((uint8_t *)&gm_l95))[0] != 0);
                                                    if (t430) {
                                                    } else {
                                                        gm_t08olq97rscn3 t431 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l95) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t431);
                                                        goto gm_fdone;
                                                    }
                                                    goto gm_lb43;
                                                }
gm_lb44:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 392, 21);
                                            }
gm_lb43:;
                                        }
gm_lb42:;
                                        uint64_t t432 = gm_l42;
                                        uint64_t t433 = (uint64_t)((uint64_t)t432 + (uint64_t)((uint64_t)1ULL));
                                        gm_l42 = t433;
                                    }
                                }
gm_lb40:;
                                memset(&gm_l90, 0, sizeof gm_l90);
                                ((uint8_t *)&gm_l90)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l90 + 8), GM_ZERO(gm_b0_1));
                                goto gm_lb32;
                            }
gm_lb39:;
                            {
                                uint8_t t434 = GM_LD(uint8_t, (((uint8_t *)&gm_l91) + 0));
                                uint8_t t435 = (uint8_t)(t434 == ((uint8_t)17ULL));
                                if (!t435) {
                                    goto gm_lb45;
                                }
                                uint32_t t436 = GM_LD(uint32_t, (((uint8_t *)&gm_l91) + 8));
                                gm_l45 = t436;
                                void * t437 = gm_l0;
                                void * t438 = GM_LD(void *, ((uint8_t *)t437));
                                uint32_t t439 = gm_l45;
                                void * t440 = gm_f_adt_r1a98jq(t438, t439);
                                {
                                    {
                                        uint8_t t441 = GM_LD(uint8_t, ((((uint8_t *)t440) + 24) + 0));
                                        uint8_t t442 = (uint8_t)(t441 == ((uint8_t)0ULL));
                                        if (!t442) {
                                            goto gm_lb47;
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l46), ((((uint8_t *)t440) + 24) + 8), 48);
                                        }
                                        {
                                            {
                                                uint8_t t443 = (uint8_t)(((((uint8_t *)&F.l46) + 40))[4] != 0);
                                                if (!t443) {
                                                    goto gm_lb49;
                                                }
                                                gm_t88rcucg1b7uk t444 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l46) + 40));
                                                gm_l47 = t444;
                                                {
                                                    void * t445 = gm_l0;
                                                    gm_t88rcucg1b7uk t446 = gm_l2;
                                                    gm_t6evimt84lndq t447 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                                                    gm_f_bits_of_ilgn83m((void *)&gm_l97, (void *)NULL, cx, NULL, t445, &t447, t446);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                uint8_t t448 = (uint8_t)!((((uint8_t *)&gm_l97))[0] != 0);
                                                if (t448) {
                                                } else {
                                                    gm_t08olq97rscn3 t449 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l97) + 16));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t449);
                                                    goto gm_fdone;
                                                }
                                                unsigned __int128 t450 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l97) + 16));
                                                gm_l48 = t450;
                                                {
                                                    void * t451 = gm_l0;
                                                    unsigned __int128 t452 = gm_l48;
                                                    gm_t88rcucg1b7uk t453 = gm_l47;
                                                    gm_b16_8 t454 = gm_l3;
                                                    uint64_t t455 = gm_l4;
                                                    void * t456 = gm_l5;
                                                    gm_t6evimt84lndq t457;
                                                    GM_ST(uint8_t, (uint8_t *)&t457 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t457 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t457 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t457 + 8, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t457 + 32, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t457 + 40, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t457 + 0), ((uint8_t)0ULL));
                                                    GM_ST(unsigned __int128, ((uint8_t *)&t457 + 16), t452);
                                                    gm_f_value_bytes_qm8egmj((void *)&(*(gm_tqgtd5gtgj65s *)gm_out), (void *)NULL, cx, NULL, t451, &t457, t453, t454, t455, t456);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_fdone;
                                                }
                                            }
gm_lb49:;
                                        }
gm_lb48:;
                                        void * t458 = gm_l0;
                                        void * t459 = (void *)(((uint8_t *)t458) + 8);
                                        gm_t88rcucg1b7uk t460 = gm_l2;
                                        gm_b16_8 t461 = gm_f_offsets_eh6vfle((void *)NULL, cx, NULL, t459, t460);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l49 = t461;
                                        void * t462 = gm_l32;
                                        gm_b16_8 t463 = GM_LD(gm_b16_8, ((uint8_t *)t462));
                                        gm_b16_8 t464 = GM_LD(gm_b16_8, ((uint8_t *)&t463));
                                        gm_l50 = t464;
                                        gm_l51 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t465 = gm_l51;
                                                uint64_t t466 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                                uint8_t t467 = (t465 < t466);
                                                if (!t467) {
                                                    goto gm_lb50;
                                                }
                                                {
                                                    {
                                                        uint64_t t468 = gm_l51;
                                                        void * t469 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                                        uint64_t t470 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                                        uint64_t t471 = gm_l51;
                                                        gm_t6evimt84lndq t472 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t469) + (uintptr_t)t471 * 48));
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l98 + 8, 0);
                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l98 + 0), t468);
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l98 + 16), t472);
                                                    }
                                                    {
                                                        {
                                                            uint64_t t473 = GM_LD(uint64_t, ((uint8_t *)&gm_l98));
                                                            gm_l52 = t473;
                                                            {
                                                                memmove(((uint8_t *)&F.l53), (((uint8_t *)&gm_l98) + 16), 48);
                                                            }
                                                            {
                                                                void * t474 = gm_l0;
                                                                void * t475 = GM_LD(void *, ((uint8_t *)&F.l46));
                                                                uint64_t t476 = GM_LD(uint64_t, (((uint8_t *)&F.l46) + 8));
                                                                uint64_t t477 = gm_l52;
                                                                if ((uintptr_t)t477 >= (uintptr_t)(t476)) gm_trap_index((uintptr_t)t477, t476, gm_srcuro7l7pd15c2, 401, 79);
                                                                gm_t88rcucg1b7uk t478 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t475) + (uintptr_t)t477 * 40) + 16));
                                                                gm_b16_8 t479 = gm_l3;
                                                                uint64_t t480 = gm_l4;
                                                                void * t481 = GM_LD(void *, ((uint8_t *)&gm_l49));
                                                                uint64_t t482 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                                                                uint64_t t483 = gm_l52;
                                                                if ((uintptr_t)t483 >= (uintptr_t)(t482)) gm_trap_index((uintptr_t)t483, t482, gm_srcuro7l7pd15c2, 401, 107);
                                                                uint64_t t484 = GM_LD(uint64_t, (((uint8_t *)t481) + (uintptr_t)t483 * 8));
                                                                uint64_t r485; bool o486 = __builtin_add_overflow(t480, t484, &r485);
                                                                if (o486) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 401, 101);
                                                                uint64_t t487 = r485;
                                                                void * t488 = gm_l5;
                                                                gm_t6evimt84lndq t489 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l53));
                                                                gm_f_value_bytes_qm8egmj((void *)&gm_l99, (void *)NULL, cx, NULL, t474, &t489, t478, t479, t487, t488);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            uint8_t t490 = (uint8_t)!((((uint8_t *)&gm_l99))[0] != 0);
                                                            if (t490) {
                                                            } else {
                                                                gm_t08olq97rscn3 t491 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l99) + 8));
                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t491);
                                                                goto gm_fdone;
                                                            }
                                                            goto gm_lb53;
                                                        }
gm_lb54:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 401, 25);
                                                    }
gm_lb53:;
                                                }
gm_lb52:;
                                                uint64_t t492 = gm_l51;
                                                uint64_t t493 = (uint64_t)((uint64_t)t492 + (uint64_t)((uint64_t)1ULL));
                                                gm_l51 = t493;
                                            }
                                        }
gm_lb50:;
                                        {
                                            memset(&gm_l96, 0, sizeof gm_l96);
                                            ((uint8_t *)&gm_l96)[0] = 0;
                                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l96 + 8), GM_ZERO(gm_b0_1));
                                        }
                                        goto gm_lb46;
                                    }
gm_lb47:;
                                    {
                                        {
                                            gm_tl874t2atnlh3 t494 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                            gm_b16_8 t495;
                                            GM_ST(void *, (uint8_t *)&t495, (void *)(gm_s67fd8s6hf84e));
                                            GM_ST(uintptr_t, (uint8_t *)&t495 + 8, (uintptr_t)(23));
                                            gm_t08olq97rscn3 t496;
                                            gm_f_unsupported_531q51r((void *)&t496, (void *)NULL, cx, NULL, t494, t495);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            GM_ST(uint8_t, (uint8_t *)&gm_l96 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&gm_l96 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&gm_l96 + 4, 0);
                                            ((uint8_t *)&gm_l96)[0] = 1;
                                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&gm_l96 + 8), t496);
                                        }
                                        goto gm_lb46;
                                    }
gm_lb55:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 394, 32);
                                }
gm_lb46:;
                                memmove(((uint8_t *)&gm_l90), ((uint8_t *)&gm_l96), 40);
                                goto gm_lb32;
                            }
gm_lb45:;
                            {
                                {
                                    gm_tl874t2atnlh3 t497 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                    gm_b16_8 t498;
                                    GM_ST(void *, (uint8_t *)&t498, (void *)(gm_s67fd8s6hf84e));
                                    GM_ST(uintptr_t, (uint8_t *)&t498 + 8, (uintptr_t)(23));
                                    gm_t08olq97rscn3 t499;
                                    gm_f_unsupported_531q51r((void *)&t499, (void *)NULL, cx, NULL, t497, t498);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&gm_l90 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&gm_l90 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&gm_l90 + 4, 0);
                                    ((uint8_t *)&gm_l90)[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&gm_l90 + 8), t499);
                                }
                                goto gm_lb32;
                            }
gm_lb56:;
                            gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 385, 13);
                        }
gm_lb32:;
                    }
                    {
                        memmove(((uint8_t *)&gm_l70), ((uint8_t *)&gm_l90), 40);
                        goto gm_lb1;
                    }
                }
gm_lb31:;
            }
            {
                {
                    uint8_t t500 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t501 = (uint8_t)(t500 == ((uint8_t)4ULL));
                    if (!t501) {
                        goto gm_lb57;
                    }
                    {
                        memmove(((uint8_t *)&gm_l54), (((uint8_t *)&F.l1) + 16), 24);
                    }
                    {
                        void * t502 = gm_l0;
                        void * t503 = (void *)(((uint8_t *)t502) + 8);
                        gm_t88rcucg1b7uk t504 = gm_l2;
                        gm_f_kind_ghvav22((void *)&gm_l100, t503, GM_CONV(gm_csguankko4lmhd, t504));
                    }
                    {
                        {
                            uint8_t t505 = GM_LD(uint8_t, (((uint8_t *)&gm_l100) + 0));
                            uint8_t t506 = (uint8_t)(t505 == ((uint8_t)8ULL));
                            if (!t506) {
                                goto gm_lb59;
                            }
                            gm_t88rcucg1b7uk t507 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l100) + 8) + 4));
                            gm_l55 = t507;
                            gm_t88rcucg1b7uk t508 = gm_l55;
                            gm_l60 = t508;
                            goto gm_lb58;
                        }
gm_lb59:;
                        {
                            uint8_t t509 = GM_LD(uint8_t, (((uint8_t *)&gm_l100) + 0));
                            uint8_t t510 = (uint8_t)(t509 == ((uint8_t)9ULL));
                            if (!t510) {
                                goto gm_lb60;
                            }
                            gm_t88rcucg1b7uk t511 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l100) + 8) + 4));
                            gm_l56 = t511;
                            gm_t88rcucg1b7uk t512 = gm_l56;
                            gm_l60 = t512;
                            goto gm_lb58;
                        }
gm_lb60:;
                        {
                            uint8_t t513 = GM_LD(uint8_t, (((uint8_t *)&gm_l100) + 0));
                            uint8_t t514 = (uint8_t)(t513 == ((uint8_t)13ULL));
                            if (!t514) {
                                goto gm_lb61;
                            }
                            gm_t88rcucg1b7uk t515 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l100) + 8));
                            gm_l57 = t515;
                            void * t516 = gm_l0;
                            void * t517 = (void *)(((uint8_t *)t516) + 8);
                            gm_t88rcucg1b7uk t518 = gm_l57;
                            gm_f_kind_ghvav22((void *)&gm_l102, t517, GM_CONV(gm_csguankko4lmhd, t518));
                            {
                                {
                                    uint8_t t519 = GM_LD(uint8_t, (((uint8_t *)&gm_l102) + 0));
                                    uint8_t t520 = (uint8_t)(t519 == ((uint8_t)8ULL));
                                    if (!t520) {
                                        goto gm_lb63;
                                    }
                                    gm_t88rcucg1b7uk t521 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l102) + 8) + 4));
                                    gm_l58 = t521;
                                    gm_t88rcucg1b7uk t522 = gm_l58;
                                    gm_l101 = t522;
                                    goto gm_lb62;
                                }
gm_lb63:;
                                {
                                    uint8_t t523 = GM_LD(uint8_t, (((uint8_t *)&gm_l102) + 0));
                                    uint8_t t524 = (uint8_t)(t523 == ((uint8_t)9ULL));
                                    if (!t524) {
                                        goto gm_lb64;
                                    }
                                    gm_t88rcucg1b7uk t525 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l102) + 8) + 4));
                                    gm_l59 = t525;
                                    gm_t88rcucg1b7uk t526 = gm_l59;
                                    gm_l101 = t526;
                                    goto gm_lb62;
                                }
gm_lb64:;
                                {
                                    gm_tl874t2atnlh3 t527 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                    gm_b16_8 t528;
                                    GM_ST(void *, (uint8_t *)&t528, (void *)(gm_sgiqpj781s1a9));
                                    GM_ST(uintptr_t, (uint8_t *)&t528 + 8, (uintptr_t)(35));
                                    gm_t08olq97rscn3 t529;
                                    gm_f_unsupported_531q51r((void *)&t529, (void *)NULL, cx, NULL, t527, t528);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t529);
                                    goto gm_fdone;
                                }
gm_lb65:;
                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 412, 37);
                            }
gm_lb62:;
                            gm_t88rcucg1b7uk t530 = gm_l101;
                            gm_l60 = t530;
                            goto gm_lb58;
                        }
gm_lb61:;
                        {
                            gm_tl874t2atnlh3 t531 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            gm_b16_8 t532;
                            GM_ST(void *, (uint8_t *)&t532, (void *)(gm_sgiqpj781s1a9));
                            GM_ST(uintptr_t, (uint8_t *)&t532 + 8, (uintptr_t)(35));
                            gm_t08olq97rscn3 t533;
                            gm_f_unsupported_531q51r((void *)&t533, (void *)NULL, cx, NULL, t531, t532);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t533);
                            goto gm_fdone;
                        }
gm_lb66:;
                        gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 409, 27);
                    }
gm_lb58:;
                    {
                        void * t534 = gm_l0;
                        gm_t88rcucg1b7uk t535 = gm_l60;
                        uint64_t t536 = gm_l4;
                        gm_tkaapcii86udk t537 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&gm_l54));
                        gm_f_place_reloc_blfij5d((void *)&gm_l103, (void *)NULL, cx, NULL, t534, &t537, t535, t536);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t538 = (uint8_t)!((((uint8_t *)&gm_l103))[0] != 0);
                    if (t538) {
                    } else {
                        gm_t08olq97rscn3 t539 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l103) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t539);
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&F.l61), (((uint8_t *)&gm_l103) + 8), 40);
                    }
                    {
                        void * t540 = gm_l5;
                        gm_b0_1 t541 = gm_f_push_vgtfcjf((void *)NULL, cx, NULL, t540, &(*(gm_tolo0a0gi7j55 *)((uint8_t *)&F.l61)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memset(&gm_l70, 0, sizeof gm_l70);
                        ((uint8_t *)&gm_l70)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l70 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb57:;
            }
            {
                {
                    uint8_t t542 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t543 = (uint8_t)(t542 == ((uint8_t)5ULL));
                    if (!t543) {
                        goto gm_lb67;
                    }
                    {
                        memmove(((uint8_t *)&gm_l62), (((uint8_t *)&F.l1) + 16), 24);
                    }
                    uint64_t t544 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 16) + 24));
                    gm_l63 = t544;
                    {
                        {
                            {
                                void * t545 = gm_l0;
                                void * t546 = (void *)(((uint8_t *)t545) + 8);
                                gm_t88rcucg1b7uk t547 = gm_l2;
                                gm_f_kind_ghvav22((void *)&gm_l105, t546, GM_CONV(gm_csguankko4lmhd, t547));
                            }
                            uint8_t t548 = GM_LD(uint8_t, (((uint8_t *)&gm_l105) + 0));
                            uint8_t t549 = (uint8_t)(t548 == ((uint8_t)10ULL));
                            if (!t549) {
                                goto gm_lb69;
                            }
                            gm_t88rcucg1b7uk t550 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l105) + 8) + 4));
                            gm_l64 = t550;
                            void * t551 = gm_l0;
                            uint64_t t552 = GM_LD(uint64_t, ((((uint8_t *)t551) + 8) + 8));
                            gm_l65 = t552;
                            uint64_t t553 = gm_l63;
                            uint8_t t554 = (t553 > ((uint64_t)0ULL));
                            if (t554) {
                                gm_l106 = ((uint8_t)1);
                            } else {
                                uint64_t t555 = GM_LD(uint64_t, ((((uint8_t *)&gm_l62) + 8) + 8));
                                uint8_t t556 = (t555 > ((uint64_t)0ULL));
                                gm_l106 = t556;
                            }
                            uint8_t t557 = gm_l106;
                            if (t557) {
                                {
                                    void * t558 = gm_l0;
                                    gm_t88rcucg1b7uk t559 = gm_l64;
                                    uint64_t t560 = gm_l4;
                                    gm_tkaapcii86udk t561 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&gm_l62));
                                    gm_f_place_reloc_blfij5d((void *)&gm_l107, (void *)NULL, cx, NULL, t558, &t561, t559, t560);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t562 = (uint8_t)!((((uint8_t *)&gm_l107))[0] != 0);
                                if (t562) {
                                } else {
                                    gm_t08olq97rscn3 t563 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l107) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t563);
                                    goto gm_fdone;
                                }
                                {
                                    memmove(((uint8_t *)&F.l66), (((uint8_t *)&gm_l107) + 8), 40);
                                }
                                {
                                    void * t564 = gm_l5;
                                    gm_b0_1 t565 = gm_f_push_vgtfcjf((void *)NULL, cx, NULL, t564, &(*(gm_tolo0a0gi7j55 *)((uint8_t *)&F.l66)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                            }
                            void * t566 = gm_l0;
                            gm_b16_8 t567 = gm_l3;
                            uint64_t t568 = gm_l4;
                            uint64_t t569 = gm_l65;
                            uint64_t r570; bool o571 = __builtin_add_overflow(t568, t569, &r570);
                            if (o571) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 429, 30);
                            uint64_t t572 = r570;
                            uint64_t t573 = gm_l63;
                            unsigned __int128 t574 = (unsigned __int128)t573;
                            uint64_t t575 = gm_l65;
                            gm_f_store_int_mfkaqk5(t566, t567, t572, t574, t575);
                            {
                                memset(&gm_l104, 0, sizeof gm_l104);
                                ((uint8_t *)&gm_l104)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l104 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb68;
                        }
gm_lb69:;
                        {
                            gm_tl874t2atnlh3 t576 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            gm_b16_8 t577;
                            GM_ST(void *, (uint8_t *)&t577, (void *)(gm_svlcdvcv2bp94));
                            GM_ST(uintptr_t, (uint8_t *)&t577 + 8, (uintptr_t)(23));
                            gm_t08olq97rscn3 t578;
                            gm_f_unsupported_531q51r((void *)&t578, (void *)NULL, cx, NULL, t576, t577);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t578);
                            goto gm_fdone;
                        }
                        gm_l104 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb68:;
                    {
                        memmove(((uint8_t *)&gm_l70), ((uint8_t *)&gm_l104), 40);
                    }
                    goto gm_lb1;
                }
gm_lb67:;
            }
            {
                {
                    uint8_t t579 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t580 = (uint8_t)(t579 == ((uint8_t)11ULL));
                    if (!t580) {
                        goto gm_lb70;
                    }
                    uint32_t t581 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                    gm_l67 = t581;
                    void * t582 = gm_l0;
                    uint32_t t583 = gm_l67;
                    gm_b0_1 t584 = gm_f_queue_cd51r8c((void *)NULL, cx, NULL, t582, t583);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t585 = gm_l0;
                        void * t586 = (void *)(((uint8_t *)t585) + 8);
                        gm_t88rcucg1b7uk t587 = gm_l2;
                        gm_f_kind_ghvav22((void *)&gm_l109, t586, GM_CONV(gm_csguankko4lmhd, t587));
                    }
                    {
                        {
                            uint8_t t588 = GM_LD(uint8_t, (((uint8_t *)&gm_l109) + 0));
                            uint8_t t589 = (uint8_t)(t588 == ((uint8_t)16ULL));
                            if (!t589) {
                                goto gm_lb72;
                            }
                            gm_l108 = ((uint8_t)0);
                            goto gm_lb71;
                        }
gm_lb72:;
                        {
                            uint8_t t590 = GM_LD(uint8_t, (((uint8_t *)&gm_l109) + 0));
                            uint8_t t591 = (uint8_t)(t590 == ((uint8_t)13ULL));
                            if (!t591) {
                                goto gm_lb73;
                            }
                            gm_l108 = ((uint8_t)0);
                            goto gm_lb71;
                        }
gm_lb73:;
                        {
                            gm_l108 = ((uint8_t)1);
                            goto gm_lb71;
                        }
gm_lb74:;
                        gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 433, 16);
                    }
gm_lb71:;
                    uint8_t t592 = gm_l108;
                    if (t592) {
                        gm_tl874t2atnlh3 t593 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                        gm_b16_8 t594;
                        GM_ST(void *, (uint8_t *)&t594, (void *)(gm_sbe7f0bkvca75));
                        GM_ST(uintptr_t, (uint8_t *)&t594 + 8, (uintptr_t)(42));
                        gm_t08olq97rscn3 t595;
                        gm_f_unsupported_531q51r((void *)&t595, (void *)NULL, cx, NULL, t593, t594);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t595);
                        goto gm_fdone;
                    }
                    void * t596 = gm_l0;
                    uint32_t t597 = gm_l67;
                    uint8_t t598 = gm_f_is_plain_qr08i40((void *)NULL, cx, NULL, t596, t597);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t598) {
                        void * t599 = gm_l0;
                        gm_t88rcucg1b7uk t600 = gm_l2;
                        uint8_t t601 = gm_f_fn_ptr_type_plain_bi8eu4l((void *)NULL, cx, NULL, t599, t600);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t602 = (uint8_t)!t601;
                        gm_l110 = t602;
                    } else {
                        gm_l110 = ((uint8_t)0);
                    }
                    uint8_t t603 = gm_l110;
                    gm_l68 = t603;
                    uint8_t t604 = gm_l68;
                    if (t604) {
                        void * t605 = gm_l0;
                        uint32_t t606 = gm_l67;
                        gm_b16_8 t607 = gm_f_addr_name_g5lrlt3((void *)NULL, cx, NULL, t605, t606);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t608;
                        GM_ST(gm_b16_8, ((uint8_t *)&t608 + 0), t607);
                        gm_b16_8 t609 = gm_f_format_8sjjbd9((void *)NULL, cx, NULL, t608);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t610 = GM_LD(gm_b16_8, ((uint8_t *)&t609));
                        gm_l69 = t610;
                    } else {
                        void * t611 = gm_l0;
                        uint32_t t612 = gm_l67;
                        gm_b16_8 t613 = gm_f_addr_name_g5lrlt3((void *)NULL, cx, NULL, t611, t612);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t614;
                        GM_ST(gm_b16_8, ((uint8_t *)&t614 + 0), t613);
                        gm_b16_8 t615 = gm_f_format_be3fee1((void *)NULL, cx, NULL, t614);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t616 = GM_LD(gm_b16_8, ((uint8_t *)&t615));
                        gm_l69 = t616;
                    }
                    {
                        void * t617 = gm_l5;
                        uint64_t t618 = gm_l4;
                        gm_b16_8 t619 = gm_l69;
                        uint8_t t620 = gm_l68;
                        uint8_t t621 = (uint8_t)!t620;
                        gm_tolo0a0gi7j55 t622;
                        GM_ST(uint8_t, (uint8_t *)&t622 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&t622 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&t622 + 36, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t622 + 0), t618);
                        GM_ST(gm_b16_8, ((uint8_t *)&t622 + 8), t619);
                        GM_ST(uint64_t, ((uint8_t *)&t622 + 24), ((uint64_t)0ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t622 + 32), t621);
                        gm_b0_1 t623 = gm_f_push_vgtfcjf((void *)NULL, cx, NULL, t617, &t622);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memset(&gm_l70, 0, sizeof gm_l70);
                        ((uint8_t *)&gm_l70)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l70 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb70:;
            }
            {
                {
                    {
                        {
                            uint8_t t624 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t625 = (uint8_t)(t624 == ((uint8_t)12ULL));
                            if (!t625) {
                                goto gm_lb77;
                            }
                            goto gm_lb76;
                        }
gm_lb77:;
                        {
                            uint8_t t626 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t627 = (uint8_t)(t626 == ((uint8_t)13ULL));
                            if (!t627) {
                                goto gm_lb78;
                            }
                            goto gm_lb76;
                        }
gm_lb78:;
                        goto gm_lb75;
                    }
gm_lb76:;
                    {
                        gm_tl874t2atnlh3 t628 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                        gm_b16_8 t629;
                        GM_ST(void *, (uint8_t *)&t629, (void *)(gm_sbbavs945cjhp));
                        GM_ST(uintptr_t, (uint8_t *)&t629 + 8, (uintptr_t)(31));
                        gm_t08olq97rscn3 t630;
                        gm_f_unsupported_531q51r((void *)&t630, (void *)NULL, cx, NULL, t628, t629);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l70 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l70 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l70 + 4, 0);
                        ((uint8_t *)&gm_l70)[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&gm_l70 + 8), t630);
                    }
                    goto gm_lb1;
                }
gm_lb75:;
                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 339, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l70), 40);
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
__attribute__((aligned(4))) void gm_f_value_bytes_qm8egmj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, uint64_t a4, void * a5) {
    struct gm_fr_value_bytes_qm8egmj F;
    void * gm_l0; /* g */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_b16_8 gm_l3; /* out */
    uint64_t gm_l4; /* off */
    void * gm_l5; /* relocs */
    unsigned __int128 gm_l6; /* bits */
    uint64_t gm_l7; /* n */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* k */
    uint64_t gm_l11; /* at */
    double gm_l12; /* x */
    uint8_t gm_l13; /* b */
    void * gm_l14; /* x */
    gm_t88rcucg1b7uk gm_l15; /* inner */
    void * gm_l16; /* x */
    gm_t88rcucg1b7uk gm_l17; /* ok */
    gm_b16_8 gm_l18; /* offs */
    void * gm_l19; /* x */
    gm_t88rcucg1b7uk gm_l20; /* err */
    gm_b16_8 gm_l21; /* offs */
    uint32_t gm_l22; /* index */
    void * gm_l23; /* payload */
    uint32_t gm_l24; /* id */
    gm_t88rcucg1b7uk gm_l25; /* tag_ty */
    gm_b16_8 gm_l26; /* variants */
    gm_b16_8 gm_l28; /* offs */
    __int128 gm_l29; /* tag */
    void * gm_l30; /* x */
    gm_t88rcucg1b7uk gm_l31; /* pt */
    void * gm_l32; /* a */
    gm_t88rcucg1b7uk gm_l33; /* elem */
    uint64_t gm_l34; /* esz */
    gm_b16_8 gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* k */
    gm_b16_8 gm_l39; /* elems */
    gm_b16_8 gm_l40; /* offs */
    gm_b16_8 gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    uint64_t gm_l43; /* k */
    uint32_t gm_l45; /* id */
    gm_t88rcucg1b7uk gm_l47; /* u */
    unsigned __int128 gm_l48; /* raw */
    gm_b16_8 gm_l49; /* offs */
    gm_b16_8 gm_l50; /* <tmp> */
    uint64_t gm_l51; /* <tmp> */
    uint64_t gm_l52; /* k */
    gm_tkaapcii86udk gm_l54; /* pl */
    gm_t88rcucg1b7uk gm_l55; /* p */
    gm_t88rcucg1b7uk gm_l56; /* p */
    gm_t88rcucg1b7uk gm_l57; /* inner */
    gm_t88rcucg1b7uk gm_l58; /* p */
    gm_t88rcucg1b7uk gm_l59; /* p */
    gm_t88rcucg1b7uk gm_l60; /* pointee */
    gm_tkaapcii86udk gm_l62; /* start */
    uint64_t gm_l63; /* len */
    gm_t88rcucg1b7uk gm_l64; /* elem */
    uint64_t gm_l65; /* p */
    uint32_t gm_l67; /* f */
    uint8_t gm_l68; /* tagged */
    gm_b16_8 gm_l69; /* target */
    GM_STACK_CHECK(&F, 7111u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tqgtd5gtgj65s gm_l70;
    gm_tqgtd5gtgj65s gm_l71;
    gm_tlehlk3mrhb8h gm_l72;
    uint8_t gm_l73;
    gm_tqgtd5gtgj65s gm_l74;
    gm_tlehlk3mrhb8h gm_l75;
    gm_tqgtd5gtgj65s gm_l76;
    gm_b16_8 gm_l77;
    gm_tqgtd5gtgj65s gm_l78;
    gm_tlehlk3mrhb8h gm_l79;
    gm_tqgtd5gtgj65s gm_l80;
    gm_tqgtd5gtgj65s gm_l81;
    gm_tlehlk3mrhb8h gm_l82;
    gm_tqgtd5gtgj65s gm_l83;
    gm_tqgtd5gtgj65s gm_l84;
    gm_tlehlk3mrhb8h gm_l85;
    gm_tqgtd5gtgj65s gm_l86;
    gm_ta24rd13gupia gm_l87;
    gm_tqgtd5gtgj65s gm_l88;
    gm_tqgtd5gtgj65s gm_l89;
    gm_tqgtd5gtgj65s gm_l90;
    gm_tlehlk3mrhb8h gm_l91;
    gm_thf8as07kj3uj gm_l92;
    gm_tqgtd5gtgj65s gm_l93;
    gm_thf8as07kj3uj gm_l94;
    gm_tqgtd5gtgj65s gm_l95;
    gm_tqgtd5gtgj65s gm_l96;
    gm_t3d480iurj7vi gm_l97;
    gm_thf8as07kj3uj gm_l98;
    gm_tqgtd5gtgj65s gm_l99;
    gm_tlehlk3mrhb8h gm_l100;
    gm_t88rcucg1b7uk gm_l101;
    gm_tlehlk3mrhb8h gm_l102;
    gm_t6gmaa61uhmt2 gm_l103;
    gm_tqgtd5gtgj65s gm_l104;
    gm_tlehlk3mrhb8h gm_l105;
    uint8_t gm_l106;
    gm_t6gmaa61uhmt2 gm_l107;
    uint8_t gm_l108;
    gm_tlehlk3mrhb8h gm_l109;
    uint8_t gm_l110;
    {
        {
            {
                {
                    uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t81 = (uint8_t)(t80 == ((uint8_t)0ULL));
                    if (!t81) {
                        goto gm_lb2;
                    }
                    unsigned __int128 t82 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
                    gm_l6 = t82;
                    void * t83 = gm_l0;
                    void * t84 = (void *)(((uint8_t *)t83) + 8);
                    gm_t88rcucg1b7uk t85 = gm_l2;
                    uint64_t t86 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t84, t85);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l7 = t86;
                    gm_l9 = ((uint64_t)0ULL);
                    uint64_t t87 = gm_l7;
                    gm_l8 = t87;
                    {
                        for (;;) {
                            uint64_t t88 = gm_l9;
                            uint64_t t89 = gm_l8;
                            uint8_t t90 = (t88 < t89);
                            if (!t90) {
                                goto gm_lb3;
                            }
                            {
                                {
                                    {
                                        uint64_t t91 = gm_l9;
                                        gm_l10 = t91;
                                        void * t92 = gm_l0;
                                        uint8_t t93 = GM_LD(uint8_t, (((((uint8_t *)t92) + 8) + 8) + 8));
                                        if (t93) {
                                            uint64_t t94 = gm_l10;
                                            gm_l11 = t94;
                                        } else {
                                            uint64_t t95 = gm_l7;
                                            uint64_t x98 = t95;
                                            uint64_t r96 = (uint64_t)(x98 - ((uint64_t)1ULL)); bool o97 = r96 > x98;
                                            if (o97) gm_trap("integer overflow in `-`", gm_srcuro7l7pd15c2, 343, 66);
                                            uint64_t t99 = r96;
                                            uint64_t t100 = gm_l10;
                                            uint64_t x103 = t99;
                                            uint64_t r101 = (uint64_t)(x103 - t100); bool o102 = r101 > x103;
                                            if (o102) gm_trap("integer overflow in `-`", gm_srcuro7l7pd15c2, 343, 66);
                                            uint64_t t104 = r101;
                                            gm_l11 = t104;
                                        }
                                        void * t105 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                        uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        uint64_t t107 = gm_l4;
                                        uint64_t t108 = gm_l11;
                                        uint64_t r109; bool o110 = __builtin_add_overflow(t107, t108, &r109);
                                        if (o110) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 344, 22);
                                        uint64_t t111 = r109;
                                        uint64_t t112 = (uint64_t)t111;
                                        if ((uintptr_t)t112 >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)t112, t106, gm_srcuro7l7pd15c2, 344, 17);
                                        unsigned __int128 t113 = gm_l6;
                                        uint64_t t114 = gm_l10;
                                        uint64_t r115; bool o116 = __builtin_mul_overflow(((uint64_t)8ULL), t114, &r115);
                                        if (o116) gm_trap("integer overflow in `*`", gm_srcuro7l7pd15c2, 344, 61);
                                        uint64_t t117 = r115;
                                        unsigned __int128 t118 = (unsigned __int128)t117;
                                        unsigned __int128 n119 = (unsigned __int128)t118;
                                        if (n119 >= 128) gm_trap_shift((uint64_t)n119, "u128", gm_srcuro7l7pd15c2, 344, 48);
                                        unsigned __int128 t120 = (unsigned __int128)(t113 >> (int)n119);
                                        uint8_t t121 = (uint8_t)t120;
                                        GM_ST(uint8_t, (((uint8_t *)t105) + (uintptr_t)t112 * 1), t121);
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 342, 13);
                                }
gm_lb6:;
                            }
gm_lb5:;
                            uint64_t t122 = gm_l9;
                            uint64_t t123 = (uint64_t)((uint64_t)t122 + (uint64_t)((uint64_t)1ULL));
                            gm_l9 = t123;
                        }
                    }
gm_lb3:;
                    memset(&gm_l70, 0, sizeof gm_l70);
                    ((uint8_t *)&gm_l70)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l70 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)1ULL));
                    if (!t125) {
                        goto gm_lb8;
                    }
                    double t126 = GM_LD(double, (((uint8_t *)&F.l1) + 16));
                    gm_l12 = t126;
                    {
                        void * t127 = gm_l0;
                        void * t128 = (void *)(((uint8_t *)t127) + 8);
                        gm_t88rcucg1b7uk t129 = gm_l2;
                        gm_f_kind_ghvav22((void *)&gm_l72, t128, GM_CONV(gm_csguankko4lmhd, t129));
                    }
                    {
                        {
                            uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)&gm_l72) + 0));
                            uint8_t t131 = (uint8_t)(t130 == ((uint8_t)3ULL));
                            if (!t131) {
                                goto gm_lb10;
                            }
                            uint16_t t132 = GM_LD(uint16_t, (((uint8_t *)&gm_l72) + 8));
                            uint8_t t133 = ((t132 == ((uint16_t)64ULL)));
                            if (!t133) {
                                goto gm_lb10;
                            }
                            void * t134 = gm_l0;
                            gm_b16_8 t135 = gm_l3;
                            uint64_t t136 = gm_l4;
                            double t137 = gm_l12;
                            uint64_t t138;
                            memset(&t138, 0, sizeof t138); memcpy(&t138, ((uint8_t *)&t137), sizeof t138 < 8 ? sizeof t138 : 8);
                            unsigned __int128 t139 = (unsigned __int128)t138;
                            gm_f_store_int_mfkaqk5(t134, t135, t136, t139, ((uint64_t)8ULL));
                            memset(&gm_l71, 0, sizeof gm_l71);
                            ((uint8_t *)&gm_l71)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l71 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb9;
                        }
gm_lb10:;
                        {
                            uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&gm_l72) + 0));
                            uint8_t t141 = (uint8_t)(t140 == ((uint8_t)3ULL));
                            if (!t141) {
                                goto gm_lb11;
                            }
                            uint16_t t142 = GM_LD(uint16_t, (((uint8_t *)&gm_l72) + 8));
                            uint8_t t143 = ((t142 == ((uint16_t)32ULL)));
                            if (!t143) {
                                goto gm_lb11;
                            }
                            void * t144 = gm_l0;
                            gm_b16_8 t145 = gm_l3;
                            uint64_t t146 = gm_l4;
                            double t147 = gm_l12;
                            float t148 = (float)((double)t147);
                            uint32_t t149;
                            memset(&t149, 0, sizeof t149); memcpy(&t149, ((uint8_t *)&t148), sizeof t149 < 4 ? sizeof t149 : 4);
                            unsigned __int128 t150 = (unsigned __int128)t149;
                            gm_f_store_int_mfkaqk5(t144, t145, t146, t150, ((uint64_t)4ULL));
                            memset(&gm_l71, 0, sizeof gm_l71);
                            ((uint8_t *)&gm_l71)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l71 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb9;
                        }
gm_lb11:;
                        {
                            {
                                gm_tl874t2atnlh3 t151 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                gm_b16_8 t152;
                                GM_ST(void *, (uint8_t *)&t152, (void *)(gm_skff6pclobvnu));
                                GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(39));
                                gm_t08olq97rscn3 t153;
                                gm_f_unsupported_531q51r_sso7d0d((void *)&t153, (void *)NULL, cx, NULL, t151, t152);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&gm_l71 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l71 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l71 + 4, 0);
                                ((uint8_t *)&gm_l71)[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&gm_l71 + 8), t153);
                            }
                            goto gm_lb9;
                        }
gm_lb12:;
                        gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 348, 13);
                    }
gm_lb9:;
                    {
                        memmove(((uint8_t *)&gm_l70), ((uint8_t *)&gm_l71), 40);
                    }
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t155 = (uint8_t)(t154 == ((uint8_t)2ULL));
                    if (!t155) {
                        goto gm_lb13;
                    }
                    uint8_t t156 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 16));
                    gm_l13 = t156;
                    void * t157 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t159 = gm_l4;
                    uint64_t t160 = (uint64_t)t159;
                    if ((uintptr_t)t160 >= (uintptr_t)(t158)) gm_trap_index((uintptr_t)t160, t158, gm_srcuro7l7pd15c2, 354, 23);
                    uint8_t t161 = gm_l13;
                    if (t161) {
                        gm_l73 = ((uint8_t)1ULL);
                    } else {
                        gm_l73 = ((uint8_t)0ULL);
                    }
                    uint8_t t162 = gm_l73;
                    GM_ST(uint8_t, (((uint8_t *)t157) + (uintptr_t)t160 * 1), t162);
                    memset(&gm_l70, 0, sizeof gm_l70);
                    ((uint8_t *)&gm_l70)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l70 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb13:;
                {
                    uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t164 = (uint8_t)(t163 == ((uint8_t)6ULL));
                    if (!t164) {
                        goto gm_lb14;
                    }
                    memset(&gm_l70, 0, sizeof gm_l70);
                    ((uint8_t *)&gm_l70)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l70 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    uint8_t t165 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t166 = (uint8_t)(t165 == ((uint8_t)7ULL));
                    if (!t166) {
                        goto gm_lb15;
                    }
                    void * t167 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l14 = t167;
                    {
                        {
                            {
                                void * t168 = gm_l0;
                                void * t169 = (void *)(((uint8_t *)t168) + 8);
                                gm_t88rcucg1b7uk t170 = gm_l2;
                                gm_f_kind_ghvav22((void *)&gm_l75, t169, GM_CONV(gm_csguankko4lmhd, t170));
                            }
                            uint8_t t171 = GM_LD(uint8_t, (((uint8_t *)&gm_l75) + 0));
                            uint8_t t172 = (uint8_t)(t171 == ((uint8_t)13ULL));
                            if (!t172) {
                                goto gm_lb17;
                            }
                            gm_t88rcucg1b7uk t173 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l75) + 8));
                            gm_l15 = t173;
                            {
                                void * t174 = gm_l0;
                                void * t175 = gm_l14;
                                gm_t88rcucg1b7uk t176 = gm_l15;
                                gm_b16_8 t177 = gm_l3;
                                uint64_t t178 = gm_l4;
                                void * t179 = gm_l5;
                                gm_t6evimt84lndq t180 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t175));
                                gm_f_value_bytes_qm8egmj_sso7d0d((void *)&gm_l76, (void *)NULL, cx, NULL, t174, &t180, t176, t177, t178, t179);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t181 = (uint8_t)!((((uint8_t *)&gm_l76))[0] != 0);
                            if (t181) {
                            } else {
                                gm_t08olq97rscn3 t182 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l76) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t182);
                                goto gm_fdone;
                            }
                            void * t183 = gm_l0;
                            void * t184 = GM_LD(void *, ((uint8_t *)t183));
                            void * t185 = GM_LD(void *, ((uint8_t *)t184));
                            gm_t88rcucg1b7uk t186 = gm_l15;
                            uint8_t t187 = gm_f_nullable_pointer_7qfmn6o(t185, GM_CONV(gm_csguankko4lmhd, t186));
                            uint8_t t188 = (uint8_t)!t187;
                            if (t188) {
                                void * t189 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t191 = gm_l4;
                                void * t192 = gm_l0;
                                void * t193 = (void *)(((uint8_t *)t192) + 8);
                                gm_t88rcucg1b7uk t194 = gm_l2;
                                gm_b16_8 t195 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t193, t194);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l77 = t195;
                                void * t196 = GM_LD(void *, ((uint8_t *)&gm_l77));
                                uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l77) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t197)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t197, gm_srcuro7l7pd15c2, 359, 67);
                                uint64_t t198 = GM_LD(uint64_t, (((uint8_t *)t196) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r199; bool o200 = __builtin_add_overflow(t191, t198, &r199);
                                if (o200) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 359, 61);
                                uint64_t t201 = r199;
                                uint64_t t202 = (uint64_t)t201;
                                if ((uintptr_t)t202 >= (uintptr_t)(t190)) gm_trap_index((uintptr_t)t202, t190, gm_srcuro7l7pd15c2, 359, 56);
                                GM_ST(uint8_t, (((uint8_t *)t189) + (uintptr_t)t202 * 1), ((uint8_t)1ULL));
                            }
                            {
                                memset(&gm_l74, 0, sizeof gm_l74);
                                ((uint8_t *)&gm_l74)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l74 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            gm_tl874t2atnlh3 t203 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            gm_b16_8 t204;
                            GM_ST(void *, (uint8_t *)&t204, (void *)(gm_sg1uf2uigo01q));
                            GM_ST(uintptr_t, (uint8_t *)&t204 + 8, (uintptr_t)(26));
                            gm_t08olq97rscn3 t205;
                            gm_f_unsupported_531q51r_sso7d0d((void *)&t205, (void *)NULL, cx, NULL, t203, t204);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t205);
                            goto gm_fdone;
                        }
                        gm_l74 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb16:;
                    memmove(((uint8_t *)&gm_l70), ((uint8_t *)&gm_l74), 40);
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t206 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t207 = (uint8_t)(t206 == ((uint8_t)8ULL));
                    if (!t207) {
                        goto gm_lb18;
                    }
                    void * t208 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l16 = t208;
                    {
                        {
                            {
                                void * t209 = gm_l0;
                                void * t210 = (void *)(((uint8_t *)t209) + 8);
                                gm_t88rcucg1b7uk t211 = gm_l2;
                                gm_f_kind_ghvav22((void *)&gm_l79, t210, GM_CONV(gm_csguankko4lmhd, t211));
                            }
                            uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&gm_l79) + 0));
                            uint8_t t213 = (uint8_t)(t212 == ((uint8_t)14ULL));
                            if (!t213) {
                                goto gm_lb20;
                            }
                            gm_t88rcucg1b7uk t214 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l79) + 8) + 4));
                            gm_l17 = t214;
                            void * t215 = gm_l0;
                            void * t216 = (void *)(((uint8_t *)t215) + 8);
                            gm_t88rcucg1b7uk t217 = gm_l2;
                            gm_b16_8 t218 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t216, t217);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l18 = t218;
                            {
                                void * t219 = gm_l0;
                                void * t220 = gm_l16;
                                gm_t88rcucg1b7uk t221 = gm_l17;
                                gm_b16_8 t222 = gm_l3;
                                uint64_t t223 = gm_l4;
                                void * t224 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                uint64_t t225 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t225)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t225, gm_srcuro7l7pd15c2, 364, 50);
                                uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)t224) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r227; bool o228 = __builtin_add_overflow(t223, t226, &r227);
                                if (o228) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 364, 44);
                                uint64_t t229 = r227;
                                void * t230 = gm_l5;
                                gm_t6evimt84lndq t231 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t220));
                                gm_f_value_bytes_qm8egmj_sso7d0d((void *)&gm_l80, (void *)NULL, cx, NULL, t219, &t231, t221, t222, t229, t230);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t232 = (uint8_t)!((((uint8_t *)&gm_l80))[0] != 0);
                            if (t232) {
                            } else {
                                gm_t08olq97rscn3 t233 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l80) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t233);
                                goto gm_fdone;
                            }
                            {
                                memset(&gm_l78, 0, sizeof gm_l78);
                                ((uint8_t *)&gm_l78)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l78 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb19;
                        }
gm_lb20:;
                        {
                            gm_tl874t2atnlh3 t234 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            gm_b16_8 t235;
                            GM_ST(void *, (uint8_t *)&t235, (void *)(gm_sb8jvk2vbau9p));
                            GM_ST(uintptr_t, (uint8_t *)&t235 + 8, (uintptr_t)(24));
                            gm_t08olq97rscn3 t236;
                            gm_f_unsupported_531q51r_sso7d0d((void *)&t236, (void *)NULL, cx, NULL, t234, t235);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t236);
                            goto gm_fdone;
                        }
                        gm_l78 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb19:;
                    memmove(((uint8_t *)&gm_l70), ((uint8_t *)&gm_l78), 40);
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    uint8_t t237 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t238 = (uint8_t)(t237 == ((uint8_t)9ULL));
                    if (!t238) {
                        goto gm_lb21;
                    }
                    void * t239 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                    gm_l19 = t239;
                    {
                        {
                            {
                                void * t240 = gm_l0;
                                void * t241 = (void *)(((uint8_t *)t240) + 8);
                                gm_t88rcucg1b7uk t242 = gm_l2;
                                gm_f_kind_ghvav22((void *)&gm_l82, t241, GM_CONV(gm_csguankko4lmhd, t242));
                            }
                            uint8_t t243 = GM_LD(uint8_t, (((uint8_t *)&gm_l82) + 0));
                            uint8_t t244 = (uint8_t)(t243 == ((uint8_t)14ULL));
                            if (!t244) {
                                goto gm_lb23;
                            }
                            gm_t88rcucg1b7uk t245 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l82) + 8));
                            gm_l20 = t245;
                            void * t246 = gm_l0;
                            void * t247 = (void *)(((uint8_t *)t246) + 8);
                            gm_t88rcucg1b7uk t248 = gm_l2;
                            gm_b16_8 t249 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t247, t248);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l21 = t249;
                            void * t250 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t252 = gm_l4;
                            void * t253 = GM_LD(void *, ((uint8_t *)&gm_l21));
                            uint64_t t254 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t254)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t254, gm_srcuro7l7pd15c2, 369, 24);
                            uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)t253) + (uintptr_t)((uint64_t)0ULL) * 8));
                            uint64_t r256; bool o257 = __builtin_add_overflow(t252, t255, &r256);
                            if (o257) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 369, 18);
                            uint64_t t258 = r256;
                            uint64_t t259 = (uint64_t)t258;
                            if ((uintptr_t)t259 >= (uintptr_t)(t251)) gm_trap_index((uintptr_t)t259, t251, gm_srcuro7l7pd15c2, 369, 13);
                            GM_ST(uint8_t, (((uint8_t *)t250) + (uintptr_t)t259 * 1), ((uint8_t)1ULL));
                            {
                                void * t260 = gm_l0;
                                void * t261 = gm_l19;
                                gm_t88rcucg1b7uk t262 = gm_l20;
                                gm_b16_8 t263 = gm_l3;
                                uint64_t t264 = gm_l4;
                                void * t265 = GM_LD(void *, ((uint8_t *)&gm_l21));
                                uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t266)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t266, gm_srcuro7l7pd15c2, 370, 51);
                                uint64_t t267 = GM_LD(uint64_t, (((uint8_t *)t265) + (uintptr_t)((uint64_t)1ULL) * 8));
                                uint64_t r268; bool o269 = __builtin_add_overflow(t264, t267, &r268);
                                if (o269) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 370, 45);
                                uint64_t t270 = r268;
                                void * t271 = gm_l5;
                                gm_t6evimt84lndq t272 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t261));
                                gm_f_value_bytes_qm8egmj_sso7d0d((void *)&gm_l83, (void *)NULL, cx, NULL, t260, &t272, t262, t263, t270, t271);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t273 = (uint8_t)!((((uint8_t *)&gm_l83))[0] != 0);
                            if (t273) {
                            } else {
                                gm_t08olq97rscn3 t274 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l83) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t274);
                                goto gm_fdone;
                            }
                            {
                                memset(&gm_l81, 0, sizeof gm_l81);
                                ((uint8_t *)&gm_l81)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l81 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb22;
                        }
gm_lb23:;
                        {
                            gm_tl874t2atnlh3 t275 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            gm_b16_8 t276;
                            GM_ST(void *, (uint8_t *)&t276, (void *)(gm_sb8jvk2vbau9p));
                            GM_ST(uintptr_t, (uint8_t *)&t276 + 8, (uintptr_t)(24));
                            gm_t08olq97rscn3 t277;
                            gm_f_unsupported_531q51r_sso7d0d((void *)&t277, (void *)NULL, cx, NULL, t275, t276);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t277);
                            goto gm_fdone;
                        }
                        gm_l81 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb22:;
                    memmove(((uint8_t *)&gm_l70), ((uint8_t *)&gm_l81), 40);
                    goto gm_lb1;
                }
gm_lb21:;
            }
            {
                {
                    uint8_t t278 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t279 = (uint8_t)(t278 == ((uint8_t)10ULL));
                    if (!t279) {
                        goto gm_lb24;
                    }
                    uint32_t t280 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                    gm_l22 = t280;
                    void * t281 = GM_LD(void *, ((((uint8_t *)&F.l1) + 16) + 8));
                    gm_l23 = t281;
                    {
                        {
                            {
                                void * t282 = gm_l0;
                                void * t283 = (void *)(((uint8_t *)t282) + 8);
                                gm_t88rcucg1b7uk t284 = gm_l2;
                                gm_f_kind_ghvav22((void *)&gm_l85, t283, GM_CONV(gm_csguankko4lmhd, t284));
                            }
                            uint8_t t285 = GM_LD(uint8_t, (((uint8_t *)&gm_l85) + 0));
                            uint8_t t286 = (uint8_t)(t285 == ((uint8_t)17ULL));
                            if (!t286) {
                                goto gm_lb26;
                            }
                            uint32_t t287 = GM_LD(uint32_t, (((uint8_t *)&gm_l85) + 8));
                            gm_l24 = t287;
                            {
                                {
                                    void * t288 = gm_l0;
                                    void * t289 = GM_LD(void *, ((uint8_t *)t288));
                                    uint32_t t290 = gm_l24;
                                    void * t291 = gm_f_adt_r1a98jq(t289, t290);
                                    uint8_t t292 = GM_LD(uint8_t, ((((uint8_t *)t291) + 24) + 0));
                                    uint8_t t293 = (uint8_t)(t292 == ((uint8_t)1ULL));
                                    if (!t293) {
                                        goto gm_lb28;
                                    }
                                    gm_t88rcucg1b7uk t294 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t291) + 24) + 8));
                                    gm_l25 = t294;
                                    gm_b16_8 t295 = GM_LD(gm_b16_8, (((((uint8_t *)t291) + 24) + 8) + 8));
                                    gm_l26 = t295;
                                    {
                                        void * t296 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                        uint64_t t297 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                        uint32_t t298 = gm_l22;
                                        uint64_t t299 = (uint64_t)t298;
                                        if ((uintptr_t)t299 >= (uintptr_t)(t297)) gm_trap_index((uintptr_t)t299, t297, gm_srcuro7l7pd15c2, 375, 19);
                                        memmove(((uint8_t *)&F.l27), (((uint8_t *)t296) + (uintptr_t)t299 * 72), 72);
                                    }
                                    void * t300 = gm_l0;
                                    void * t301 = (void *)(((uint8_t *)t300) + 8);
                                    gm_t88rcucg1b7uk t302 = gm_l2;
                                    gm_b16_8 t303 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t301, t302);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l28 = t303;
                                    {
                                        gm_tbil905j7kv47 t304 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l27) + 24));
                                        gm_f_to_i128_o7ud1ue((void *)&gm_l87, &t304);
                                    }
                                    uint8_t t305 = (uint8_t)((((uint8_t *)&gm_l87))[16] != 0);
                                    if (t305) {
                                        __int128 t306 = GM_LD(__int128, ((uint8_t *)&gm_l87));
                                        gm_l29 = t306;
                                    } else {
                                        gm_l29 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                    }
                                    {
                                        void * t307 = gm_l0;
                                        __int128 t308 = gm_l29;
                                        if (!((__int128)(t308) >= ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) && ((__int128)(t308) < 0 || (unsigned __int128)(t308) <= (((unsigned __int128)18446744073709551615ULL << 64) | 18446744073709551615ULL)))) gm_trap("integer conversion out of range", gm_srcuro7l7pd15c2, 378, 41);
                                        unsigned __int128 t309 = (unsigned __int128)t308;
                                        gm_t88rcucg1b7uk t310 = gm_l25;
                                        gm_b16_8 t311 = gm_l3;
                                        uint64_t t312 = gm_l4;
                                        void * t313 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                        uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t314)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t314, gm_srcuro7l7pd15c2, 378, 76);
                                        uint64_t t315 = GM_LD(uint64_t, (((uint8_t *)t313) + (uintptr_t)((uint64_t)0ULL) * 8));
                                        uint64_t r316; bool o317 = __builtin_add_overflow(t312, t315, &r316);
                                        if (o317) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 378, 70);
                                        uint64_t t318 = r316;
                                        void * t319 = gm_l5;
                                        gm_t6evimt84lndq t320;
                                        GM_ST(uint8_t, (uint8_t *)&t320 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t320 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t320 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t320 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t320 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t320 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t320 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t320 + 16), t309);
                                        gm_f_value_bytes_qm8egmj_sso7d0d((void *)&gm_l88, (void *)NULL, cx, NULL, t307, &t320, t310, t311, t318, t319);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t321 = (uint8_t)!((((uint8_t *)&gm_l88))[0] != 0);
                                    if (t321) {
                                    } else {
                                        gm_t08olq97rscn3 t322 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l88) + 8));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t322);
                                        goto gm_fdone;
                                    }
                                    {
                                        {
                                            uint8_t t323 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l23)) != 0);
                                            if (!t323) {
                                                goto gm_lb30;
                                            }
                                            void * t324 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                            gm_l30 = t324;
                                            uint8_t t325 = (uint8_t)(((((uint8_t *)&F.l27) + 16))[4] != 0);
                                            if (t325) {
                                                gm_t88rcucg1b7uk t326 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l27) + 16));
                                                gm_l31 = t326;
                                            } else {
                                                gm_tl874t2atnlh3 t327 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                                gm_b16_8 t328;
                                                GM_ST(void *, (uint8_t *)&t328, (void *)(gm_sa6mes8ijqmmk));
                                                GM_ST(uintptr_t, (uint8_t *)&t328 + 8, (uintptr_t)(29));
                                                gm_t08olq97rscn3 t329;
                                                gm_f_unsupported_531q51r_sso7d0d((void *)&t329, (void *)NULL, cx, NULL, t327, t328);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t329);
                                                goto gm_fdone;
                                            }
                                            {
                                                void * t330 = gm_l0;
                                                void * t331 = gm_l30;
                                                gm_t88rcucg1b7uk t332 = gm_l31;
                                                gm_b16_8 t333 = gm_l3;
                                                uint64_t t334 = gm_l4;
                                                void * t335 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                                uint64_t t336 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t336)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t336, gm_srcuro7l7pd15c2, 381, 54);
                                                uint64_t t337 = GM_LD(uint64_t, (((uint8_t *)t335) + (uintptr_t)((uint64_t)1ULL) * 8));
                                                uint64_t r338; bool o339 = __builtin_add_overflow(t334, t337, &r338);
                                                if (o339) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 381, 48);
                                                uint64_t t340 = r338;
                                                void * t341 = gm_l5;
                                                gm_t6evimt84lndq t342 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t331));
                                                gm_f_value_bytes_qm8egmj_sso7d0d((void *)&gm_l89, (void *)NULL, cx, NULL, t330, &t342, t332, t333, t340, t341);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            uint8_t t343 = (uint8_t)!((((uint8_t *)&gm_l89))[0] != 0);
                                            if (t343) {
                                            } else {
                                                gm_t08olq97rscn3 t344 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l89) + 8));
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t344);
                                                goto gm_fdone;
                                            }
                                            goto gm_lb29;
                                        }
gm_lb30:;
                                    }
gm_lb29:;
                                    {
                                        memset(&gm_l86, 0, sizeof gm_l86);
                                        ((uint8_t *)&gm_l86)[0] = 0;
                                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l86 + 8), GM_ZERO(gm_b0_1));
                                    }
                                    goto gm_lb27;
                                }
gm_lb28:;
                                {
                                    gm_tl874t2atnlh3 t345 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                    gm_b16_8 t346;
                                    GM_ST(void *, (uint8_t *)&t346, (void *)(gm_sa6mes8ijqmmk));
                                    GM_ST(uintptr_t, (uint8_t *)&t346 + 8, (uintptr_t)(29));
                                    gm_t08olq97rscn3 t347;
                                    gm_f_unsupported_531q51r_sso7d0d((void *)&t347, (void *)NULL, cx, NULL, t345, t346);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t347);
                                    goto gm_fdone;
                                }
                                gm_l86 = GM_ZERO(gm_tqgtd5gtgj65s);
                            }
gm_lb27:;
                            {
                                memmove(((uint8_t *)&gm_l84), ((uint8_t *)&gm_l86), 40);
                            }
                            goto gm_lb25;
                        }
gm_lb26:;
                        {
                            gm_tl874t2atnlh3 t348 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            gm_b16_8 t349;
                            GM_ST(void *, (uint8_t *)&t349, (void *)(gm_sa6mes8ijqmmk));
                            GM_ST(uintptr_t, (uint8_t *)&t349 + 8, (uintptr_t)(29));
                            gm_t08olq97rscn3 t350;
                            gm_f_unsupported_531q51r_sso7d0d((void *)&t350, (void *)NULL, cx, NULL, t348, t349);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t350);
                            goto gm_fdone;
                        }
                        gm_l84 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb25:;
                    memmove(((uint8_t *)&gm_l70), ((uint8_t *)&gm_l84), 40);
                    goto gm_lb1;
                }
gm_lb24:;
            }
            {
                {
                    {
                        uint8_t t351 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                        uint8_t t352 = (uint8_t)(t351 == ((uint8_t)3ULL));
                        if (!t352) {
                            goto gm_lb31;
                        }
                        void * t353 = GM_LD(void *, (((uint8_t *)&F.l1) + 16));
                        gm_l32 = t353;
                        void * t354 = gm_l0;
                        void * t355 = (void *)(((uint8_t *)t354) + 8);
                        gm_t88rcucg1b7uk t356 = gm_l2;
                        gm_f_kind_ghvav22((void *)&gm_l91, t355, GM_CONV(gm_csguankko4lmhd, t356));
                        {
                            {
                                uint8_t t357 = GM_LD(uint8_t, (((uint8_t *)&gm_l91) + 0));
                                uint8_t t358 = (uint8_t)(t357 == ((uint8_t)11ULL));
                                if (!t358) {
                                    goto gm_lb33;
                                }
                                gm_t88rcucg1b7uk t359 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l91) + 8) + 8));
                                gm_l33 = t359;
                                void * t360 = gm_l0;
                                void * t361 = (void *)(((uint8_t *)t360) + 8);
                                gm_t88rcucg1b7uk t362 = gm_l33;
                                uint64_t t363 = gm_f_size_dmhtkib_sso7d0d((void *)NULL, cx, NULL, t361, t362);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l34 = t363;
                                void * t364 = gm_l32;
                                gm_b16_8 t365 = GM_LD(gm_b16_8, ((uint8_t *)t364));
                                gm_b16_8 t366 = GM_LD(gm_b16_8, ((uint8_t *)&t365));
                                gm_l35 = t366;
                                gm_l36 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t367 = gm_l36;
                                        uint64_t t368 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                        uint8_t t369 = (t367 < t368);
                                        if (!t369) {
                                            goto gm_lb34;
                                        }
                                        {
                                            {
                                                uint64_t t370 = gm_l36;
                                                void * t371 = GM_LD(void *, ((uint8_t *)&gm_l35));
                                                uint64_t t372 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                                uint64_t t373 = gm_l36;
                                                gm_t6evimt84lndq t374 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t371) + (uintptr_t)t373 * 48));
                                                GM_ST(uint64_t, (uint8_t *)&gm_l92 + 8, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&gm_l92 + 0), t370);
                                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l92 + 16), t374);
                                            }
                                            {
                                                {
                                                    uint64_t t375 = GM_LD(uint64_t, ((uint8_t *)&gm_l92));
                                                    gm_l37 = t375;
                                                    {
                                                        memmove(((uint8_t *)&F.l38), (((uint8_t *)&gm_l92) + 16), 48);
                                                    }
                                                    {
                                                        void * t376 = gm_l0;
                                                        gm_t88rcucg1b7uk t377 = gm_l33;
                                                        gm_b16_8 t378 = gm_l3;
                                                        uint64_t t379 = gm_l4;
                                                        uint64_t t380 = gm_l37;
                                                        gm_t6evimt84lndq t381 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l38));
                                                        uint64_t t382 = (uint64_t)t380;
                                                        uint64_t t383 = gm_l34;
                                                        uint64_t r384; bool o385 = __builtin_mul_overflow(t382, t383, &r384);
                                                        if (o385) gm_trap("integer overflow in `*`", gm_srcuro7l7pd15c2, 388, 92);
                                                        uint64_t t386 = r384;
                                                        uint64_t r387; bool o388 = __builtin_add_overflow(t379, t386, &r387);
                                                        if (o388) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 388, 86);
                                                        uint64_t t389 = r387;
                                                        void * t390 = gm_l5;
                                                        gm_f_value_bytes_qm8egmj_sso7d0d((void *)&gm_l93, (void *)NULL, cx, NULL, t376, &t381, t377, t378, t389, t390);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t391 = (uint8_t)!((((uint8_t *)&gm_l93))[0] != 0);
                                                    if (t391) {
                                                    } else {
                                                        gm_t08olq97rscn3 t392 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l93) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t392);
                                                        goto gm_fdone;
                                                    }
                                                    goto gm_lb37;
                                                }
gm_lb38:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 388, 21);
                                            }
gm_lb37:;
                                        }
gm_lb36:;
                                        uint64_t t393 = gm_l36;
                                        uint64_t t394 = (uint64_t)((uint64_t)t393 + (uint64_t)((uint64_t)1ULL));
                                        gm_l36 = t394;
                                    }
                                }
gm_lb34:;
                                memset(&gm_l90, 0, sizeof gm_l90);
                                ((uint8_t *)&gm_l90)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l90 + 8), GM_ZERO(gm_b0_1));
                                goto gm_lb32;
                            }
gm_lb33:;
                            {
                                uint8_t t395 = GM_LD(uint8_t, (((uint8_t *)&gm_l91) + 0));
                                uint8_t t396 = (uint8_t)(t395 == ((uint8_t)12ULL));
                                if (!t396) {
                                    goto gm_lb39;
                                }
                                gm_b16_8 t397 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l91) + 8));
                                gm_l39 = t397;
                                void * t398 = gm_l0;
                                void * t399 = (void *)(((uint8_t *)t398) + 8);
                                gm_t88rcucg1b7uk t400 = gm_l2;
                                gm_b16_8 t401 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t399, t400);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l40 = t401;
                                void * t402 = gm_l32;
                                gm_b16_8 t403 = GM_LD(gm_b16_8, ((uint8_t *)t402));
                                gm_b16_8 t404 = GM_LD(gm_b16_8, ((uint8_t *)&t403));
                                gm_l41 = t404;
                                gm_l42 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t405 = gm_l42;
                                        uint64_t t406 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                        uint8_t t407 = (t405 < t406);
                                        if (!t407) {
                                            goto gm_lb40;
                                        }
                                        {
                                            {
                                                uint64_t t408 = gm_l42;
                                                void * t409 = GM_LD(void *, ((uint8_t *)&gm_l41));
                                                uint64_t t410 = GM_LD(uint64_t, (((uint8_t *)&gm_l41) + 8));
                                                uint64_t t411 = gm_l42;
                                                gm_t6evimt84lndq t412 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t409) + (uintptr_t)t411 * 48));
                                                GM_ST(uint64_t, (uint8_t *)&gm_l94 + 8, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&gm_l94 + 0), t408);
                                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l94 + 16), t412);
                                            }
                                            {
                                                {
                                                    uint64_t t413 = GM_LD(uint64_t, ((uint8_t *)&gm_l94));
                                                    gm_l43 = t413;
                                                    {
                                                        memmove(((uint8_t *)&F.l44), (((uint8_t *)&gm_l94) + 16), 48);
                                                    }
                                                    {
                                                        void * t414 = gm_l0;
                                                        void * t415 = GM_LD(void *, ((uint8_t *)&gm_l39));
                                                        uint64_t t416 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                                        uint64_t t417 = gm_l43;
                                                        if ((uintptr_t)t417 >= (uintptr_t)(t416)) gm_trap_index((uintptr_t)t417, t416, gm_srcuro7l7pd15c2, 392, 75);
                                                        gm_t88rcucg1b7uk t418 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t415) + (uintptr_t)t417 * 4));
                                                        gm_b16_8 t419 = gm_l3;
                                                        uint64_t t420 = gm_l4;
                                                        void * t421 = GM_LD(void *, ((uint8_t *)&gm_l40));
                                                        uint64_t t422 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                                        uint64_t t423 = gm_l43;
                                                        if ((uintptr_t)t423 >= (uintptr_t)(t422)) gm_trap_index((uintptr_t)t423, t422, gm_srcuro7l7pd15c2, 392, 96);
                                                        uint64_t t424 = GM_LD(uint64_t, (((uint8_t *)t421) + (uintptr_t)t423 * 8));
                                                        uint64_t r425; bool o426 = __builtin_add_overflow(t420, t424, &r425);
                                                        if (o426) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 392, 90);
                                                        uint64_t t427 = r425;
                                                        void * t428 = gm_l5;
                                                        gm_t6evimt84lndq t429 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l44));
                                                        gm_f_value_bytes_qm8egmj_sso7d0d((void *)&gm_l95, (void *)NULL, cx, NULL, t414, &t429, t418, t419, t427, t428);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t430 = (uint8_t)!((((uint8_t *)&gm_l95))[0] != 0);
                                                    if (t430) {
                                                    } else {
                                                        gm_t08olq97rscn3 t431 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l95) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t431);
                                                        goto gm_fdone;
                                                    }
                                                    goto gm_lb43;
                                                }
gm_lb44:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 392, 21);
                                            }
gm_lb43:;
                                        }
gm_lb42:;
                                        uint64_t t432 = gm_l42;
                                        uint64_t t433 = (uint64_t)((uint64_t)t432 + (uint64_t)((uint64_t)1ULL));
                                        gm_l42 = t433;
                                    }
                                }
gm_lb40:;
                                memset(&gm_l90, 0, sizeof gm_l90);
                                ((uint8_t *)&gm_l90)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l90 + 8), GM_ZERO(gm_b0_1));
                                goto gm_lb32;
                            }
gm_lb39:;
                            {
                                uint8_t t434 = GM_LD(uint8_t, (((uint8_t *)&gm_l91) + 0));
                                uint8_t t435 = (uint8_t)(t434 == ((uint8_t)17ULL));
                                if (!t435) {
                                    goto gm_lb45;
                                }
                                uint32_t t436 = GM_LD(uint32_t, (((uint8_t *)&gm_l91) + 8));
                                gm_l45 = t436;
                                void * t437 = gm_l0;
                                void * t438 = GM_LD(void *, ((uint8_t *)t437));
                                uint32_t t439 = gm_l45;
                                void * t440 = gm_f_adt_r1a98jq(t438, t439);
                                {
                                    {
                                        uint8_t t441 = GM_LD(uint8_t, ((((uint8_t *)t440) + 24) + 0));
                                        uint8_t t442 = (uint8_t)(t441 == ((uint8_t)0ULL));
                                        if (!t442) {
                                            goto gm_lb47;
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l46), ((((uint8_t *)t440) + 24) + 8), 48);
                                        }
                                        {
                                            {
                                                uint8_t t443 = (uint8_t)(((((uint8_t *)&F.l46) + 40))[4] != 0);
                                                if (!t443) {
                                                    goto gm_lb49;
                                                }
                                                gm_t88rcucg1b7uk t444 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l46) + 40));
                                                gm_l47 = t444;
                                                {
                                                    void * t445 = gm_l0;
                                                    gm_t88rcucg1b7uk t446 = gm_l2;
                                                    gm_t6evimt84lndq t447 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                                                    gm_f_bits_of_ilgn83m_sso7d0d((void *)&gm_l97, (void *)NULL, cx, NULL, t445, &t447, t446);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                uint8_t t448 = (uint8_t)!((((uint8_t *)&gm_l97))[0] != 0);
                                                if (t448) {
                                                } else {
                                                    gm_t08olq97rscn3 t449 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l97) + 16));
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t449);
                                                    goto gm_fdone;
                                                }
                                                unsigned __int128 t450 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l97) + 16));
                                                gm_l48 = t450;
                                                {
                                                    void * t451 = gm_l0;
                                                    unsigned __int128 t452 = gm_l48;
                                                    gm_t88rcucg1b7uk t453 = gm_l47;
                                                    gm_b16_8 t454 = gm_l3;
                                                    uint64_t t455 = gm_l4;
                                                    void * t456 = gm_l5;
                                                    gm_t6evimt84lndq t457;
                                                    GM_ST(uint8_t, (uint8_t *)&t457 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t457 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t457 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t457 + 8, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t457 + 32, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t457 + 40, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t457 + 0), ((uint8_t)0ULL));
                                                    GM_ST(unsigned __int128, ((uint8_t *)&t457 + 16), t452);
                                                    gm_f_value_bytes_qm8egmj_sso7d0d((void *)&(*(gm_tqgtd5gtgj65s *)gm_out), (void *)NULL, cx, NULL, t451, &t457, t453, t454, t455, t456);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_fdone;
                                                }
                                            }
gm_lb49:;
                                        }
gm_lb48:;
                                        void * t458 = gm_l0;
                                        void * t459 = (void *)(((uint8_t *)t458) + 8);
                                        gm_t88rcucg1b7uk t460 = gm_l2;
                                        gm_b16_8 t461 = gm_f_offsets_eh6vfle_sso7d0d((void *)NULL, cx, NULL, t459, t460);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l49 = t461;
                                        void * t462 = gm_l32;
                                        gm_b16_8 t463 = GM_LD(gm_b16_8, ((uint8_t *)t462));
                                        gm_b16_8 t464 = GM_LD(gm_b16_8, ((uint8_t *)&t463));
                                        gm_l50 = t464;
                                        gm_l51 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t465 = gm_l51;
                                                uint64_t t466 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                                uint8_t t467 = (t465 < t466);
                                                if (!t467) {
                                                    goto gm_lb50;
                                                }
                                                {
                                                    {
                                                        uint64_t t468 = gm_l51;
                                                        void * t469 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                                        uint64_t t470 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                                        uint64_t t471 = gm_l51;
                                                        gm_t6evimt84lndq t472 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t469) + (uintptr_t)t471 * 48));
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l98 + 8, 0);
                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l98 + 0), t468);
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l98 + 16), t472);
                                                    }
                                                    {
                                                        {
                                                            uint64_t t473 = GM_LD(uint64_t, ((uint8_t *)&gm_l98));
                                                            gm_l52 = t473;
                                                            {
                                                                memmove(((uint8_t *)&F.l53), (((uint8_t *)&gm_l98) + 16), 48);
                                                            }
                                                            {
                                                                void * t474 = gm_l0;
                                                                void * t475 = GM_LD(void *, ((uint8_t *)&F.l46));
                                                                uint64_t t476 = GM_LD(uint64_t, (((uint8_t *)&F.l46) + 8));
                                                                uint64_t t477 = gm_l52;
                                                                if ((uintptr_t)t477 >= (uintptr_t)(t476)) gm_trap_index((uintptr_t)t477, t476, gm_srcuro7l7pd15c2, 401, 79);
                                                                gm_t88rcucg1b7uk t478 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t475) + (uintptr_t)t477 * 40) + 16));
                                                                gm_b16_8 t479 = gm_l3;
                                                                uint64_t t480 = gm_l4;
                                                                void * t481 = GM_LD(void *, ((uint8_t *)&gm_l49));
                                                                uint64_t t482 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                                                                uint64_t t483 = gm_l52;
                                                                if ((uintptr_t)t483 >= (uintptr_t)(t482)) gm_trap_index((uintptr_t)t483, t482, gm_srcuro7l7pd15c2, 401, 107);
                                                                uint64_t t484 = GM_LD(uint64_t, (((uint8_t *)t481) + (uintptr_t)t483 * 8));
                                                                uint64_t r485; bool o486 = __builtin_add_overflow(t480, t484, &r485);
                                                                if (o486) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 401, 101);
                                                                uint64_t t487 = r485;
                                                                void * t488 = gm_l5;
                                                                gm_t6evimt84lndq t489 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l53));
                                                                gm_f_value_bytes_qm8egmj_sso7d0d((void *)&gm_l99, (void *)NULL, cx, NULL, t474, &t489, t478, t479, t487, t488);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            uint8_t t490 = (uint8_t)!((((uint8_t *)&gm_l99))[0] != 0);
                                                            if (t490) {
                                                            } else {
                                                                gm_t08olq97rscn3 t491 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l99) + 8));
                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                                                ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t491);
                                                                goto gm_fdone;
                                                            }
                                                            goto gm_lb53;
                                                        }
gm_lb54:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 401, 25);
                                                    }
gm_lb53:;
                                                }
gm_lb52:;
                                                uint64_t t492 = gm_l51;
                                                uint64_t t493 = (uint64_t)((uint64_t)t492 + (uint64_t)((uint64_t)1ULL));
                                                gm_l51 = t493;
                                            }
                                        }
gm_lb50:;
                                        {
                                            memset(&gm_l96, 0, sizeof gm_l96);
                                            ((uint8_t *)&gm_l96)[0] = 0;
                                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l96 + 8), GM_ZERO(gm_b0_1));
                                        }
                                        goto gm_lb46;
                                    }
gm_lb47:;
                                    {
                                        {
                                            gm_tl874t2atnlh3 t494 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                            gm_b16_8 t495;
                                            GM_ST(void *, (uint8_t *)&t495, (void *)(gm_s67fd8s6hf84e));
                                            GM_ST(uintptr_t, (uint8_t *)&t495 + 8, (uintptr_t)(23));
                                            gm_t08olq97rscn3 t496;
                                            gm_f_unsupported_531q51r_sso7d0d((void *)&t496, (void *)NULL, cx, NULL, t494, t495);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            GM_ST(uint8_t, (uint8_t *)&gm_l96 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&gm_l96 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&gm_l96 + 4, 0);
                                            ((uint8_t *)&gm_l96)[0] = 1;
                                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&gm_l96 + 8), t496);
                                        }
                                        goto gm_lb46;
                                    }
gm_lb55:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 394, 32);
                                }
gm_lb46:;
                                memmove(((uint8_t *)&gm_l90), ((uint8_t *)&gm_l96), 40);
                                goto gm_lb32;
                            }
gm_lb45:;
                            {
                                {
                                    gm_tl874t2atnlh3 t497 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                    gm_b16_8 t498;
                                    GM_ST(void *, (uint8_t *)&t498, (void *)(gm_s67fd8s6hf84e));
                                    GM_ST(uintptr_t, (uint8_t *)&t498 + 8, (uintptr_t)(23));
                                    gm_t08olq97rscn3 t499;
                                    gm_f_unsupported_531q51r_sso7d0d((void *)&t499, (void *)NULL, cx, NULL, t497, t498);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&gm_l90 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&gm_l90 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&gm_l90 + 4, 0);
                                    ((uint8_t *)&gm_l90)[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&gm_l90 + 8), t499);
                                }
                                goto gm_lb32;
                            }
gm_lb56:;
                            gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 385, 13);
                        }
gm_lb32:;
                    }
                    {
                        memmove(((uint8_t *)&gm_l70), ((uint8_t *)&gm_l90), 40);
                        goto gm_lb1;
                    }
                }
gm_lb31:;
            }
            {
                {
                    uint8_t t500 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t501 = (uint8_t)(t500 == ((uint8_t)4ULL));
                    if (!t501) {
                        goto gm_lb57;
                    }
                    {
                        memmove(((uint8_t *)&gm_l54), (((uint8_t *)&F.l1) + 16), 24);
                    }
                    {
                        void * t502 = gm_l0;
                        void * t503 = (void *)(((uint8_t *)t502) + 8);
                        gm_t88rcucg1b7uk t504 = gm_l2;
                        gm_f_kind_ghvav22((void *)&gm_l100, t503, GM_CONV(gm_csguankko4lmhd, t504));
                    }
                    {
                        {
                            uint8_t t505 = GM_LD(uint8_t, (((uint8_t *)&gm_l100) + 0));
                            uint8_t t506 = (uint8_t)(t505 == ((uint8_t)8ULL));
                            if (!t506) {
                                goto gm_lb59;
                            }
                            gm_t88rcucg1b7uk t507 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l100) + 8) + 4));
                            gm_l55 = t507;
                            gm_t88rcucg1b7uk t508 = gm_l55;
                            gm_l60 = t508;
                            goto gm_lb58;
                        }
gm_lb59:;
                        {
                            uint8_t t509 = GM_LD(uint8_t, (((uint8_t *)&gm_l100) + 0));
                            uint8_t t510 = (uint8_t)(t509 == ((uint8_t)9ULL));
                            if (!t510) {
                                goto gm_lb60;
                            }
                            gm_t88rcucg1b7uk t511 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l100) + 8) + 4));
                            gm_l56 = t511;
                            gm_t88rcucg1b7uk t512 = gm_l56;
                            gm_l60 = t512;
                            goto gm_lb58;
                        }
gm_lb60:;
                        {
                            uint8_t t513 = GM_LD(uint8_t, (((uint8_t *)&gm_l100) + 0));
                            uint8_t t514 = (uint8_t)(t513 == ((uint8_t)13ULL));
                            if (!t514) {
                                goto gm_lb61;
                            }
                            gm_t88rcucg1b7uk t515 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l100) + 8));
                            gm_l57 = t515;
                            void * t516 = gm_l0;
                            void * t517 = (void *)(((uint8_t *)t516) + 8);
                            gm_t88rcucg1b7uk t518 = gm_l57;
                            gm_f_kind_ghvav22((void *)&gm_l102, t517, GM_CONV(gm_csguankko4lmhd, t518));
                            {
                                {
                                    uint8_t t519 = GM_LD(uint8_t, (((uint8_t *)&gm_l102) + 0));
                                    uint8_t t520 = (uint8_t)(t519 == ((uint8_t)8ULL));
                                    if (!t520) {
                                        goto gm_lb63;
                                    }
                                    gm_t88rcucg1b7uk t521 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l102) + 8) + 4));
                                    gm_l58 = t521;
                                    gm_t88rcucg1b7uk t522 = gm_l58;
                                    gm_l101 = t522;
                                    goto gm_lb62;
                                }
gm_lb63:;
                                {
                                    uint8_t t523 = GM_LD(uint8_t, (((uint8_t *)&gm_l102) + 0));
                                    uint8_t t524 = (uint8_t)(t523 == ((uint8_t)9ULL));
                                    if (!t524) {
                                        goto gm_lb64;
                                    }
                                    gm_t88rcucg1b7uk t525 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l102) + 8) + 4));
                                    gm_l59 = t525;
                                    gm_t88rcucg1b7uk t526 = gm_l59;
                                    gm_l101 = t526;
                                    goto gm_lb62;
                                }
gm_lb64:;
                                {
                                    gm_tl874t2atnlh3 t527 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                    gm_b16_8 t528;
                                    GM_ST(void *, (uint8_t *)&t528, (void *)(gm_sgiqpj781s1a9));
                                    GM_ST(uintptr_t, (uint8_t *)&t528 + 8, (uintptr_t)(35));
                                    gm_t08olq97rscn3 t529;
                                    gm_f_unsupported_531q51r_sso7d0d((void *)&t529, (void *)NULL, cx, NULL, t527, t528);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t529);
                                    goto gm_fdone;
                                }
gm_lb65:;
                                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 412, 37);
                            }
gm_lb62:;
                            gm_t88rcucg1b7uk t530 = gm_l101;
                            gm_l60 = t530;
                            goto gm_lb58;
                        }
gm_lb61:;
                        {
                            gm_tl874t2atnlh3 t531 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            gm_b16_8 t532;
                            GM_ST(void *, (uint8_t *)&t532, (void *)(gm_sgiqpj781s1a9));
                            GM_ST(uintptr_t, (uint8_t *)&t532 + 8, (uintptr_t)(35));
                            gm_t08olq97rscn3 t533;
                            gm_f_unsupported_531q51r_sso7d0d((void *)&t533, (void *)NULL, cx, NULL, t531, t532);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t533);
                            goto gm_fdone;
                        }
gm_lb66:;
                        gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 409, 27);
                    }
gm_lb58:;
                    {
                        void * t534 = gm_l0;
                        gm_t88rcucg1b7uk t535 = gm_l60;
                        uint64_t t536 = gm_l4;
                        gm_tkaapcii86udk t537 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&gm_l54));
                        gm_f_place_reloc_blfij5d_sso7d0d((void *)&gm_l103, (void *)NULL, cx, NULL, t534, &t537, t535, t536);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t538 = (uint8_t)!((((uint8_t *)&gm_l103))[0] != 0);
                    if (t538) {
                    } else {
                        gm_t08olq97rscn3 t539 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l103) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t539);
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&F.l61), (((uint8_t *)&gm_l103) + 8), 40);
                    }
                    {
                        void * t540 = gm_l5;
                        gm_b0_1 t541 = gm_f_push_vgtfcjf_sso7d0d((void *)NULL, cx, NULL, t540, &(*(gm_tolo0a0gi7j55 *)((uint8_t *)&F.l61)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memset(&gm_l70, 0, sizeof gm_l70);
                        ((uint8_t *)&gm_l70)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l70 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb57:;
            }
            {
                {
                    uint8_t t542 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t543 = (uint8_t)(t542 == ((uint8_t)5ULL));
                    if (!t543) {
                        goto gm_lb67;
                    }
                    {
                        memmove(((uint8_t *)&gm_l62), (((uint8_t *)&F.l1) + 16), 24);
                    }
                    uint64_t t544 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 16) + 24));
                    gm_l63 = t544;
                    {
                        {
                            {
                                void * t545 = gm_l0;
                                void * t546 = (void *)(((uint8_t *)t545) + 8);
                                gm_t88rcucg1b7uk t547 = gm_l2;
                                gm_f_kind_ghvav22((void *)&gm_l105, t546, GM_CONV(gm_csguankko4lmhd, t547));
                            }
                            uint8_t t548 = GM_LD(uint8_t, (((uint8_t *)&gm_l105) + 0));
                            uint8_t t549 = (uint8_t)(t548 == ((uint8_t)10ULL));
                            if (!t549) {
                                goto gm_lb69;
                            }
                            gm_t88rcucg1b7uk t550 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l105) + 8) + 4));
                            gm_l64 = t550;
                            void * t551 = gm_l0;
                            uint64_t t552 = GM_LD(uint64_t, ((((uint8_t *)t551) + 8) + 8));
                            gm_l65 = t552;
                            uint64_t t553 = gm_l63;
                            uint8_t t554 = (t553 > ((uint64_t)0ULL));
                            if (t554) {
                                gm_l106 = ((uint8_t)1);
                            } else {
                                uint64_t t555 = GM_LD(uint64_t, ((((uint8_t *)&gm_l62) + 8) + 8));
                                uint8_t t556 = (t555 > ((uint64_t)0ULL));
                                gm_l106 = t556;
                            }
                            uint8_t t557 = gm_l106;
                            if (t557) {
                                {
                                    void * t558 = gm_l0;
                                    gm_t88rcucg1b7uk t559 = gm_l64;
                                    uint64_t t560 = gm_l4;
                                    gm_tkaapcii86udk t561 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&gm_l62));
                                    gm_f_place_reloc_blfij5d_sso7d0d((void *)&gm_l107, (void *)NULL, cx, NULL, t558, &t561, t559, t560);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t562 = (uint8_t)!((((uint8_t *)&gm_l107))[0] != 0);
                                if (t562) {
                                } else {
                                    gm_t08olq97rscn3 t563 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l107) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t563);
                                    goto gm_fdone;
                                }
                                {
                                    memmove(((uint8_t *)&F.l66), (((uint8_t *)&gm_l107) + 8), 40);
                                }
                                {
                                    void * t564 = gm_l5;
                                    gm_b0_1 t565 = gm_f_push_vgtfcjf_sso7d0d((void *)NULL, cx, NULL, t564, &(*(gm_tolo0a0gi7j55 *)((uint8_t *)&F.l66)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                            }
                            void * t566 = gm_l0;
                            gm_b16_8 t567 = gm_l3;
                            uint64_t t568 = gm_l4;
                            uint64_t t569 = gm_l65;
                            uint64_t r570; bool o571 = __builtin_add_overflow(t568, t569, &r570);
                            if (o571) gm_trap("integer overflow in `+`", gm_srcuro7l7pd15c2, 429, 30);
                            uint64_t t572 = r570;
                            uint64_t t573 = gm_l63;
                            unsigned __int128 t574 = (unsigned __int128)t573;
                            uint64_t t575 = gm_l65;
                            gm_f_store_int_mfkaqk5(t566, t567, t572, t574, t575);
                            {
                                memset(&gm_l104, 0, sizeof gm_l104);
                                ((uint8_t *)&gm_l104)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l104 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb68;
                        }
gm_lb69:;
                        {
                            gm_tl874t2atnlh3 t576 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                            gm_b16_8 t577;
                            GM_ST(void *, (uint8_t *)&t577, (void *)(gm_svlcdvcv2bp94));
                            GM_ST(uintptr_t, (uint8_t *)&t577 + 8, (uintptr_t)(23));
                            gm_t08olq97rscn3 t578;
                            gm_f_unsupported_531q51r_sso7d0d((void *)&t578, (void *)NULL, cx, NULL, t576, t577);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t578);
                            goto gm_fdone;
                        }
                        gm_l104 = GM_ZERO(gm_tqgtd5gtgj65s);
                    }
gm_lb68:;
                    {
                        memmove(((uint8_t *)&gm_l70), ((uint8_t *)&gm_l104), 40);
                    }
                    goto gm_lb1;
                }
gm_lb67:;
            }
            {
                {
                    uint8_t t579 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t580 = (uint8_t)(t579 == ((uint8_t)11ULL));
                    if (!t580) {
                        goto gm_lb70;
                    }
                    uint32_t t581 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
                    gm_l67 = t581;
                    void * t582 = gm_l0;
                    uint32_t t583 = gm_l67;
                    gm_b0_1 t584 = gm_f_queue_cd51r8c_sso7d0d((void *)NULL, cx, NULL, t582, t583);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t585 = gm_l0;
                        void * t586 = (void *)(((uint8_t *)t585) + 8);
                        gm_t88rcucg1b7uk t587 = gm_l2;
                        gm_f_kind_ghvav22((void *)&gm_l109, t586, GM_CONV(gm_csguankko4lmhd, t587));
                    }
                    {
                        {
                            uint8_t t588 = GM_LD(uint8_t, (((uint8_t *)&gm_l109) + 0));
                            uint8_t t589 = (uint8_t)(t588 == ((uint8_t)16ULL));
                            if (!t589) {
                                goto gm_lb72;
                            }
                            gm_l108 = ((uint8_t)0);
                            goto gm_lb71;
                        }
gm_lb72:;
                        {
                            uint8_t t590 = GM_LD(uint8_t, (((uint8_t *)&gm_l109) + 0));
                            uint8_t t591 = (uint8_t)(t590 == ((uint8_t)13ULL));
                            if (!t591) {
                                goto gm_lb73;
                            }
                            gm_l108 = ((uint8_t)0);
                            goto gm_lb71;
                        }
gm_lb73:;
                        {
                            gm_l108 = ((uint8_t)1);
                            goto gm_lb71;
                        }
gm_lb74:;
                        gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 433, 16);
                    }
gm_lb71:;
                    uint8_t t592 = gm_l108;
                    if (t592) {
                        gm_tl874t2atnlh3 t593 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                        gm_b16_8 t594;
                        GM_ST(void *, (uint8_t *)&t594, (void *)(gm_sbe7f0bkvca75));
                        GM_ST(uintptr_t, (uint8_t *)&t594 + 8, (uintptr_t)(42));
                        gm_t08olq97rscn3 t595;
                        gm_f_unsupported_531q51r_sso7d0d((void *)&t595, (void *)NULL, cx, NULL, t593, t594);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t595);
                        goto gm_fdone;
                    }
                    void * t596 = gm_l0;
                    uint32_t t597 = gm_l67;
                    uint8_t t598 = gm_f_is_plain_qr08i40_sso7d0d((void *)NULL, cx, NULL, t596, t597);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t598) {
                        void * t599 = gm_l0;
                        gm_t88rcucg1b7uk t600 = gm_l2;
                        uint8_t t601 = gm_f_fn_ptr_type_plain_bi8eu4l_sso7d0d((void *)NULL, cx, NULL, t599, t600);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t602 = (uint8_t)!t601;
                        gm_l110 = t602;
                    } else {
                        gm_l110 = ((uint8_t)0);
                    }
                    uint8_t t603 = gm_l110;
                    gm_l68 = t603;
                    uint8_t t604 = gm_l68;
                    if (t604) {
                        void * t605 = gm_l0;
                        uint32_t t606 = gm_l67;
                        gm_b16_8 t607 = gm_f_addr_name_g5lrlt3_sso7d0d((void *)NULL, cx, NULL, t605, t606);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t608;
                        GM_ST(gm_b16_8, ((uint8_t *)&t608 + 0), t607);
                        gm_b16_8 t609 = gm_f_format_8sjjbd9_sso7d0d((void *)NULL, cx, NULL, t608);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t610 = GM_LD(gm_b16_8, ((uint8_t *)&t609));
                        gm_l69 = t610;
                    } else {
                        void * t611 = gm_l0;
                        uint32_t t612 = gm_l67;
                        gm_b16_8 t613 = gm_f_addr_name_g5lrlt3_sso7d0d((void *)NULL, cx, NULL, t611, t612);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t614;
                        GM_ST(gm_b16_8, ((uint8_t *)&t614 + 0), t613);
                        gm_b16_8 t615 = gm_f_format_be3fee1_sso7d0d((void *)NULL, cx, NULL, t614);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t616 = GM_LD(gm_b16_8, ((uint8_t *)&t615));
                        gm_l69 = t616;
                    }
                    {
                        void * t617 = gm_l5;
                        uint64_t t618 = gm_l4;
                        gm_b16_8 t619 = gm_l69;
                        uint8_t t620 = gm_l68;
                        uint8_t t621 = (uint8_t)!t620;
                        gm_tolo0a0gi7j55 t622;
                        GM_ST(uint8_t, (uint8_t *)&t622 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&t622 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&t622 + 36, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t622 + 0), t618);
                        GM_ST(gm_b16_8, ((uint8_t *)&t622 + 8), t619);
                        GM_ST(uint64_t, ((uint8_t *)&t622 + 24), ((uint64_t)0ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t622 + 32), t621);
                        gm_b0_1 t623 = gm_f_push_vgtfcjf_sso7d0d((void *)NULL, cx, NULL, t617, &t622);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memset(&gm_l70, 0, sizeof gm_l70);
                        ((uint8_t *)&gm_l70)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l70 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb70:;
            }
            {
                {
                    {
                        {
                            uint8_t t624 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t625 = (uint8_t)(t624 == ((uint8_t)12ULL));
                            if (!t625) {
                                goto gm_lb77;
                            }
                            goto gm_lb76;
                        }
gm_lb77:;
                        {
                            uint8_t t626 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t627 = (uint8_t)(t626 == ((uint8_t)13ULL));
                            if (!t627) {
                                goto gm_lb78;
                            }
                            goto gm_lb76;
                        }
gm_lb78:;
                        goto gm_lb75;
                    }
gm_lb76:;
                    {
                        gm_tl874t2atnlh3 t628 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                        gm_b16_8 t629;
                        GM_ST(void *, (uint8_t *)&t629, (void *)(gm_sbbavs945cjhp));
                        GM_ST(uintptr_t, (uint8_t *)&t629 + 8, (uintptr_t)(31));
                        gm_t08olq97rscn3 t630;
                        gm_f_unsupported_531q51r_sso7d0d((void *)&t630, (void *)NULL, cx, NULL, t628, t629);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l70 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l70 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l70 + 4, 0);
                        ((uint8_t *)&gm_l70)[0] = 1;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&gm_l70 + 8), t630);
                    }
                    goto gm_lb1;
                }
gm_lb75:;
                gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 339, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l70), 40);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_byte_list_dej7q8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_write_byte_list_dej7q8h F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* bs */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* k */
    uint8_t gm_l5; /* b */
    GM_STACK_CHECK(&F, 224u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l6;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        void * t9 = gm_l0;
        gm_b0_1 t10 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t9, ((uint8_t)48ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l1;
    gm_l2 = t11;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                uint64_t t15 = gm_l3;
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t18 = gm_l3;
                uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)t18 * 1));
                gm_tf5srh4mp4b3i t20;
                GM_ST(uint8_t, (uint8_t *)&t20 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t20 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t20 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t20 + 0), t15);
                GM_ST(uint8_t, ((uint8_t *)&t20 + 8), t19);
                gm_l6 = t20;
                {
                    {
                        uint64_t t21 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t21;
                        uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 8));
                        gm_l5 = t22;
                        uint64_t t23 = gm_l4;
                        uint8_t t24 = (t23 > ((uint64_t)0ULL));
                        if (t24) {
                            void * t25 = gm_l0;
                            gm_b0_1 t26 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t25, ((uint8_t)44ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t27 = gm_l0;
                        uint8_t t28 = gm_l5;
                        gm_t9qkh0rsooc8d t29;
                        GM_ST(uint8_t, ((uint8_t *)&t29 + 0), t28);
                        gm_b0_1 t30 = gm_f_write_mtgbab8((void *)NULL, cx, NULL, t27, t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 91, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t31 = gm_l3;
            uint64_t t32 = (uint64_t)((uint64_t)t31 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t32;
        }
    }
gm_lb1:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_byte_list_dej7q8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_write_byte_list_dej7q8h F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* bs */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* k */
    uint8_t gm_l5; /* b */
    GM_STACK_CHECK(&F, 224u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l6;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
    if (t8) {
        void * t9 = gm_l0;
        gm_b0_1 t10 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t9, ((uint8_t)48ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_b16_8 t11 = gm_l1;
    gm_l2 = t11;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l3;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                uint64_t t15 = gm_l3;
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t18 = gm_l3;
                uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)t18 * 1));
                gm_tf5srh4mp4b3i t20;
                GM_ST(uint8_t, (uint8_t *)&t20 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t20 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t20 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t20 + 0), t15);
                GM_ST(uint8_t, ((uint8_t *)&t20 + 8), t19);
                gm_l6 = t20;
                {
                    {
                        uint64_t t21 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                        gm_l4 = t21;
                        uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 8));
                        gm_l5 = t22;
                        uint64_t t23 = gm_l4;
                        uint8_t t24 = (t23 > ((uint64_t)0ULL));
                        if (t24) {
                            void * t25 = gm_l0;
                            gm_b0_1 t26 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t25, ((uint8_t)44ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t27 = gm_l0;
                        uint8_t t28 = gm_l5;
                        gm_t9qkh0rsooc8d t29;
                        GM_ST(uint8_t, ((uint8_t *)&t29 + 0), t28);
                        gm_b0_1 t30 = gm_f_write_mtgbab8_sso7d0d((void *)NULL, cx, NULL, t27, t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcuro7l7pd15c2, 91, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t31 = gm_l3;
            uint64_t t32 = (uint64_t)((uint64_t)t31 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t32;
        }
    }
gm_lb1:;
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
